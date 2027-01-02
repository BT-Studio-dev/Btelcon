//! Btelcon — a Rust reimplementation of the Falcon client for Minecraft Java 26.4.
//!
//! This crate is the foundation of the port: the same game version and protocol, the same
//! world shapes (16×384×16 chunks), growing module by module beside the shipping C++ engine.
//! It is **not playable yet** — see `README.md` for the roadmap and what each phase adds.
//! Everything here is standard-library only for now.

pub mod game_files;
pub mod inflate;
pub mod json;
pub mod nbt;
pub mod net;
pub mod render;
pub mod version;
pub mod world;
