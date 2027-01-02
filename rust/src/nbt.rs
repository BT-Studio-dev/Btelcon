//! Reading Minecraft's NBT (Named Binary Tag) format — the tree format every save-file
//! structure (chunk sections, block entities, items) is written in. Big-endian, tag-typed,
//! self-describing; the C++ engine's `NbtTag` is the same shape in C++.

use std::fmt;

/// One parsed NBT value. Lists keep their element tag id so an empty list round-trips
/// its type.
#[derive(Debug, Clone, PartialEq)]
pub enum Nbt {
    Byte(i8),
    Short(i16),
    Int(i32),
    Long(i64),
    Float(f32),
    Double(f64),
    Bytes(Vec<u8>),
    Str(String),
    List(u8, Vec<Nbt>),
    Compound(Vec<(String, Nbt)>),
    Ints(Vec<i32>),
    Longs(Vec<i64>),
}

/// Why a byte stream was not NBT.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum NbtError {
    /// Ran off the end of the input.
    Truncated,
    /// A tag id (or length) the format does not define.
    BadTag(u8),
    /// A negative array/list length.
    BadLength,
    /// A string that is not valid UTF-8.
    BadUtf8,
    /// Nesting deeper than any real save file goes.
    DepthLimit,
}

impl fmt::Display for NbtError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            NbtError::Truncated => write!(f, "NBT stream ended early"),
            NbtError::BadTag(t) => write!(f, "unknown NBT tag {t}"),
            NbtError::BadLength => write!(f, "negative NBT length"),
            NbtError::BadUtf8 => write!(f, "NBT string is not UTF-8"),
            NbtError::DepthLimit => write!(f, "NBT nested too deeply"),
        }
    }
}

impl std::error::Error for NbtError {}

impl Nbt {
    /// A compound entry by name.
    pub fn get(&self, name: &str) -> Option<&Nbt> {
        match self {
            Nbt::Compound(entries) => entries.iter().find(|(n, _)| n == name).map(|(_, v)| v),
            _ => None,
        }
    }

    pub fn as_list(&self) -> Option<&[Nbt]> {
        match self {
            Nbt::List(_, items) => Some(items),
            _ => None,
        }
    }

    pub fn as_bytes(&self) -> Option<&[u8]> {
        match self {
            Nbt::Bytes(bytes) => Some(bytes),
            _ => None,
        }
    }

    pub fn as_longs(&self) -> Option<&[i64]> {
        match self {
            Nbt::Longs(longs) => Some(longs),
            _ => None,
        }
    }

    pub fn as_str(&self) -> Option<&str> {
        match self {
            Nbt::Str(s) => Some(s),
            _ => None,
        }
    }

    /// Any numeric tag widened to `i64` (section `Y` is written as a byte in some
    /// versions and an int in others; callers should not care).
    pub fn as_i64(&self) -> Option<i64> {
        match self {
            Nbt::Byte(v) => Some(*v as i64),
            Nbt::Short(v) => Some(*v as i64),
            Nbt::Int(v) => Some(*v as i64),
            Nbt::Long(v) => Some(*v),
            _ => None,
        }
    }
}

struct Reader<'a> {
    data: &'a [u8],
    pos: usize,
}

impl<'a> Reader<'a> {
    fn take(&mut self, count: usize) -> Result<&'a [u8], NbtError> {
        let end = self.pos.checked_add(count).ok_or(NbtError::Truncated)?;
        if end > self.data.len() {
            return Err(NbtError::Truncated);
        }
        let slice = &self.data[self.pos..end];
        self.pos = end;
        Ok(slice)
    }

    fn u8(&mut self) -> Result<u8, NbtError> {
        Ok(self.take(1)?[0])
    }

    fn i8(&mut self) -> Result<i8, NbtError> {
        Ok(self.u8()? as i8)
    }

    fn u16be(&mut self) -> Result<u16, NbtError> {
        let b = self.take(2)?;
        Ok(u16::from_be_bytes([b[0], b[1]]))
    }

    fn i16be(&mut self) -> Result<i16, NbtError> {
        Ok(self.u16be()? as i16)
    }

    fn i32be(&mut self) -> Result<i32, NbtError> {
        let b = self.take(4)?;
        Ok(i32::from_be_bytes([b[0], b[1], b[2], b[3]]))
    }

    fn i64be(&mut self) -> Result<i64, NbtError> {
        let b = self.take(8)?;
        Ok(i64::from_be_bytes([b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]]))
    }

    fn f32be(&mut self) -> Result<f32, NbtError> {
        Ok(f32::from_bits(self.i32be()? as u32))
    }

    fn f64be(&mut self) -> Result<f64, NbtError> {
        Ok(f64::from_bits(self.i64be()? as u64))
    }

    fn string(&mut self) -> Result<String, NbtError> {
        let len = self.u16be()? as usize;
        let bytes = self.take(len)?;
        String::from_utf8(bytes.to_vec()).map_err(|_| NbtError::BadUtf8)
    }

    fn counted(&mut self) -> Result<usize, NbtError> {
        let n = self.i32be()?;
        if n < 0 {
            return Err(NbtError::BadLength);
        }
        Ok(n as usize)
    }

    fn payload(&mut self, tag: u8, depth: usize) -> Result<Nbt, NbtError> {
        if depth > MAX_DEPTH {
            return Err(NbtError::DepthLimit);
        }
        Ok(match tag {
            1 => Nbt::Byte(self.i8()?),
            2 => Nbt::Short(self.i16be()?),
            3 => Nbt::Int(self.i32be()?),
            4 => Nbt::Long(self.i64be()?),
            5 => Nbt::Float(self.f32be()?),
            6 => Nbt::Double(self.f64be()?),
            7 => {
                let n = self.counted()?;
                Nbt::Bytes(self.take(n)?.to_vec())
            }
            8 => Nbt::Str(self.string()?),
            9 => {
                let elem = self.u8()?;
                let n = self.counted()?;
                // Bound the up-front capacity by the input size: a corrupt length
                // must fail as Truncated while reading, not as a huge allocation.
                let mut items = Vec::with_capacity(n.min(self.data.len() - self.pos));
                for _ in 0..n {
                    items.push(self.payload(elem, depth + 1)?);
                }
                Nbt::List(elem, items)
            }
            10 => {
                let mut entries = Vec::new();
                loop {
                    let tag = self.u8()?;
                    if tag == 0 {
                        break;
                    }
                    let name = self.string()?;
                    let value = self.payload(tag, depth + 1)?;
                    entries.push((name, value));
                }
                Nbt::Compound(entries)
            }
            11 => {
                let n = self.counted()?;
                let mut ints = Vec::with_capacity(n.min((self.data.len() - self.pos) / 4));
                for _ in 0..n {
                    ints.push(self.i32be()?);
                }
                Nbt::Ints(ints)
            }
            12 => {
                let n = self.counted()?;
                let mut longs = Vec::with_capacity(n.min((self.data.len() - self.pos) / 8));
                for _ in 0..n {
                    longs.push(self.i64be()?);
                }
                Nbt::Longs(longs)
            }
            other => return Err(NbtError::BadTag(other)),
        })
    }
}

/// Real save files nest a handful of levels; this only guards corrupt input against
/// unbounded recursion.
const MAX_DEPTH: usize = 64;

/// Parses a whole NBT document (named root tag and payload). Trailing bytes are
/// ignored, as they are for the C++ reader.
pub fn parse_root(data: &[u8]) -> Result<Nbt, NbtError> {
    let mut reader = Reader { data, pos: 0 };
    let tag = reader.u8()?;
    if tag == 0 {
        return Err(NbtError::BadTag(0));
    }
    let _root_name = reader.string()?;
    reader.payload(tag, 0)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn named(out: &mut Vec<u8>, tag: u8, name: &str) {
        out.push(tag);
        out.extend_from_slice(&(name.len() as u16).to_be_bytes());
        out.extend_from_slice(name.as_bytes());
    }

    fn string_payload(out: &mut Vec<u8>, value: &str) {
        out.extend_from_slice(&(value.len() as u16).to_be_bytes());
        out.extend_from_slice(value.as_bytes());
    }

    /// A small hand-built document exercising every container shape the engine reads.
    fn document() -> Vec<u8> {
        let mut out = Vec::new();
        out.push(10); // root compound
        out.extend_from_slice(&0u16.to_be_bytes()); // name ""

        named(&mut out, 3, "x"); // Int
        out.extend_from_slice(&0x0102_0304i32.to_be_bytes());

        named(&mut out, 8, "name"); // String
        string_payload(&mut out, "minecraft:stone");

        named(&mut out, 1, "y"); // Byte
        out.push((-3i8) as u8);

        named(&mut out, 12, "data"); // LongArray
        out.extend_from_slice(&2i32.to_be_bytes());
        out.extend_from_slice(&1i64.to_be_bytes());
        out.extend_from_slice(&(-2i64).to_be_bytes());

        named(&mut out, 7, "raw"); // ByteArray
        out.extend_from_slice(&3i32.to_be_bytes());
        out.extend_from_slice(&[9u8, 8, 7]);

        named(&mut out, 9, "list"); // List<Short>
        out.push(2);
        out.extend_from_slice(&2i32.to_be_bytes());
        out.extend_from_slice(&1i16.to_be_bytes());
        out.extend_from_slice(&(-2i16).to_be_bytes());

        named(&mut out, 10, "inner"); // Compound
        named(&mut out, 4, "big"); // Long
        out.extend_from_slice(&123_456_789_012i64.to_be_bytes());
        out.push(0); // end inner

        out.push(0); // end root
        out
    }

    #[test]
    fn parses_nested_document() {
        let root = parse_root(&document()).unwrap();
        assert_eq!(root.get("x"), Some(&Nbt::Int(0x0102_0304)));
        assert_eq!(root.get("name").and_then(Nbt::as_str), Some("minecraft:stone"));
        assert_eq!(root.get("y").and_then(Nbt::as_i64), Some(-3));
        assert_eq!(root.get("data").and_then(Nbt::as_longs), Some(&[1, -2][..]));
        assert_eq!(root.get("raw").and_then(Nbt::as_bytes), Some(&[9u8, 8, 7][..]));
        assert_eq!(
            root.get("list").and_then(Nbt::as_list),
            Some(&[Nbt::Short(1), Nbt::Short(-2)][..])
        );
        assert_eq!(
            root.get("inner").and_then(|c| c.get("big")).and_then(Nbt::as_i64),
            Some(123_456_789_012)
        );
        assert_eq!(root.get("missing"), None);
    }

    #[test]
    fn rejects_truncated_and_bogus_input() {
        let doc = document();
        assert_eq!(parse_root(&doc[..doc.len() - 3]), Err(NbtError::Truncated));
        assert_eq!(parse_root(&[99u8, 0, 0]), Err(NbtError::BadTag(99)));
        assert_eq!(parse_root(&[]), Err(NbtError::Truncated));
    }
}
