# Btelcon in Rust — prototype

A from-scratch Rust reimplementation of the Falcon client for **Minecraft Java 26.4**.
The shipping game is still the C++ engine in the repository root; this crate grows beside
it, module by module, until it can replace it. Nothing here is playable yet — this is the
foundation everything else will stand on.

## Build and test

Standard library only — no crates to download, builds offline:

```sh
cargo build --release   # the demo binary: target/release/btelcon
cargo test              # unit tests for every module
cargo run               # builds one superflat chunk and "renders" it headlessly
```

Run it with `--version` or `--help`. CI (`.github/workflows/rust.yml`) runs `cargo test`
and a release build on every change under `rust/`.

## Layout

| File | What it is |
|---|---|
| `src/version.rs` | The target release: game 26.4, protocol 778, world version 5136 (mirrors `../version.json`). |
| `src/world/mod.rs` | Chunk storage: 16×384×16 columns, `y` from −64, floor-division chunk math. |
| `src/world/registry.rs` | Block ids and their `minecraft:` names (grows into the full registry). |
| `src/net/mod.rs` | Wire primitives: signed varints, the default server port. |
| `src/render/mod.rs` | The `Renderer` trait every backend implements; `HeadlessRenderer` counts instead of drawing. |
| `src/main.rs` | The headless demo entry point. |

## How the port proceeds

Each phase mirrors a subsystem of the C++ engine, keeping the same shapes and constants
so behaviour can be compared side by side:

1. **World storage** (done) — chunks, block registry, light arrays.
2. **Real files: reading** (done) — NBT, DEFLATE, Anvil region decoding into chunks, stored light; plus the lighting pass for generated chunks. **Generation & saving** next: terrain/superflat generation and Anvil writing.
3. **Meshing** — CPU side done (exposed faces with per-face light); quad expansion, UVs and GPU buffers arrive with rendering.
4. **GPU rendering** — a wgpu backend (desktop + Android from one API), sky/fog/lightmap.
5. **Networking** — login, chunk streaming, the packet table on top of the varint codec.
6. **Game loop & UI** — input, the HUD/menus, launcher integration.

The C++ tree stays the product until a phase can replace it outright; the two are never
mixed in one binary.
