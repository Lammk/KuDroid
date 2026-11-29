#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace kudroid {

// Paint shader kinds shared by android.graphics.Shader and the native renderers.
enum ShaderKind { kShaderNone = 0, kShaderLinear = 1, kShaderRadial = 2, kShaderSweep = 3, kShaderBitmap = 4 };

// Shader parameters; colours and bitmap texels are straight ARGB.
struct ShaderSpec {
    int kind = kShaderNone;
    // Pixel position to shader space: u = m[0]x + m[1]y + m[2], v = m[3]x + m[4]y + m[5].
    double m[6] = {1, 0, 0, 0, 1, 0};
    // Linear: x0, y0, x1, y1. Radial: cx, cy, radius. Sweep: cx, cy.
    float geom[4] = {0, 0, 0, 0};
    const uint32_t* colors = nullptr;
    const float* stops = nullptr;  // null: evenly spaced
    int count = 0;
    int tileX = 0;  // 0 clamp, 1 repeat, 2 mirror
    int tileY = 0;
    const uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
};

inline double ShaderTile(double t, int tile) {
    if (tile == 1) return t - std::floor(t);
    if (tile == 2) {
        const double m = t - 2.0 * std::floor(t * 0.5);
        return m > 1.0 ? 2.0 - m : m;
    }
    return std::clamp(t, 0.0, 1.0);
}

inline int ShaderTileIndex(double coordinate, int size, int tile) {
    const double floored = std::floor(coordinate);
    if (!std::isfinite(floored)) return 0;
    const long long i = static_cast<long long>(std::clamp(floored, -1e15, 1e15));
    if (tile == 1) return static_cast<int>(((i % size) + size) % size);
    if (tile == 2) {
        const long long period = 2LL * size;
        const long long k = ((i % period) + period) % period;
        return static_cast<int>(k < size ? k : period - 1 - k);
    }
    return static_cast<int>(std::clamp<long long>(i, 0, size - 1));
}

inline uint32_t ShaderLerp(uint32_t a, uint32_t b, double f) {
    uint32_t out = 0;
    for (int shift : {24, 16, 8, 0}) {
        const double ca = (a >> shift) & 255, cb = (b >> shift) & 255;
        out |= static_cast<uint32_t>(std::lround(ca + (cb - ca) * f)) << shift;
    }
    return out;
}

// A zero-length gradient draws its last colour when clamped, else the average colour.
inline uint32_t ShaderDegenerate(const ShaderSpec& s) {
    if (s.tileX == 0) return s.colors[s.count - 1];
    uint32_t out = 0;
    for (int shift : {24, 16, 8, 0}) {
        double sum = 0;
        for (int i = 0; i < s.count; ++i) sum += (s.colors[i] >> shift) & 255;
        out |= static_cast<uint32_t>(std::lround(sum / s.count)) << shift;
    }
    return out;
}

// Gradient colour at an already tiled position in [0, 1].
inline uint32_t ShaderGradientAt(const ShaderSpec& s, double t) {
    if (s.count == 1) return s.colors[0];
    auto position = [&](int i) -> double {
        return s.stops != nullptr ? s.stops[i] : static_cast<double>(i) / (s.count - 1);
    };
    if (!(t > position(0))) return s.colors[0];
    for (int i = 1; i < s.count; ++i) {
        const double p0 = position(i - 1), p1 = position(i);
        if (t <= p1) {
            return p1 > p0 ? ShaderLerp(s.colors[i - 1], s.colors[i], (t - p0) / (p1 - p0)) : s.colors[i];
        }
    }
    return s.colors[s.count - 1];
}

inline bool IsGradientShader(const ShaderSpec& s) {
    return (s.kind == kShaderLinear || s.kind == kShaderRadial || s.kind == kShaderSweep) &&
           s.colors != nullptr && s.count > 0;
}

// Untiled gradient position at shader-space point (u, v); false for a degenerate gradient.
inline bool GradientPosition(const ShaderSpec& s, double u, double v, double* t) {
    if (s.kind == kShaderLinear) {
        const double dx = s.geom[2] - s.geom[0], dy = s.geom[3] - s.geom[1];
        const double length2 = dx * dx + dy * dy;
        if (length2 <= 1e-12) return false;
        *t = ((u - s.geom[0]) * dx + (v - s.geom[1]) * dy) / length2;
        return true;
    }
    if (s.kind == kShaderRadial) {
        if (s.geom[2] <= 1e-6f) return false;
        *t = std::hypot(u - s.geom[0], v - s.geom[1]) / s.geom[2];
        return true;
    }
    constexpr double kTwoPi = 6.283185307179586;
    double angle = std::atan2(v - s.geom[1], u - s.geom[0]);
    if (angle < 0) angle += kTwoPi;
    *t = angle / kTwoPi;
    return true;
}

// Shader colour at position (x, y) of the space |s.m| maps from.
inline uint32_t EvaluateShader(const ShaderSpec& s, double x, double y) {
    const double u = s.m[0] * x + s.m[1] * y + s.m[2];
    const double v = s.m[3] * x + s.m[4] * y + s.m[5];
    if (s.kind == kShaderBitmap) {
        if (s.pixels == nullptr || s.width <= 0 || s.height <= 0) return 0;
        return s.pixels[static_cast<size_t>(ShaderTileIndex(v, s.height, s.tileY)) * s.width +
                        ShaderTileIndex(u, s.width, s.tileX)];
    }
    if (!IsGradientShader(s)) return 0;
    double t = 0;
    if (!GradientPosition(s, u, v, &t)) return ShaderDegenerate(s);
    return ShaderGradientAt(s, ShaderTile(t, s.tileX));
}

}  // namespace kudroid
