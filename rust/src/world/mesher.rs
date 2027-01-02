//! Chunk meshing: turns a chunk's blocks into the exposed faces to draw — the same job
//! the C++ engine's mesher does per section. This CPU-side skeleton emits one vertex per
//! exposed face (the GPU phase expands quads with UVs and attributes), culling any face
//! whose neighbour is opaque. A neighbour outside the chunk counts as air, as it does for
//! [`super::Chunk::get`]; the full engine meshes the 3×3 neighbourhood instead.

use super::registry;
use super::{Chunk, CHUNK_SIZE, HEIGHT, MIN_Y};

/// Which side of a block a face is on.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Face {
    PosX,
    NegX,
    PosY,
    NegY,
    PosZ,
    NegZ,
}

const FACES: [(Face, [i32; 3]); 6] = [
    (Face::PosX, [1, 0, 0]),
    (Face::NegX, [-1, 0, 0]),
    (Face::PosY, [0, 1, 0]),
    (Face::NegY, [0, -1, 0]),
    (Face::PosZ, [0, 0, 1]),
    (Face::NegZ, [0, 0, -1]),
];

/// One exposed face: where it is (local chunk coordinates), what it shows, and the light
/// of the space just in front of it.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Vertex {
    pub position: [f32; 3],
    pub block: u16,
    pub face: Face,
    pub sky_light: u8,
    pub block_light: u8,
}

/// The faces of one mesh pass over a chunk.
#[derive(Debug, Default, Clone)]
pub struct Mesh {
    pub vertices: Vec<Vertex>,
}

impl Mesh {
    pub fn vertex_count(&self) -> usize {
        self.vertices.len()
    }

    pub fn is_empty(&self) -> bool {
        self.vertices.is_empty()
    }
}

/// Whether a block hides the faces of its neighbours. Air and lava (flowing, see-through
/// to faces) do not; every opaque block in the skeleton registry does.
pub(crate) fn is_opaque(block: u16) -> bool {
    block != registry::AIR && block != registry::LAVA
}

/// Meshes one chunk: every face of every opaque block that touches a non-opaque space.
pub fn mesh_chunk(chunk: &Chunk) -> Mesh {
    let mut mesh = Mesh::default();
    for y in MIN_Y..MIN_Y + HEIGHT {
        for z in 0..CHUNK_SIZE {
            for x in 0..CHUNK_SIZE {
                let block = chunk.get(x, y, z);
                if !is_opaque(block) {
                    continue;
                }
                for &(face, [dx, dy, dz]) in &FACES {
                    let (nx, ny, nz) = (x + dx, y + dy, z + dz);
                    if is_opaque(chunk.get(nx, ny, nz)) {
                        continue;
                    }
                    mesh.vertices.push(Vertex {
                        position: [x as f32, y as f32, z as f32],
                        block,
                        face,
                        sky_light: chunk.sky_light(nx, ny, nz),
                        block_light: chunk.block_light(nx, ny, nz),
                    });
                }
            }
        }
    }
    mesh
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::world::{registry, Chunk, MIN_Y};

    fn lone_stone() -> Chunk {
        let mut chunk = Chunk::new(0, 0);
        chunk.set(8, 0, 8, registry::STONE);
        chunk
    }

    #[test]
    fn empty_chunk_meshes_to_nothing() {
        assert!(mesh_chunk(&Chunk::new(0, 0)).is_empty());
    }

    #[test]
    fn single_block_has_six_faces() {
        let mesh = mesh_chunk(&lone_stone());
        assert_eq!(mesh.vertex_count(), 6);
        for face in [Face::PosX, Face::NegX, Face::PosY, Face::NegY, Face::PosZ, Face::NegZ] {
            assert_eq!(mesh.vertices.iter().filter(|v| v.face == face).count(), 1);
        }
        assert!(mesh.vertices.iter().all(|v| v.block == registry::STONE));
    }

    #[test]
    fn touching_blocks_cull_the_shared_face() {
        let mut chunk = lone_stone();
        chunk.set(9, 0, 8, registry::STONE);
        // 6 + 6, minus the two faces between them.
        assert_eq!(mesh_chunk(&chunk).vertex_count(), 10);
    }

    #[test]
    fn buried_block_contributes_nothing() {
        let mut chunk = Chunk::new(0, 0);
        for y in 7..=9 {
            for z in 7..=9 {
                for x in 7..=9 {
                    chunk.set(x, y, z, registry::STONE);
                }
            }
        }
        // The 3x3x3 cube's surface: 6 sides of 3x3.
        assert_eq!(mesh_chunk(&chunk).vertex_count(), 54);
    }

    #[test]
    fn lava_does_not_hide_faces() {
        let mut chunk = lone_stone();
        chunk.set(8, 1, 8, registry::LAVA);
        let mesh = mesh_chunk(&chunk);
        // The stone's top face shows through the lava; the lava itself emits nothing.
        assert!(mesh.vertices.iter().any(|v| v.face == Face::PosY && v.block == registry::STONE));
        assert!(mesh.vertices.iter().all(|v| v.block == registry::STONE));
    }

    #[test]
    fn superflat_counts_every_exposed_face() {
        let mut chunk = Chunk::new(0, 0);
        chunk.fill_layer(MIN_Y, registry::BEDROCK);
        chunk.fill_layer(MIN_Y + 1, registry::DIRT);
        chunk.fill_layer(MIN_Y + 2, registry::GRASS_BLOCK);
        let mesh = mesh_chunk(&chunk);
        // Top 256 + bottom 256 + perimeter sides (4 strips of 16 faces per layer —
        // corners expose two faces) x 3 layers.
        assert_eq!(mesh.vertex_count(), 256 + 256 + 64 * 3);
        assert_eq!(mesh.vertices.iter().filter(|v| v.face == Face::PosY).count(), 256);
    }

    #[test]
    fn faces_carry_the_light_in_front_of_them() {
        let mut chunk = Chunk::new(0, 0);
        chunk.fill_layer(MIN_Y, registry::GRASS_BLOCK);
        chunk.set_sky_light(8, MIN_Y + 1, 8, 7);
        chunk.set_block_light(8, MIN_Y + 1, 8, 12);
        let mesh = mesh_chunk(&chunk);
        let top = mesh
            .vertices
            .iter()
            .find(|v| v.face == Face::PosY && v.position == [8.0, MIN_Y as f32, 8.0])
            .expect("the centre top face");
        assert_eq!(top.sky_light, 7);
        assert_eq!(top.block_light, 12);
    }
}
