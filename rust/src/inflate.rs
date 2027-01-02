//! DEFLATE decoding (RFC 1951) behind the zlib (RFC 1950) and gzip (RFC 1952) wrappers.
//!
//! Real Anvil chunk data is zlib- or gzip-compressed, and the standard library has no
//! inflate, so the engine carries its own — the same job `stbi_zlib_decode` does for the
//! C++ engine, kept deliberately small: canonical Huffman codes built per block (stored,
//! fixed and dynamic blocks), no window tricks beyond copying from the output so far.

use std::fmt;

/// Why a compressed stream could not be read.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum InflateError {
    /// The stream ended early.
    Truncated,
    /// Not a zlib header (bad check bits, not DEFLATE, or a preset dictionary).
    BadZlibHeader,
    /// Not a gzip header.
    BadGzipHeader,
    /// Block type 3 is reserved and never valid.
    BadBlockType,
    /// Stored block whose LEN/NLEN are not complements.
    BadStoredLength,
    /// Huffman code lengths that are over-subscribed or run off the tables.
    BadCodeLengths,
    /// Literal/length symbol past the last defined code.
    BadLiteralLength(u16),
    /// Distance symbol past the last defined code.
    BadDistance(u16),
    /// A back-reference reaching before the start of the output.
    DistanceTooFar,
}

impl fmt::Display for InflateError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            InflateError::Truncated => write!(f, "compressed stream ended early"),
            InflateError::BadZlibHeader => write!(f, "bad zlib header"),
            InflateError::BadGzipHeader => write!(f, "bad gzip header"),
            InflateError::BadBlockType => write!(f, "reserved DEFLATE block type"),
            InflateError::BadStoredLength => write!(f, "stored block LEN/NLEN mismatch"),
            InflateError::BadCodeLengths => write!(f, "bad Huffman code lengths"),
            InflateError::BadLiteralLength(s) => write!(f, "bad length symbol {s}"),
            InflateError::BadDistance(s) => write!(f, "bad distance symbol {s}"),
            InflateError::DistanceTooFar => write!(f, "back-reference before output start"),
        }
    }
}

impl std::error::Error for InflateError {}

/// LSB-first bit reader, as DEFLATE packs everything except Huffman codes.
struct BitReader<'a> {
    data: &'a [u8],
    bitpos: usize,
}

impl<'a> BitReader<'a> {
    fn new(data: &'a [u8], bytepos: usize) -> Self {
        BitReader { data, bitpos: bytepos * 8 }
    }

    fn bit(&mut self) -> Result<u32, InflateError> {
        let byte = *self.data.get(self.bitpos / 8).ok_or(InflateError::Truncated)?;
        let value = ((byte >> (self.bitpos % 8)) & 1) as u32;
        self.bitpos += 1;
        Ok(value)
    }

    fn bits(&mut self, count: u32) -> Result<u32, InflateError> {
        let mut value = 0u32;
        for i in 0..count {
            value |= self.bit()? << i;
        }
        Ok(value)
    }

    fn align_byte(&mut self) {
        self.bitpos = (self.bitpos + 7) & !7;
    }

    /// One whole byte; only called after [`Self::align_byte`].
    fn byte(&mut self) -> Result<u8, InflateError> {
        let byte = *self.data.get(self.bitpos / 8).ok_or(InflateError::Truncated)?;
        self.bitpos += 8;
        Ok(byte)
    }
}

/// A canonical Huffman code: symbols sorted by (length, symbol), decoded by walking
/// the code space length by length.
struct Huffman {
    counts: [u16; 16],
    symbols: Vec<u16>,
}

impl Huffman {
    fn build(lengths: &[u8]) -> Result<Huffman, InflateError> {
        let mut counts = [0u16; 16];
        for &len in lengths {
            if len > 15 {
                return Err(InflateError::BadCodeLengths);
            }
            counts[len as usize] += 1;
        }
        counts[0] = 0;
        // Over-subscription check: doubling the free slots each length must cover
        // the codes of that length. (An under-subscribed code is tolerated: a valid
        // stream never reads the missing codes, and DEFLATE's one-symbol distance
        // code is legitimately incomplete.)
        let mut left: i32 = 1;
        for len in 1..16 {
            left <<= 1;
            left -= counts[len] as i32;
            if left < 0 {
                return Err(InflateError::BadCodeLengths);
            }
        }
        let mut symbols = vec![0u16; counts.iter().sum::<u16>() as usize];
        let mut offs = [0u16; 16];
        for len in 1..15 {
            offs[len + 1] = offs[len] + counts[len];
        }
        for (symbol, &len) in lengths.iter().enumerate() {
            if len != 0 {
                symbols[offs[len as usize] as usize] = symbol as u16;
                offs[len as usize] += 1;
            }
        }
        Ok(Huffman { counts, symbols })
    }

    fn decode(&self, br: &mut BitReader) -> Result<u16, InflateError> {
        let mut code: i32 = 0;
        let mut first: i32 = 0;
        let mut index: i32 = 0;
        for len in 1..16 {
            code |= br.bit()? as i32;
            let count = self.counts[len] as i32;
            if code - first < count {
                return Ok(self.symbols[(index + (code - first)) as usize]);
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        Err(InflateError::BadCodeLengths)
    }
}

const LENGTH_BASE: [u16; 29] = [
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131,
    163, 195, 227, 258,
];
const LENGTH_EXTRA: [u32; 29] = [
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
];
const DIST_BASE: [u16; 30] = [
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537,
    2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
];
const DIST_EXTRA: [u32; 30] = [
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13,
    13,
];

fn fixed_tables() -> (Huffman, Huffman) {
    let mut lit_lengths = [0u8; 288];
    for (i, len) in lit_lengths.iter_mut().enumerate() {
        *len = match i {
            0..=143 => 8,
            144..=255 => 9,
            256..=279 => 7,
            _ => 8,
        };
    }
    let lit = Huffman::build(&lit_lengths).expect("the fixed literal code is complete");
    let dist = Huffman::build(&[5u8; 30]).expect("the fixed distance code is complete");
    (lit, dist)
}

fn dynamic_tables(br: &mut BitReader) -> Result<(Huffman, Huffman), InflateError> {
    let hlit = br.bits(5)? as usize + 257;
    let hdist = br.bits(5)? as usize + 1;
    let hclen = br.bits(4)? as usize + 4;
    if hlit > 286 || hdist > 30 {
        return Err(InflateError::BadCodeLengths);
    }
    // The code-length code's own lengths arrive in this fixed order.
    const ORDER: [usize; 19] = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];
    let mut clen_lengths = [0u8; 19];
    for (i, &slot) in ORDER.iter().take(hclen).enumerate() {
        clen_lengths[slot] = br.bits(3)? as u8;
    }
    let clen = Huffman::build(&clen_lengths)?;
    let total = hlit + hdist;
    let mut lengths = vec![0u8; total];
    let mut i = 0usize;
    while i < total {
        match clen.decode(br)? {
            sym @ 0..=15 => {
                lengths[i] = sym as u8;
                i += 1;
            }
            16 => {
                if i == 0 {
                    return Err(InflateError::BadCodeLengths);
                }
                let prev = lengths[i - 1];
                let rep = 3 + br.bits(2)? as usize;
                if i + rep > total {
                    return Err(InflateError::BadCodeLengths);
                }
                for _ in 0..rep {
                    lengths[i] = prev;
                    i += 1;
                }
            }
            17 => {
                let rep = 3 + br.bits(3)? as usize;
                if i + rep > total {
                    return Err(InflateError::BadCodeLengths);
                }
                i += rep; // lengths are zero-initialised
            }
            18 => {
                let rep = 11 + br.bits(7)? as usize;
                if i + rep > total {
                    return Err(InflateError::BadCodeLengths);
                }
                i += rep;
            }
            _ => return Err(InflateError::BadCodeLengths),
        }
    }
    Ok((Huffman::build(&lengths[..hlit])?, Huffman::build(&lengths[hlit..])?))
}

fn inflate_codes(
    br: &mut BitReader,
    out: &mut Vec<u8>,
    lit: &Huffman,
    dist: &Huffman,
) -> Result<(), InflateError> {
    loop {
        let sym = lit.decode(br)?;
        if sym < 256 {
            out.push(sym as u8);
        } else if sym == 256 {
            return Ok(());
        } else {
            let idx = (sym - 257) as usize;
            if idx >= LENGTH_BASE.len() {
                return Err(InflateError::BadLiteralLength(sym));
            }
            let len = LENGTH_BASE[idx] as usize + br.bits(LENGTH_EXTRA[idx])? as usize;
            let dsym = dist.decode(br)?;
            if dsym as usize >= DIST_BASE.len() {
                return Err(InflateError::BadDistance(dsym));
            }
            let back =
                DIST_BASE[dsym as usize] as usize + br.bits(DIST_EXTRA[dsym as usize])? as usize;
            if back > out.len() {
                return Err(InflateError::DistanceTooFar);
            }
            let start = out.len() - back;
            for i in 0..len {
                let byte = out[start + i];
                out.push(byte);
            }
        }
    }
}

/// Inflates a raw DEFLATE stream (no zlib/gzip framing).
pub fn decompress(data: &[u8]) -> Result<Vec<u8>, InflateError> {
    let mut br = BitReader::new(data, 0);
    let mut out = Vec::new();
    loop {
        let bfinal = br.bits(1)?;
        match br.bits(2)? {
            0 => {
                br.align_byte();
                let len = br.byte()? as usize | (br.byte()? as usize) << 8;
                let nlen = br.byte()? as usize | (br.byte()? as usize) << 8;
                if len != (!nlen & 0xffff) {
                    return Err(InflateError::BadStoredLength);
                }
                for _ in 0..len {
                    out.push(br.byte()?);
                }
            }
            1 => {
                let (lit, dist) = fixed_tables();
                inflate_codes(&mut br, &mut out, &lit, &dist)?;
            }
            2 => {
                let (lit, dist) = dynamic_tables(&mut br)?;
                inflate_codes(&mut br, &mut out, &lit, &dist)?;
            }
            _ => return Err(InflateError::BadBlockType),
        }
        if bfinal == 1 {
            return Ok(out);
        }
    }
}

/// Inflates a zlib stream (RFC 1950) — Anvil compression type 2.
pub fn zlib_decompress(data: &[u8]) -> Result<Vec<u8>, InflateError> {
    if data.len() < 2 {
        return Err(InflateError::Truncated);
    }
    let (cmf, flg) = (data[0], data[1]);
    if ((cmf as u32) << 8 | flg as u32) % 31 != 0 || cmf & 0x0f != 8 || flg & 0x20 != 0 {
        // Bad framing, not DEFLATE, or a preset dictionary (which Anvil never writes).
        return Err(InflateError::BadZlibHeader);
    }
    decompress(&data[2..])
}

/// Inflates a gzip stream (RFC 1952) — Anvil compression type 1.
pub fn gzip_decompress(data: &[u8]) -> Result<Vec<u8>, InflateError> {
    if data.len() < 10 || data[0] != 0x1f || data[1] != 0x8b || data[2] != 8 {
        return Err(InflateError::BadGzipHeader);
    }
    let flg = data[3];
    let mut pos = 10usize;
    if flg & 0x04 != 0 {
        // FEXTRA: a subfield block of a stated length.
        if pos + 2 > data.len() {
            return Err(InflateError::Truncated);
        }
        let xlen = data[pos] as usize | (data[pos + 1] as usize) << 8;
        pos += 2 + xlen;
    }
    for flag in [0x08u8, 0x10] {
        // FNAME / FCOMMENT: zero-terminated strings.
        if flg & flag != 0 {
            while pos < data.len() && data[pos] != 0 {
                pos += 1;
            }
            pos += 1;
        }
    }
    if flg & 0x02 != 0 {
        pos += 2; // FHCRC
    }
    if pos > data.len() {
        return Err(InflateError::Truncated);
    }
    decompress(&data[pos..])
}

#[cfg(test)]
mod tests {
    use super::*;

    // Reference streams produced by zlib itself (Python's zlib module) over the
    // plaintexts below: a stored block, a default stream, a large dynamic-Huffman
    // stream, and the same short text in a gzip wrapper.
    const TEXT_A: &[u8] = b"hello from the rust prototype, over and over and over.";
    const TEXT_B: &[u8] = b"The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. 0123456789";
    const TEXT_C: &[u8] = b"offset region chunk obsidian bedrock bedrock sector region length gzip palette header water section chunk palette lantern bedrock zlib index chunk gzip lantern compression offset compression gzip water bedrock anvil header obsidian chunk nibble compression water dirt obsidian sector lantern dirt region palette lava region stone stone index obsidian section anvil gzip region lava palette gzip grass offset index stone header lantern compression palette section length bedrock grass palette bedrock region lava obsidian anvil offset stone nibble stone stone lantern length obsidian compression length offset palette index offset nibble gzip bedrock nibble anvil lava obsidian offset compression gzip bedrock length dirt section bedrock section dirt lava obsidian palette lantern header compression dirt lantern offset nbt lava offset anvil sector obsidian sector bedrock gzip gzip obsidian header water header lava stone bedrock sector zlib nbt palette section region sector offset nibble length water index palette lava lava index anvil zlib obsidian gzip chunk length region length gzip obsidian offset dirt region grass water nibble anvil chunk obsidian zlib nibble zlib region offset grass offset zlib index lantern sector stone nibble gzip zlib chunk index dirt nbt chunk region stone grass bedrock section bedrock header palette palette nbt palette gzip sector sector length nbt gzip nibble obsidian zlib index water lantern gzip compression lantern compression grass lava length offset stone anvil zlib";

    const BLOB_STORED: &[u8] = &[0x78,0x01,0x01,0x36,0x00,0xc9,0xff,0x68,0x65,0x6c,0x6c,0x6f,0x20,0x66,0x72,0x6f,0x6d,0x20,0x74,0x68,0x65,0x20,0x72,0x75,0x73,0x74,0x20,0x70,0x72,0x6f,0x74,0x6f,0x74,0x79,0x70,0x65,0x2c,0x20,0x6f,0x76,0x65,0x72,0x20,0x61,0x6e,0x64,0x20,0x6f,0x76,0x65,0x72,0x20,0x61,0x6e,0x64,0x20,0x6f,0x76,0x65,0x72,0x20,0x61,0x6e,0x64,0x20,0x6f,0x76,0x65,0x72,0x2e,0x2c,0x93,0x13,0xe2];
    const BLOB_DEFAULT: &[u8] = &[0x78,0x9c,0x0b,0xc9,0x48,0x55,0x28,0x2c,0xcd,0x4c,0xce,0x56,0x48,0x2a,0xca,0x2f,0xcf,0x53,0x48,0xcb,0xaf,0x50,0xc8,0x2a,0xcd,0x2d,0x28,0x56,0xc8,0x2f,0x4b,0x2d,0x52,0x28,0x01,0x4a,0xe7,0x24,0x56,0x55,0x2a,0xa4,0xe4,0xa7,0xeb,0x29,0x84,0x8c,0x2a,0x1e,0x49,0x8a,0x0d,0x0c,0x8d,0x8c,0x4d,0x4c,0xcd,0xcc,0x2d,0x2c,0x01,0xde,0x05,0xc3,0xe2];
    const BLOB_DYNAMIC: &[u8] = &[0x78,0xda,0x75,0x54,0xd1,0x72,0xc3,0x20,0x0c,0xfb,0x15,0x7e,0x8d,0x24,0x34,0xe5,0x9a,0x41,0x0e,0x58,0xb7,0xeb,0xd7,0xaf,0x58,0x16,0x01,0xae,0x7b,0x21,0x09,0x18,0x49,0x96,0xed,0xc4,0xdb,0x2d,0xbb,0x62,0x92,0xdb,0x7d,0x0c,0x66,0xbd,0x7f,0x87,0x87,0x89,0x4b,0xf6,0x9b,0xb7,0xc1,0x2c,0x6e,0x4b,0x71,0x7d,0xb4,0x67,0x76,0x6b,0x89,0x89,0xc1,0x87,0x0b,0x7b,0xb9,0x9b,0xfd,0xe5,0x4f,0x73,0xda,0xc3,0x95,0xe2,0xcc,0xdd,0xd9,0xcd,0x25,0xf3,0x63,0xcb,0x7b,0xad,0xe1,0x17,0x2a,0x43,0x0e,0x1b,0xde,0x87,0x17,0xf8,0xeb,0xf0,0x8b,0xf1,0x61,0x73,0xbf,0x1a,0x28,0x80,0x8c,0x5a,0xe3,0xd7,0x99,0x5c,0xce,0x15,0x27,0x42,0x6b,0xbf,0x25,0xb1,0x60,0x23,0x9e,0x0d,0x4f,0x7f,0x50,0x48,0x4b,0x05,0xd0,0xc1,0x2f,0xcb,0xe1,0x06,0x04,0x5c,0xde,0x7c,0x2a,0x57,0xb0,0xe6,0x49,0x0d,0x72,0xa8,0x49,0x5f,0x59,0x3c,0x2d,0xf7,0x72,0x89,0xc1,0xe9,0x8a,0x44,0x06,0xa4,0x1a,0x02,0x51,0xa2,0x96,0xee,0x55,0x00,0xa2,0xc9,0xc1,0x9e,0x6c,0xce,0x4c,0x12,0x38,0xc0,0xd4,0x5c,0x3e,0x59,0x42,0x00,0xf2,0x68,0x4d,0xe8,0x05,0x20,0x19,0xc4,0xdd,0x5e,0x41,0x53,0x0a,0x85,0xca,0x0e,0x5e,0x75,0xab,0x4f,0x8f,0x1a,0x94,0xe7,0xb2,0xb7,0xd3,0xc4,0x33,0x40,0x91,0x5c,0x8d,0xc1,0xa6,0x22,0x4b,0xda,0x54,0xa5,0x7b,0xd0,0x31,0x6a,0xfb,0xaf,0xf0,0xbc,0xaa,0x8c,0x52,0x27,0x3a,0xd1,0xf7,0x6c,0xfd,0x96,0xc3,0x11,0x76,0xee,0x48,0xf5,0xb9,0xa7,0xd1,0x5b,0x38,0xa7,0xf8,0x85,0x40,0xf8,0x86,0x62,0xed,0x99,0xb9,0x87,0x5a,0x25,0xa4,0xc2,0x75,0x69,0x11,0xc3,0xac,0xb4,0x1a,0xbf,0x71,0x61,0xf5,0x34,0x74,0x32,0x26,0x95,0x7a,0x2e,0x39,0x9b,0x50,0xf9,0x07,0x83,0xd5,0x18,0x50,0xa0,0x02,0x43,0x03,0xcb,0x82,0x7d,0x64,0x21,0x2c,0x4d,0xa1,0xe8,0xc5,0xe4,0x28,0xd2,0x87,0xd1,0x9f,0xab,0xd4,0x4f,0x0b,0xfa,0x0f,0xf4,0x43,0x7d,0xa7,0x1f,0x0d,0x92,0x43,0x80,0xbc,0xeb,0x7d,0x85,0x1c,0x26,0xa3,0xfb,0x5f,0xb0,0x30,0x9a,0xfb,0xd0,0xb5,0xa2,0x4d,0x62,0xc1,0x85,0x1b,0x22,0xae,0xba,0x88,0xcd,0x61,0x80,0xc1,0x32,0xf7,0x0d,0xbf,0xb5,0x40,0xb4,0x8f,0xcf,0xbe,0x22,0x42,0x49,0x2d,0xfa,0x0b,0x81,0x51,0x35,0x4a,0x4e,0x55,0xdc,0x98,0x38,0xa4,0xc1,0x25,0xa6,0x04,0xeb,0xfb,0xa9,0xfa,0x30,0xfd,0x50,0x8c,0x4a,0x0e,0x43,0x87,0x84,0xae,0x92,0xfe,0x01,0xdb,0x85,0x38,0x8b];
    const BLOB_GZIP: &[u8] = &[0x1f,0x8b,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0xcb,0x48,0xcd,0xc9,0xc9,0x57,0x48,0x2b,0xca,0xcf,0x55,0x28,0xc9,0x48,0x55,0x28,0x2a,0x2d,0x2e,0x51,0x28,0x28,0xca,0x2f,0xc9,0x2f,0xa9,0x2c,0x48,0xd5,0x51,0xc8,0x2f,0x4b,0x2d,0x52,0x48,0xcc,0x4b,0x41,0x65,0xe8,0x01,0x00,0xab,0xb3,0x22,0x55,0x36,0x00,0x00,0x00];

    #[test]
    fn stored_blocks_roundtrip() {
        assert_eq!(zlib_decompress(BLOB_STORED).unwrap(), TEXT_A);
    }

    #[test]
    fn default_stream_roundtrips() {
        assert_eq!(zlib_decompress(BLOB_DEFAULT).unwrap(), TEXT_B);
    }

    #[test]
    fn dynamic_huffman_roundtrips() {
        assert_eq!(zlib_decompress(BLOB_DYNAMIC).unwrap(), TEXT_C);
    }

    #[test]
    fn gzip_wrapper_roundtrips() {
        assert_eq!(gzip_decompress(BLOB_GZIP).unwrap(), TEXT_A);
    }

    #[test]
    fn truncated_and_bogus_streams_are_errors() {
        assert_eq!(zlib_decompress(&BLOB_DYNAMIC[..40]), Err(InflateError::Truncated));
        assert_eq!(zlib_decompress(b"not zlib at all"), Err(InflateError::BadZlibHeader));
        assert_eq!(gzip_decompress(BLOB_DEFAULT), Err(InflateError::BadGzipHeader));
    }
}
