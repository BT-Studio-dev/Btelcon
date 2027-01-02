//! Reading real Mojang world data: Anvil region files (`r.<x>.<z>.mca`).
//!
//! The layout mirrors the C++ engine's `SavedRegions` reader (`src/world/vanilla_world.cpp`)
//! exactly, since both engines must open the same saves: a 1024-entry sector table, each
//! chunk record length-prefixed with a compression byte (1 gzip, 2 zlib, 3 none; 4 is LZ4,
//! which neither engine reads), then chunk NBT whose sections carry palette-coded block
//! states (bit-packed into longs, never split across two) and stored light nibbles.
//! `Status` must read `minecraft:full`, as in the C++ reader — half-generated chunks are
//! treated as absent rather than loaded wrong.

use super::{Chunk, MAX_Y, MIN_Y};
use super::registry;
use crate::inflate;
use crate::nbt::Nbt;
use std::fmt;
use std::io;
use std::path::{Path, PathBuf};

/// Why a region file could not be read.
#[derive(Debug)]
pub enum AnvilError {
    Io(io::Error),
    /// The file ends inside a header or a chunk record.
    Truncated,
    /// Compression byte other than gzip/zlib/none (4 is LZ4).
    UnsupportedCompression(u8),
    /// The chunk claims more sectors than the table allots it (it lives in an
    /// external `.mcc` file). The C++ reader skips these the same way.
    ChunkTooLarge,
    Inflate(inflate::InflateError),
    Nbt(crate::nbt::NbtError),
}

impl fmt::Display for AnvilError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            AnvilError::Io(e) => write!(f, "region file: {e}"),
            AnvilError::Truncated => write!(f, "region file ends early"),
            AnvilError::UnsupportedCompression(c) => {
                write!(f, "unsupported chunk compression {c}")
            }
            AnvilError::ChunkTooLarge => write!(f, "chunk exceeds its allotted sectors"),
            AnvilError::Inflate(e) => write!(f, "chunk decompression: {e}"),
            AnvilError::Nbt(e) => write!(f, "chunk NBT: {e}"),
        }
    }
}

impl std::error::Error for AnvilError {}

impl From<io::Error> for AnvilError {
    fn from(e: io::Error) -> Self {
        AnvilError::Io(e)
    }
}

impl From<inflate::InflateError> for AnvilError {
    fn from(e: inflate::InflateError) -> Self {
        AnvilError::Inflate(e)
    }
}

impl From<crate::nbt::NbtError> for AnvilError {
    fn from(e: crate::nbt::NbtError) -> Self {
        AnvilError::Nbt(e)
    }
}

/// One whole `.mca` file held in memory (regions are a few megabytes).
pub struct RegionFile {
    data: Vec<u8>,
}

impl RegionFile {
    pub fn open(path: impl AsRef<Path>) -> Result<RegionFile, AnvilError> {
        Ok(RegionFile { data: std::fs::read(path)? })
    }

    pub fn from_bytes(data: Vec<u8>) -> RegionFile {
        RegionFile { data }
    }

    /// The decompressed NBT bytes of the chunk at local coordinates (0..32, 0..32),
    /// or `None` if the region has no such chunk.
    pub fn chunk_nbt(&self, local_x: u8, local_z: u8) -> Result<Option<Vec<u8>>, AnvilError> {
        let index = local_x as usize % 32 + (local_z as usize % 32) * 32;
        let entry_at = index * 4;
        if entry_at + 4 > self.data.len() {
            return Ok(None);
        }
        let entry = u32::from_be_bytes([
            self.data[entry_at],
            self.data[entry_at + 1],
            self.data[entry_at + 2],
            self.data[entry_at + 3],
        ]);
        if entry == 0 {
            return Ok(None);
        }
        let sector_start = (entry >> 8) as usize * 4096;
        let sector_count = (entry & 0xff) as usize;
        if sector_start + 4 > self.data.len() {
            return Err(AnvilError::Truncated);
        }
        let length = u32::from_be_bytes([
            self.data[sector_start],
            self.data[sector_start + 1],
            self.data[sector_start + 2],
            self.data[sector_start + 3],
        ]) as usize;
        if length < 1 || length > sector_count * 4096 {
            return Err(AnvilError::ChunkTooLarge);
        }
        let payload_start = sector_start + 5;
        let payload_end = payload_start + (length - 1);
        if payload_end > self.data.len() {
            return Err(AnvilError::Truncated);
        }
        let payload = &self.data[payload_start..payload_end];
        Ok(Some(match self.data[sector_start + 4] {
            1 => inflate::gzip_decompress(payload)?,
            2 => inflate::zlib_decompress(payload)?,
            3 => payload.to_vec(),
            other => return Err(AnvilError::UnsupportedCompression(other)),
        }))
    }

    /// The chunk at world coordinates, decoded into a [`Chunk`]; `None` when the region
    /// holds no finished chunk there.
    pub fn load_chunk(&self, chunk_x: i32, chunk_z: i32) -> Result<Option<Chunk>, AnvilError> {
        let local_x = chunk_x.rem_euclid(32) as u8;
        let local_z = chunk_z.rem_euclid(32) as u8;
        let Some(nbt_bytes) = self.chunk_nbt(local_x, local_z)? else {
            return Ok(None);
        };
        let root = crate::nbt::parse_root(&nbt_bytes)?;
        let status = root.get("Status").and_then(Nbt::as_str).unwrap_or("");
        if status != "minecraft:full" && status != "full" {
            return Ok(None);
        }
        let mut chunk = Chunk::new(chunk_x, chunk_z);
        if let Some(sections) = root.get("sections").and_then(Nbt::as_list) {
            for section in sections {
                decode_section(section, &mut chunk);
            }
        }
        Ok(Some(chunk))
    }
}

/// Loads the chunk at world coordinates from `r.<rx>.<rz>.mca` inside `dir`
/// (a world's `region/` folder); `None` when the file or chunk is absent.
pub fn load_chunk_from_dir(
    dir: impl AsRef<Path>,
    chunk_x: i32,
    chunk_z: i32,
) -> Result<Option<Chunk>, AnvilError> {
    let path: PathBuf = dir
        .as_ref()
        .join(format!("r.{}.{}", chunk_x.div_euclid(32), chunk_z.div_euclid(32)))
        .with_extension("mca");
    if !path.exists() {
        return Ok(None);
    }
    RegionFile::open(path)?.load_chunk(chunk_x, chunk_z)
}

/// Smallest bit width holding `values` distinct palette entries (the C++ `bitsFor`).
fn bits_for(values: usize) -> u32 {
    let mut bits = 1u32;
    while (1usize << bits) < values {
        bits += 1;
    }
    bits
}

/// One packed palette index: `bits`-wide values inside 64-bit words, none split
/// across two words (SimpleBitStorage, as the C++ reader's `packed`).
fn packed(data: &[i64], bits: u32, index: usize) -> usize {
    let per_long = 64 / bits as usize;
    let word = index / per_long;
    if word >= data.len() {
        return 0;
    }
    ((data[word] as u64 >> ((index % per_long) as u32 * bits)) & ((1u64 << bits) - 1)) as usize
}

/// The engine block id for one palette entry: a plain string (the 26.x form), or a
/// compound's `id` (26.3) / `Name` (older). An unrecognised name lands as stone —
/// it still occupies space — until the skeleton registry grows to cover the world;
/// the C++ engine maps unknowns to air because its registry is complete.
fn palette_block_id(entry: &Nbt) -> u16 {
    let name = match entry {
        Nbt::Str(s) => Some(s.as_str()),
        _ => entry
            .get("id")
            .or_else(|| entry.get("Name"))
            .and_then(Nbt::as_str),
    };
    match name {
        Some(name) => registry::by_name(name).unwrap_or(registry::STONE),
        None => registry::AIR,
    }
}

fn decode_section(section: &Nbt, chunk: &mut Chunk) {
    let Some(sy) = section.get("Y").and_then(Nbt::as_i64) else {
        return;
    };
    let base_y = sy as i32 * 16;
    if !(MIN_Y..MAX_Y).contains(&base_y) {
        return;
    }
    if let Some(states) = section.get("block_states") {
        if let Some(palette) = states.get("palette").and_then(Nbt::as_list) {
            if !palette.is_empty() {
                let ids: Vec<u16> = palette.iter().map(palette_block_id).collect();
                let data = states.get("data").and_then(Nbt::as_longs);
                let bits = if ids.len() == 1 { 0 } else { bits_for(ids.len()).max(4) };
                for i in 0..4096usize {
                    // Section order is x fastest, then z, then y — the same
                    // row-major order Chunk stores.
                    let value = if bits == 0 {
                        0
                    } else {
                        data.map(|d| packed(d, bits, i)).unwrap_or(0)
                    };
                    let block = ids.get(value).copied().unwrap_or(registry::AIR);
                    if block != registry::AIR {
                        chunk.set(
                            (i & 15) as i32,
                            base_y + (i >> 8) as i32,
                            ((i >> 4) & 15) as i32,
                            block,
                        );
                    }
                }
            }
        }
    }
    decode_light(section.get("SkyLight").and_then(Nbt::as_bytes), true, base_y, chunk);
    decode_light(section.get("BlockLight").and_then(Nbt::as_bytes), false, base_y, chunk);
}

/// Stored light nibbles (2048 bytes per section): block `i` is in byte `i/2`, the
/// even block in the low nibble — vanilla's DataLayer order. Sections without stored
/// light keep the chunk defaults; [`super::lighting::compute_lighting`] recomputes
/// from scratch when a freshly generated world needs it.
fn decode_light(bytes: Option<&[u8]>, sky: bool, base_y: i32, chunk: &mut Chunk) {
    let Some(bytes) = bytes.filter(|b| b.len() >= 2048) else {
        return;
    };
    for i in 0..4096usize {
        let byte = bytes[i / 2];
        let value = if i % 2 == 0 { byte & 0x0f } else { byte >> 4 };
        let (x, y, z) = ((i & 15) as i32, base_y + (i >> 8) as i32, ((i >> 4) & 15) as i32);
        if sky {
            chunk.set_sky_light(x, y, z, value);
        } else {
            chunk.set_block_light(x, y, z, value);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn named(out: &mut Vec<u8>, tag: u8, name: &str) {
        out.push(tag);
        out.extend_from_slice(&(name.len() as u16).to_be_bytes());
        out.extend_from_slice(name.as_bytes());
    }

    fn sized_string(out: &mut Vec<u8>, value: &str) {
        out.extend_from_slice(&(value.len() as u16).to_be_bytes());
        out.extend_from_slice(value.as_bytes());
    }

    /// The same chunk the zlib blob below carries: grass over stone in section Y=0
    /// (palette-packed), solid bedrock in section Y=-1, and stored light with
    /// distinguishing nibbles (sky byte 0 = 0x07, block byte 1 = 0x90).
    fn demo_chunk_nbt() -> Vec<u8> {
        let mut longs = vec![0i64; 256];
        for i in 256..4096usize {
            longs[i / 16] |= 1i64 << ((i % 16) * 4); // bits=4: stone past the first layer
        }
        let mut sky = vec![0u8; 2048];
        sky[0] = 0x07;
        let mut block_light = vec![0u8; 2048];
        block_light[1] = 0x90;

        let mut out = Vec::new();
        out.push(10);
        out.extend_from_slice(&0u16.to_be_bytes());
        named(&mut out, 8, "Status");
        sized_string(&mut out, "minecraft:full");
        named(&mut out, 9, "sections");
        out.push(10);
        out.extend_from_slice(&2i32.to_be_bytes());

        // Section Y=0.
        named(&mut out, 1, "Y");
        out.push(0);
        named(&mut out, 10, "block_states");
        named(&mut out, 9, "palette");
        out.push(8);
        out.extend_from_slice(&2i32.to_be_bytes());
        sized_string(&mut out, "minecraft:grass_block");
        sized_string(&mut out, "minecraft:stone");
        named(&mut out, 12, "data");
        out.extend_from_slice(&(longs.len() as i32).to_be_bytes());
        for value in &longs {
            out.extend_from_slice(&value.to_be_bytes());
        }
        out.push(0); // end block_states
        named(&mut out, 7, "SkyLight");
        out.extend_from_slice(&(sky.len() as i32).to_be_bytes());
        out.extend_from_slice(&sky);
        named(&mut out, 7, "BlockLight");
        out.extend_from_slice(&(block_light.len() as i32).to_be_bytes());
        out.extend_from_slice(&block_light);
        out.push(0); // end section

        // Section Y=-1: one palette entry, no data array.
        named(&mut out, 1, "Y");
        out.push((-1i8) as u8);
        named(&mut out, 10, "block_states");
        named(&mut out, 9, "palette");
        out.push(8);
        out.extend_from_slice(&1i32.to_be_bytes());
        sized_string(&mut out, "minecraft:bedrock");
        out.push(0); // end block_states
        out.push(0); // end section

        out.push(0); // end root
        out
    }

    fn region_with(payload: &[u8], compression: u8) -> Vec<u8> {
        let sectors = (5 + payload.len() + 4095) / 4096;
        let mut file = vec![0u8; 8192];
        let entry = (2u32 << 8) | sectors as u32; // chunk (0,0) at sector 2
        file[0..4].copy_from_slice(&entry.to_be_bytes());
        file.extend_from_slice(&((1 + payload.len()) as u32).to_be_bytes());
        file.push(compression);
        file.extend_from_slice(payload);
        file.resize(8192 + sectors * 4096, 0);
        file
    }

    fn assert_demo_chunk(chunk: &Chunk) {
        assert_eq!(chunk.count_non_air(), 8192);
        assert_eq!(chunk.get(5, 0, 5), registry::GRASS_BLOCK);
        assert_eq!(chunk.get(5, 1, 5), registry::STONE);
        assert_eq!(chunk.get(15, 15, 15), registry::STONE);
        assert_eq!(chunk.get(3, -1, 3), registry::BEDROCK);
        assert_eq!(chunk.get(3, -16, 3), registry::BEDROCK);
        assert_eq!(chunk.get(0, 16, 0), registry::AIR);
        assert_eq!(chunk.sky_light(0, 0, 0), 7); // byte 0, low nibble
        assert_eq!(chunk.sky_light(1, 0, 0), 0); // byte 0, high nibble
        assert_eq!(chunk.block_light(2, 0, 0), 0); // byte 1, low nibble
        assert_eq!(chunk.block_light(3, 0, 0), 9); // byte 1, high nibble
    }

    #[test]
    fn loads_uncompressed_synthetic_region() {
        let region = RegionFile::from_bytes(region_with(&demo_chunk_nbt(), 3));
        let chunk = region.load_chunk(0, 0).unwrap().expect("chunk (0,0)");
        assert_demo_chunk(&chunk);
        assert!(region.load_chunk(1, 0).unwrap().is_none());
        assert!(region.load_chunk(-1, -1).unwrap().is_none());
    }

    // The identical chunk NBT, zlib-compressed by Python's zlib (189 bytes) and
    // wrapped in compression type 2 — the form real saves use.
    const CHUNK_ZLIB: &[u8] = &[0x78,0x9c,0xed,0xd9,0xb1,0x0e,0x82,0x30,0x18,0x04,0xe0,0x43,0x8d,0x14,0x42,0x34,0x0c,0xbe,0x8c,0xa3,0xb3,0x1b,0x93,0x13,0x29,0x50,0x90,0x88,0x60,0xe8,0xcf,0xe0,0x5b,0xf8,0xc6,0x4a,0x1d,0x64,0x73,0x84,0xe5,0xbe,0xa5,0x49,0xf3,0xb7,0xe9,0x78,0xe9,0x85,0x80,0xc2,0x36,0x11,0x2d,0x83,0xc5,0xee,0x5e,0xb7,0x26,0xef,0x75,0x29,0xc7,0x72,0x68,0x9a,0x00,0xca,0x9a,0x5c,0xea,0xae,0xb5,0x21,0x80,0xd5,0x1a,0xde,0x65,0x5c,0x11,0x22,0xca,0x9a,0x2e,0xbf,0xa5,0x76,0x3c,0x66,0x6c,0x00,0xff,0xa1,0x1b,0x23,0x62,0x94,0x9b,0xc2,0x61,0xba,0xa5,0xea,0xb5,0xb5,0xe9,0x77,0x18,0xfb,0x69,0xdb,0x4a,0xd7,0x9a,0x08,0x9b,0x42,0x8b,0x06,0x3c,0x2c,0x2d,0x26,0x22,0x22,0xa2,0xd9,0xc1,0x87,0x4a,0x6e,0xcf,0x73,0x5d,0x5d,0xc5,0xe5,0x11,0x7f,0xe9,0x40,0x40,0x44,0x44,0x44,0xb3,0xf3,0x11,0x9e,0xdc,0x9f,0xc1,0x2f,0x10,0xe0,0xb5,0xf4,0x93,0x88,0x88,0x88,0x68,0x76,0xae,0x7a,0x78,0x8f,0xfe,0x56,0x0f,0x1e,0xe2,0xa9,0x63,0xc8,0x4c,0xd1,0xbb,0xda,0x01,0xf8,0x00,0xf8,0xd5,0xbf,0x64];

    #[test]
    fn loads_zlib_compressed_chunk() {
        let region = RegionFile::from_bytes(region_with(CHUNK_ZLIB, 2));
        let nbt_bytes = region.chunk_nbt(0, 0).unwrap().expect("chunk nbt present");
        assert_eq!(nbt_bytes.len(), 6371);
        let root = crate::nbt::parse_root(&nbt_bytes).unwrap();
        assert_eq!(root.get("Status").and_then(Nbt::as_str), Some("minecraft:full"));
        let chunk = region.load_chunk(0, 0).unwrap().expect("chunk (0,0)");
        assert_demo_chunk(&chunk);
    }

    #[test]
    fn rejects_lz4_and_oversized_chunks() {
        let lz4 = RegionFile::from_bytes(region_with(&demo_chunk_nbt(), 4));
        assert!(matches!(
            lz4.load_chunk(0, 0),
            Err(AnvilError::UnsupportedCompression(4))
        ));

        // One sector allotted but the record claims far more (an external .mcc chunk).
        let mut file = region_with(&demo_chunk_nbt(), 3);
        file[0..4].copy_from_slice(&((2u32 << 8) | 1).to_be_bytes());
        let oversized = RegionFile::from_bytes(file);
        assert!(matches!(oversized.load_chunk(0, 0), Err(AnvilError::ChunkTooLarge)));
    }
}
