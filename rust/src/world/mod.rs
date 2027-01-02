//! Block storage, shaped like the C++ engine's: chunks are 16×384×16, `y` runs from
//! [`MIN_Y`] (-64) to [`MAX_Y`] (320), and blocks are stored as `u16` ids from
//! [`registry`]. Later phases add 16-high sections, light arrays and palettes on top.

pub mod anvil;
pub mod lighting;
pub mod mesher;
pub mod registry;

/// Blocks along one horizontal axis of a chunk.
pub const CHUNK_SIZE: i32 = 16;
/// Lowest block `y` in a chunk.
pub const MIN_Y: i32 = -64;
/// Blocks tall a chunk is.
pub const HEIGHT: i32 = 384;
/// One past the highest block `y`.
pub const MAX_Y: i32 = MIN_Y + HEIGHT;
/// Blocks in one meshing section.
pub const SECTION_HEIGHT: i32 = 16;
/// Sections in a chunk.
pub const SECTIONS: usize = (HEIGHT / SECTION_HEIGHT) as usize;

/// The chunk column a block coordinate belongs to (floor division, so `-1` is in chunk `-1`).
pub fn chunk_of(block: i32) -> i32 {
    block.div_euclid(CHUNK_SIZE)
}

/// A block's offset inside its chunk, always `0..16`.
pub fn local_of(block: i32) -> usize {
    block.rem_euclid(CHUNK_SIZE) as usize
}

/// One chunk column of blocks at fixed chunk coordinates.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Chunk {
    chunk_x: i32,
    chunk_z: i32,
    /// Row-major: `((y_local * 16) + z) * 16 + x`, `y_local` counted from [`MIN_Y`].
    blocks: Vec<u16>,
    /// Per-block sky light (0..15), same indexing as `blocks`. Fresh chunks are fully lit.
    sky_levels: Vec<u8>,
    /// Per-block block (torch/lava) light (0..15), same indexing as `blocks`.
    block_levels: Vec<u8>,
}

impl Chunk {
    pub fn new(chunk_x: i32, chunk_z: i32) -> Self {
        let size = (CHUNK_SIZE * HEIGHT * CHUNK_SIZE) as usize;
        Chunk {
            chunk_x,
            chunk_z,
            blocks: vec![registry::AIR; size],
            sky_levels: vec![15; size],
            block_levels: vec![0; size],
        }
    }

    pub fn chunk_x(&self) -> i32 {
        self.chunk_x
    }

    pub fn chunk_z(&self) -> i32 {
        self.chunk_z
    }

    fn index(&self, x: i32, y: i32, z: i32) -> Option<usize> {
        if !(0..CHUNK_SIZE).contains(&x) || !(MIN_Y..MAX_Y).contains(&y) || !(0..CHUNK_SIZE).contains(&z) {
            return None;
        }
        let y_local = (y - MIN_Y) as usize;
        Some((y_local * CHUNK_SIZE as usize + z as usize) * CHUNK_SIZE as usize + x as usize)
    }

    /// The block at local coordinates, or air outside the chunk.
    pub fn get(&self, x: i32, y: i32, z: i32) -> u16 {
        match self.index(x, y, z) {
            Some(i) => self.blocks[i],
            None => registry::AIR,
        }
    }

    /// Sets a block; false (and no change) outside the chunk.
    pub fn set(&mut self, x: i32, y: i32, z: i32, block: u16) -> bool {
        match self.index(x, y, z) {
            Some(i) => {
                self.blocks[i] = block;
                true
            }
            None => false,
        }
    }

    /// Fills one horizontal layer (a superflat world is built from these).
    pub fn fill_layer(&mut self, y: i32, block: u16) {
        for z in 0..CHUNK_SIZE {
            for x in 0..CHUNK_SIZE {
                self.set(x, y, z, block);
            }
        }
    }

    pub fn count_non_air(&self) -> usize {
        self.blocks.iter().filter(|&&b| b != registry::AIR).count()
    }

    /// Sky light at local coordinates (0..15). Outside the chunk reads as open sky,
    /// matching `get` reading air there.
    pub fn sky_light(&self, x: i32, y: i32, z: i32) -> u8 {
        match self.index(x, y, z) {
            Some(i) => self.sky_levels[i],
            None => 15,
        }
    }

    /// Block light at local coordinates (0..15); outside the chunk reads as none.
    pub fn block_light(&self, x: i32, y: i32, z: i32) -> u8 {
        match self.index(x, y, z) {
            Some(i) => self.block_levels[i],
            None => 0,
        }
    }

    pub fn set_sky_light(&mut self, x: i32, y: i32, z: i32, level: u8) -> bool {
        match self.index(x, y, z) {
            Some(i) => {
                self.sky_levels[i] = level.min(15);
                true
            }
            None => false,
        }
    }

    pub fn set_block_light(&mut self, x: i32, y: i32, z: i32, level: u8) -> bool {
        match self.index(x, y, z) {
            Some(i) => {
                self.block_levels[i] = level.min(15);
                true
            }
            None => false,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn chunk_math_handles_negatives() {
        assert_eq!(chunk_of(0), 0);
        assert_eq!(chunk_of(15), 0);
        assert_eq!(chunk_of(16), 1);
        assert_eq!(chunk_of(-1), -1);
        assert_eq!(local_of(-1), 15);
        assert_eq!(local_of(-16), 0);
        assert_eq!(local_of(-17), 15);
    }

    #[test]
    fn set_and_get_roundtrip() {
        let mut chunk = Chunk::new(2, -3);
        assert_eq!(chunk.chunk_x(), 2);
        assert_eq!(chunk.chunk_z(), -3);
        assert_eq!(chunk.get(3, MIN_Y, 4), registry::AIR);
        assert!(chunk.set(3, MIN_Y, 4, registry::BEDROCK));
        assert_eq!(chunk.get(3, MIN_Y, 4), registry::BEDROCK);
        assert!(chunk.set(15, MAX_Y - 1, 0, registry::END_STONE));
        assert_eq!(chunk.get(15, MAX_Y - 1, 0), registry::END_STONE);
    }

    #[test]
    fn out_of_bounds_is_air_and_refuses_sets() {
        let mut chunk = Chunk::new(0, 0);
        assert_eq!(chunk.get(-1, 0, 0), registry::AIR);
        assert_eq!(chunk.get(16, 0, 0), registry::AIR);
        assert_eq!(chunk.get(0, MIN_Y - 1, 0), registry::AIR);
        assert_eq!(chunk.get(0, MAX_Y, 0), registry::AIR);
        assert!(!chunk.set(0, MAX_Y, 0, registry::STONE));
        assert!(!chunk.set(0, 0, -1, registry::STONE));
    }

    #[test]
    fn superflat_layer_counts() {
        let mut chunk = Chunk::new(0, 0);
        chunk.fill_layer(MIN_Y, registry::BEDROCK);
        chunk.fill_layer(MIN_Y + 1, registry::DIRT);
        chunk.fill_layer(MIN_Y + 2, registry::GRASS_BLOCK);
        assert_eq!(chunk.count_non_air(), 3 * 16 * 16);
        assert_eq!(chunk.get(8, MIN_Y + 1, 8), registry::DIRT);
        assert_eq!(chunk.get(8, MIN_Y + 3, 8), registry::AIR);
    }

    #[test]
    fn light_defaults_clamps_and_outside_reads() {
        let mut chunk = Chunk::new(0, 0);
        // Fresh chunk: open sky above, no emitted light.
        assert_eq!(chunk.sky_light(4, 100, 4), 15);
        assert_eq!(chunk.block_light(4, 100, 4), 0);
        // Outside the chunk reads like the surrounding air: sky 15, block 0.
        assert_eq!(chunk.sky_light(-1, 100, 4), 15);
        assert_eq!(chunk.block_light(4, MAX_Y, 4), 0);
        assert!(!chunk.set_sky_light(4, MAX_Y, 4, 7));
        // Levels clamp into 0..15.
        assert!(chunk.set_sky_light(4, 100, 4, 9));
        assert_eq!(chunk.sky_light(4, 100, 4), 9);
        assert!(chunk.set_block_light(4, 100, 4, 200));
        assert_eq!(chunk.block_light(4, 100, 4), 15);
    }

    #[test]
    fn sections_cover_the_height() {
        assert_eq!(SECTIONS, 24);
        assert_eq!(MIN_Y + HEIGHT, MAX_Y);
    }
}
