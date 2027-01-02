//! Wire protocol pieces for Minecraft Java 26.4 (protocol [`crate::version::PROTOCOL_VERSION`]).
//!
//! The C++ client speaks the full packet set through its `Connection`/`Reader`/`Writer`;
//! this module starts with the primitives every packet shares — varints and the default
//! server port — and grows the packet table phase by phase.

/// The port a server address without an explicit port defaults to.
pub const DEFAULT_PORT: u16 = 25565;

/// Encodes Minecraft's signed varint: 7 bits per byte, little-endian, zig-zag via the
/// two's-complement bit pattern (so -1 is five bytes of `0xFF...0x7F`… `0xFF 0xFF 0xFF 0xFF 0x0F`).
pub fn encode_varint(value: i32) -> Vec<u8> {
    let mut bits = value as u32;
    let mut out = Vec::with_capacity(5);
    loop {
        let mut byte = (bits & 0x7F) as u8;
        bits >>= 7;
        if bits != 0 {
            byte |= 0x80;
        }
        out.push(byte);
        if bits == 0 {
            return out;
        }
    }
}

/// Decodes a varint from the front of `bytes`, returning the value and how many bytes it took.
pub fn decode_varint(bytes: &[u8]) -> Option<(i32, usize)> {
    let mut result: u32 = 0;
    for (i, &byte) in bytes.iter().enumerate() {
        result |= ((byte & 0x7F) as u32) << (7 * i);
        if byte & 0x80 == 0 {
            return Some((result as i32, i + 1));
        }
        if i == 4 {
            return None;
        }
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn varint_roundtrip() {
        for value in [0, 1, 63, 64, 127, 128, 255, 300, 778, 21_474_836_647, -1, -64, -2_147_483_648] {
            let encoded = encode_varint(value);
            assert!(encoded.len() <= 5);
            assert_eq!(decode_varint(&encoded), Some((value, encoded.len())), "value {value}");
        }
    }

    #[test]
    fn varint_known_bytes() {
        assert_eq!(encode_varint(0), vec![0x00]);
        assert_eq!(encode_varint(127), vec![0x7F]);
        assert_eq!(encode_varint(128), vec![0x80, 0x01]);
        assert_eq!(encode_varint(778), vec![0x8A, 0x06]);
        assert_eq!(encode_varint(-1), vec![0xFF, 0xFF, 0xFF, 0xFF, 0x0F]);
        assert_eq!(decode_varint(&[0x80, 0x01, 0x55]), Some((128, 2)));
    }

    #[test]
    fn varint_rejects_truncated_and_overlong() {
        assert_eq!(decode_varint(&[]), None);
        assert_eq!(decode_varint(&[0x80]), None);
        assert_eq!(decode_varint(&[0x80, 0x80, 0x80, 0x80, 0x80, 0x01]), None);
    }

    #[test]
    fn default_port_is_minecrafts() {
        assert_eq!(DEFAULT_PORT, 25565);
        assert_eq!(crate::version::PROTOCOL_VERSION, 778);
    }
}
