//! Btelcon (Rust prototype) — entry point.
//!
//! With no arguments this runs the headless demo: it builds one superflat chunk with the
//! same shapes the C++ engine uses, lights and meshes it, and feeds it through the
//! renderer trait, printing the version and block counts. `--anvil <region.mca> <cx> <cz>`
//! loads one real chunk out of a Mojang region file; `--status <game-root>` reports whether
//! Minecraft 26.4 is installed under a folder. `--version` prints just the game version;
//! `--help` usage. There is no window or network play yet — see `README.md`.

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
        println!("Usage: btelcon [--version] [--help] [--status <game-root>] [--anvil <region.mca> <chunk_x> <chunk_z>]");
        println!("No-window prototype demo: builds a superflat chunk and renders it headlessly.");
        println!("--status <game-root> reports whether Minecraft 26.4 is installed under that folder.");
        println!("--anvil loads one chunk from a real Mojang region file and reports its blocks and faces.");
        return;
    }

    if let Some(pos) = args.iter().position(|a| a == "--status") {
        let Some(root) = args.get(pos + 1) else {
            eprintln!("Usage: btelcon --status <game-root>");
            std::process::exit(2);
        };
        let root = std::path::Path::new(root);
        let installed = btelcon::game_files::is_installed(root, version::GAME_VERSION);
        println!(
            "{} (Minecraft {}): {}",
            root.display(),
            version::GAME_VERSION,
            if installed { "Installed" } else { "Not downloaded yet" }
        );
        return;
    }

    if let Some(pos) = args.iter().position(|a| a == "--anvil") {
        let usage = || {
            eprintln!("Usage: btelcon --anvil <region.mca> <chunk_x> <chunk_z>");
            std::process::exit(2);
        };
        let (Some(path), Some(cx), Some(cz)) =
            (args.get(pos + 1), args.get(pos + 2), args.get(pos + 3))
        else {
            usage()
        };
        let (Ok(cx), Ok(cz)) = (cx.parse::<i32>(), cz.parse::<i32>()) else {
            usage()
        };
        match RegionFile::open(path).and_then(|r| r.load_chunk(cx, cz)) {
            Ok(Some(chunk)) => {
                let mesh = mesh_chunk(&chunk);
                println!(
                    "{} chunk ({}, {}): {} non-air blocks, {} exposed faces",
                    path,
                    chunk.chunk_x(),
                    chunk.chunk_z(),
                    chunk.count_non_air(),
                    mesh.vertex_count()
                );
            }
            Ok(None) => println!("{}: no finished chunk at ({}, {})", path, cx, cz),
            Err(e) => {
                eprintln!("{}: {e}", path);
                std::process::exit(1);
            }
        }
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
