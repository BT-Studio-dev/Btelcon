//! Btelcon (Rust prototype) — entry point.
//!
//! With no arguments this runs the headless demo: it builds one superflat chunk with the
//! same shapes the C++ engine uses and feeds it through the renderer trait, printing the
//! version and block counts. `--version` prints just the game version; `--help` usage.
//! There is no window, world generation or network play yet — see `README.md`.

use btelcon::render::{HeadlessRenderer, Renderer};
use btelcon::version;
use btelcon::world::anvil::RegionFile;
use btelcon::world::lighting::compute_lighting;
use btelcon::world::mesher::mesh_chunk;
use btelcon::world::{registry, Chunk, MIN_Y};

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if args.iter().any(|a| a == "--version" || a == "-V") {
        println!("Btelcon (Rust prototype) — Minecraft Java {}", version::GAME_VERSION);
        return;
    }
    if args.iter().any(|a| a == "--help" || a == "-h") {
        println!("Usage: btelcon [--version] [--help]");
        println!("No-window prototype demo: builds a superflat chunk and renders it headlessly.");
        return;
    }

    // A classic superflat: bedrock, dirt, dirt, grass (the C++ world's starting preset).
    let mut chunk = Chunk::new(0, 0);
    chunk.fill_layer(MIN_Y, registry::BEDROCK);
    chunk.fill_layer(MIN_Y + 1, registry::DIRT);
    chunk.fill_layer(MIN_Y + 2, registry::DIRT);
    chunk.fill_layer(MIN_Y + 3, registry::GRASS_BLOCK);

    compute_lighting(&mut chunk);
    let mesh = mesh_chunk(&chunk);

    let mut renderer = HeadlessRenderer::default();
    renderer.begin_frame();
    renderer.draw_chunk(&chunk);
    renderer.end_frame();

    println!(
        "Btelcon (Rust prototype) — Minecraft Java {} (protocol {})",
        version::GAME_VERSION,
        version::PROTOCOL_VERSION
    );
    println!(
        "chunk ({}, {}): {} non-air blocks, {} at the top layer's centre, drawn in {} frame(s)",
        chunk.chunk_x(),
        chunk.chunk_z(),
        chunk.count_non_air(),
        registry::name(chunk.get(8, MIN_Y + 3, 8)).unwrap_or("<unknown>"),
        renderer.frames()
    );
}
