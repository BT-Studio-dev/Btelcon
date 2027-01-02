//! Light propagation over one chunk — the pass that turns `Chunk::new`'s "open sky
//! everywhere" defaults into worn-down light under terrain and around emitters.
//!
//! The game's rules in miniature: sky light floods down each column until the first
//! opaque block, then spreads through air losing 1 per step; block light spreads
//! from emitters (lava, until torches join the registry) losing 1 per step. Opaque
//! blocks neither hold nor pass light. This is a chunk-local pass — light spilling
//! in from neighbouring chunks is a later phase, as is the smoothed (4444) light
//! the renderer could sample per-vertex.

use super::mesher::is_opaque;
use super::registry;
use super::{Chunk, CHUNK_SIZE, HEIGHT, MAX_Y, MIN_Y};
use std::collections::VecDeque;

/// Recomputes sky and block light for the whole chunk from its blocks.
pub fn compute_lighting(chunk: &mut Chunk) {
    compute_sky_light(chunk);
    compute_block_light(chunk);
}

fn compute_sky_light(chunk: &mut Chunk) {
    reset_light(chunk, true);
    let mut queue = VecDeque::new();
    // Seed: every cell above its column's first opaque block is open sky.
    for x in 0..CHUNK_SIZE {
        for z in 0..CHUNK_SIZE {
            let mut y = MAX_Y - 1;
            while y >= MIN_Y {
                if is_opaque(chunk.get(x, y, z)) {
                    break;
                }
                chunk.set_sky_light(x, y, z, 15);
                queue.push_back((x, y, z));
                y -= 1;
            }
        }
    }
    spread(chunk, &mut queue, true);
}

fn compute_block_light(chunk: &mut Chunk) {
    reset_light(chunk, false);
    let mut queue = VecDeque::new();
    for y in MIN_Y..MAX_Y {
        for z in 0..CHUNK_SIZE {
            for x in 0..CHUNK_SIZE {
                if chunk.get(x, y, z) == registry::LAVA {
                    chunk.set_block_light(x, y, z, 15);
                    queue.push_back((x, y, z));
                }
            }
        }
    }
    spread(chunk, &mut queue, false);
}

fn reset_light(chunk: &mut Chunk, sky: bool) {
    for y in MIN_Y..MAX_Y {
        for z in 0..CHUNK_SIZE {
            for x in 0..CHUNK_SIZE {
                if sky {
                    chunk.set_sky_light(x, y, z, 0);
                } else {
                    chunk.set_block_light(x, y, z, 0);
                }
            }
        }
    }
}

/// Breadth-first wear-down: each cell offers its neighbours one less than itself,
/// through non-opaque cells only.
fn spread(chunk: &mut Chunk, queue: &mut VecDeque<(i32, i32, i32)>, sky: bool) {
    const STEPS: [(i32, i32, i32); 6] = [
        (1, 0, 0),
        (-1, 0, 0),
        (0, 1, 0),
        (0, -1, 0),
        (0, 0, 1),
        (0, 0, -1),
    ];
    while let Some((x, y, z)) = queue.pop_front() {
        let current = if sky {
            chunk.sky_light(x, y, z)
        } else {
            chunk.block_light(x, y, z)
        };
        if current == 0 {
            continue;
        }
        let offered = current - 1;
        for (dx, dy, dz) in STEPS {
            let (nx, ny, nz) = (x + dx, y + dy, z + dz);
            if !(0..CHUNK_SIZE).contains(&nx)
                || !(MIN_Y..MAX_Y).contains(&ny)
                || !(0..CHUNK_SIZE).contains(&nz)
                || is_opaque(chunk.get(nx, ny, nz))
            {
                continue;
            }
            let have = if sky {
                chunk.sky_light(nx, ny, nz)
            } else {
                chunk.block_light(nx, ny, nz)
            };
            if have < offered {
                if sky {
                    chunk.set_sky_light(nx, ny, nz, offered);
                } else {
                    chunk.set_block_light(nx, ny, nz, offered);
                }
                queue.push_back((nx, ny, nz));
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::world::MIN_Y;

    fn superflat() -> Chunk {
        let mut chunk = Chunk::new(0, 0);
        chunk.fill_layer(MIN_Y, registry::BEDROCK);
        chunk.fill_layer(MIN_Y + 1, registry::DIRT);
        chunk.fill_layer(MIN_Y + 2, registry::GRASS_BLOCK);
        chunk
    }

    #[test]
    fn open_sky_stays_fully_lit() {
        let mut chunk = superflat();
        compute_lighting(&mut chunk);
        assert_eq!(chunk.sky_light(8, MIN_Y + 3, 8), 15);
        assert_eq!(chunk.sky_light(8, MAX_Y - 1, 8), 15);
        // Opaque cells hold no light.
        assert_eq!(chunk.sky_light(8, MIN_Y + 2, 8), 0);
        assert_eq!(chunk.block_light(8, MIN_Y + 3, 8), 0);
    }

    #[test]
    fn a_full_slab_shadows_everything_below() {
        let mut chunk = superflat();
        chunk.fill_layer(10, registry::STONE);
        compute_lighting(&mut chunk);
        assert_eq!(chunk.sky_light(8, 11, 8), 15); // above the slab
        assert_eq!(chunk.sky_light(8, 9, 8), 0); // sealed underneath
        assert_eq!(chunk.sky_light(0, 9, 0), 0);
    }

    #[test]
    fn light_finds_the_hole_in_the_slab() {
        let mut chunk = superflat();
        for z in 0..CHUNK_SIZE {
            for x in 0..CHUNK_SIZE {
                if (x, z) != (8, 8) {
                    chunk.set(x, 0, z, registry::STONE);
                }
            }
        }
        compute_lighting(&mut chunk);
        // The hole column is open sky right down to the grass.
        assert_eq!(chunk.sky_light(8, -1, 8), 15);
        // One step sideways under the slab has worn by one.
        assert_eq!(chunk.sky_light(7, -1, 8), 14);
        // Sixteen steps away across and down, the light is gone.
        assert_eq!(chunk.sky_light(0, -1, 0), 0);
    }

    #[test]
    fn lava_light_wears_down_and_bends_around_stone() {
        let mut chunk = Chunk::new(0, 0);
        chunk.set(8, 0, 8, registry::LAVA);
        chunk.set(10, 0, 8, registry::STONE);
        compute_lighting(&mut chunk);
        assert_eq!(chunk.block_light(8, 0, 8), 15);
        assert_eq!(chunk.block_light(9, 0, 8), 14);
        assert_eq!(chunk.block_light(8, 0, 11), 12);
        assert_eq!(chunk.block_light(8, 0, 12), 11);
        assert_eq!(chunk.block_light(10, 0, 8), 0); // the stone itself
        // Past the stone: around (14 -> 13 -> 12 -> 11 -> 10), never through.
        assert_eq!(chunk.block_light(11, 0, 8), 10);
    }
}
