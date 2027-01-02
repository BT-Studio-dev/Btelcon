#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace falcon {

// What nearer ground hides of the far ground, as Voxy's occlusion culling does it on the graphics card: here the LODs are columns (solid from their top down), so a
// horizon is enough. For every direction round the camera it holds the steepest line of sight that solid ground is known to stop; a tile whose highest point lies under
// that line in every direction it spans cannot be seen. Feed it boxes near to far: `add` the ones wholly nearer than the one `hidden` is asked about.
// Everything is relative to the camera: x and z on the ground, y up. It errs to "visible".
class LodHorizon {
public:
    static constexpr int kBins = 512;

    void clear() { slope_.fill(-1.0e30f); }

    // Ground that is solid from `top` down, over the whole of the square.
    void add(float x0, float z0, float size, float top) {
        Span s;
        if (!span(x0, z0, size, s)) return;
        // The least any direction across the square is sure to be stopped at.
        const float slope = top > 0.0f ? top / s.far : top / s.near;
        const int first = static_cast<int>(std::ceil(s.from)), last = static_cast<int>(std::floor(s.to)) - 1;  // (only directions wholly inside it)
        for (int b = first; b <= last; ++b) {
            float& h = slope_[static_cast<std::size_t>(b & (kBins - 1))];
            h = std::max(h, slope);
        }
    }

    // Is a square whose highest point is `top` wholly under the horizon?
    [[nodiscard]] bool hidden(float x0, float z0, float size, float top) const {
        Span s;
        if (!span(x0, z0, size, s)) return false;
        const float slope = top > 0.0f ? top / s.near : top / s.far;  // (the steepest line of sight to anything in it)
        const int first = static_cast<int>(std::floor(s.from)), last = static_cast<int>(std::floor(s.to));
        for (int b = first; b <= last; ++b) {
            if (slope_[static_cast<std::size_t>(b & (kBins - 1))] < slope) return false;
        }
        return true;
    }

private:
    struct Span {
        float from, to;   // directions, in bins (from may be below zero)
        float near, far;  // distance on the ground to the nearest and the farthest point
    };

    // A measure that grows with the angle, without the trigonometry: 0..kBins round the circle.
    static float direction(float x, float z) {
        const float p = x / (std::abs(x) + std::abs(z));
        return (z < 0.0f ? 3.0f + p : 1.0f - p) * (static_cast<float>(kBins) / 4.0f);
    }

    static bool span(float x0, float z0, float size, Span& out) {
        const float x1 = x0 + size, z1 = z0 + size;
        const float nx = std::clamp(0.0f, x0, x1), nz = std::clamp(0.0f, z0, z1);
        out.near = std::sqrt(nx * nx + nz * nz);  // (not std::hypot: it is many times the price)
        if (out.near < 1.0f) return false;  // (the camera stands over it)
        const float fx = std::max(std::abs(x0), std::abs(x1)), fz = std::max(std::abs(z0), std::abs(z1));
        out.far = std::sqrt(fx * fx + fz * fz);
        const float middle = direction(x0 + size * 0.5f, z0 + size * 0.5f);
        float low = 0.0f, high = 0.0f;
        for (const float x : {x0, x1}) {
            for (const float z : {z0, z1}) {
                float d = direction(x, z) - middle;
                if (d > kBins / 2.0f) d -= kBins;
                if (d < -kBins / 2.0f) d += kBins;
                low = std::min(low, d);
                high = std::max(high, d);
            }
        }
        out.from = middle + low;
        out.to = middle + high;
        return true;
    }

    std::array<float, kBins> slope_{};
};

}  // namespace falcon
