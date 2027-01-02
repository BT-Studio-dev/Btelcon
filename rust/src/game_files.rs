//! Is a Minecraft version actually installed under a game root? Mirrors the C++
//! installer's `GameFiles::isInstalled` marker checks — the `installed.json` marker
//! naming the version (written last, after every hash verified), the sounds file the
//! asset index downloads, and the client jar's extracted `data/` folder. Falcon's own
//! data tables join the check when the Rust engine reads them (a later phase).

use crate::json::{self, Json};
use std::path::{Path, PathBuf};

/// The folder one version installs into: `<root>/<version>`.
pub fn version_dir(root: &Path, version: &str) -> PathBuf {
    root.join(version)
}

/// Whether `version` is fully installed under `root`.
pub fn is_installed(root: &Path, version: &str) -> bool {
    let dir = version_dir(root, version);
    let Ok(marker) = std::fs::read_to_string(dir.join("installed.json")) else {
        return false;
    };
    let id_ok = json::parse(&marker)
        .ok()
        .and_then(|j| j.get("id").and_then(Json::as_str).map(|id| id == version))
        .unwrap_or(false);
    id_ok
        && dir.join("assets/minecraft/sounds.json").exists()
        && dir.join("data/minecraft").is_dir()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp_root(name: &str) -> PathBuf {
        let root = std::env::temp_dir().join(format!("btelcon-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        root
    }

    #[test]
    fn installed_marker_checks() {
        let root = temp_root("install-marker");
        let dir = version_dir(&root, "26.4");
        std::fs::create_dir_all(dir.join("assets/minecraft")).unwrap();
        std::fs::create_dir_all(dir.join("data/minecraft")).unwrap();
        std::fs::write(dir.join("assets/minecraft/sounds.json"), "{}").unwrap();

        // No marker yet: an interrupted install is not an install.
        assert!(!is_installed(&root, "26.4"));

        std::fs::write(dir.join("installed.json"), r#"{"id":"26.4","assets":4096}"#).unwrap();
        assert!(is_installed(&root, "26.4"));
        assert!(!is_installed(&root, "26.3"));

        // A marker naming another version does not count for this one.
        std::fs::write(dir.join("installed.json"), r#"{"id":"26.3"}"#).unwrap();
        assert!(!is_installed(&root, "26.4"));

        // Nor does a marker alone, without the files it vouches for.
        std::fs::write(dir.join("installed.json"), r#"{"id":"26.4"}"#).unwrap();
        std::fs::remove_file(dir.join("assets/minecraft/sounds.json")).unwrap();
        assert!(!is_installed(&root, "26.4"));

        std::fs::remove_dir_all(&root).unwrap();
    }
}
