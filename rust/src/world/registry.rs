//! Block ids and their names. In the full engine this table comes from the game's own
//! registry data (the C++ client reads `registries.json`); the port's skeleton starts with
//! the handful of blocks its tests and demo use, in the same `minecraft:` naming.

pub const AIR: u16 = 0;
pub const STONE: u16 = 1;
pub const GRASS_BLOCK: u16 = 2;
pub const DIRT: u16 = 3;
pub const BEDROCK: u16 = 4;
pub const OBSIDIAN: u16 = 5;
pub const END_STONE: u16 = 6;
pub const LAVA: u16 = 7;

const NAMES: [&str; 8] = [
    "minecraft:air",
    "minecraft:stone",
    "minecraft:grass_block",
    "minecraft:dirt",
    "minecraft:bedrock",
    "minecraft:obsidian",
    "minecraft:end_stone",
    "minecraft:lava",
];

/// The registry name of a block id, if this build knows it.
pub fn name(block: u16) -> Option<&'static str> {
    NAMES.get(block as usize).copied()
}

/// The id registered under a name like `"minecraft:obsidian"`.
pub fn by_name(name: &str) -> Option<u16> {
    NAMES.iter().position(|&n| n == name).map(|i| i as u16)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_roundtrip() {
        for (id, expected) in [(AIR, "minecraft:air"), (OBSIDIAN, "minecraft:obsidian"), (LAVA, "minecraft:lava")] {
            assert_eq!(name(id), Some(expected));
            assert_eq!(by_name(expected), Some(id));
        }
        assert_eq!(name(999), None);
        assert_eq!(by_name("minecraft:unobtainium"), None);
        assert_eq!(by_name("obsidian"), None);
    }
}
