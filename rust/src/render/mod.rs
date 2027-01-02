//! The rendering sink. The C++ engine draws through OpenGL/Vulkan; the Rust port draws
//! the world through this trait, so world and network code can be built and tested
//! without a GPU. A real backend joins in a later phase (wgpu is the planned fit for
//! desktop + Android alike); until then [`HeadlessRenderer`] proves the pipeline of
//! data end to end.

use crate::world::Chunk;

/// What the renderer is handed each frame.
pub trait Renderer {
    fn begin_frame(&mut self);
    fn draw_chunk(&mut self, chunk: &Chunk);
    fn end_frame(&mut self);
}

/// A renderer that draws into counters instead of pixels.
#[derive(Debug, Default, PartialEq, Eq)]
pub struct HeadlessRenderer {
    frames: u64,
    chunks_drawn: u64,
    blocks_seen: u64,
}

impl HeadlessRenderer {
    pub fn frames(&self) -> u64 {
        self.frames
    }

    pub fn chunks_drawn(&self) -> u64 {
        self.chunks_drawn
    }

    pub fn blocks_seen(&self) -> u64 {
        self.blocks_seen
    }
}

impl Renderer for HeadlessRenderer {
    fn begin_frame(&mut self) {}

    fn draw_chunk(&mut self, chunk: &Chunk) {
        self.chunks_drawn += 1;
        self.blocks_seen += chunk.count_non_air() as u64;
    }

    fn end_frame(&mut self) {
        self.frames += 1;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::world::{registry, Chunk, MIN_Y};

    #[test]
    fn headless_counts_frames_and_blocks() {
        let mut chunk = Chunk::new(0, 0);
        chunk.fill_layer(MIN_Y, registry::BEDROCK);
        let mut renderer = HeadlessRenderer::default();
        for _ in 0..3 {
            renderer.begin_frame();
            renderer.draw_chunk(&chunk);
            renderer.end_frame();
        }
        assert_eq!(renderer.frames(), 3);
        assert_eq!(renderer.chunks_drawn(), 3);
        assert_eq!(renderer.blocks_seen(), 3 * 16 * 16);
    }
}
