//! The game version this client speaks. These constants mirror `version.json` in the
//! repository root (the C++ engine reads the same file), so the two implementations
//! always agree about which Minecraft Java release they target.

/// Minecraft Java version, e.g. "26.4".
pub const GAME_VERSION: &str = "26.4";
/// Network protocol version of that release.
pub const PROTOCOL_VERSION: i32 = 778;
/// Format version of saved worlds.
pub const WORLD_VERSION: i32 = 5136;
/// Release series ("main").
pub const SERIES_ID: &str = "main";

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn targets_26_4() {
        assert_eq!(GAME_VERSION, "26.4");
        assert_eq!(PROTOCOL_VERSION, 778);
        assert_eq!(WORLD_VERSION, 5136);
        assert_eq!(SERIES_ID, "main");
    }
}
