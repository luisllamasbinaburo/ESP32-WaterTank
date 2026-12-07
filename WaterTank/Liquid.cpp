// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Liquid.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float WallMargin = 2.5f;     // closest a particle center gets to a wall
float clamp(float x, float low, float high) { return std::max(low, std::min(high, x)); }
unsigned hash(unsigned x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
}

void Liquid::begin(int width, int height, int count) {
    const float h = Settings::SmoothingRadius;
    width_ = std::max(32, std::min(400, width));
    height_ = std::max(32, std::min(400, height));
    columns_ = int(std::ceil(width_ / h));
    rows_ = int(std::ceil(height_ / h));
    layers_ = int(std::ceil(Settings::BoxDepth / h));
    if (columns_ * rows_ * layers_ > MaxCells) rows_ = MaxCells / (columns_ * layers_);

    // Rest density is what a particle sees inside a perfect lattice at the
    // rest spacing, so spacing and radius can change without retuning.
    restDensity_ = 0;
    const int reach = int(std::ceil(h / Settings::Spacing));
    for (int i = -reach; i <= reach; ++i) for (int j = -reach; j <= reach; ++j) for (int k = -reach; k <= reach; ++k) {
        const float d = Settings::Spacing * std::sqrt(float(i * i + j * j + k * k));
        if (d > 0 && d < h) restDensity_ += (1 - d / h) * (1 - d / h);
    }

    const int across = std::max(1, int((width_ - 2 * WallMargin) / Settings::Spacing) + 1);
    const int deep = std::max(1, int((Settings::BoxDepth - 2 * WallMargin) / Settings::Spacing) + 1);
    const int tall = std::max(1, int((height_ - 2 * WallMargin) / Settings::Spacing));
    count_ = std::max(1, std::min({count, Settings::MaxParticles, across * deep * tall}));
    reset();
}

void Liquid::reset(float gravityY) {
    const float s = Settings::Spacing;
    const int across = std::max(1, int((width_ - 2 * WallMargin) / s) + 1);
    const int deep = std::max(1, int((Settings::BoxDepth - 2 * WallMargin) / s) + 1);
    const float zStep = deep > 1 ? (Settings::BoxDepth - 2 * WallMargin) / (deep - 1) : 0;
    const bool fromTop = !(gravityY < 0);
    for (int i = 0; i < count_; ++i) {
        auto& p = particles_[i];
        p = {};
        const int column = i % across, layer = (i / across) % deep, row = i / (across * deep);
        // A small deterministic jitter breaks up the lattice, so the falling
        // block splashes instead of landing as a rigid grid.
        const float jitter = (hash(unsigned(i)) & 1023) / 1023.0f - 0.5f;
        p.x = WallMargin + column * s + (row & 1) * 0.5f * s + jitter * 0.8f;
        p.z = WallMargin + layer * zStep + jitter * 0.4f;
        p.y = fromTop ? WallMargin + row * s : height_ - WallMargin - row * s;
        p.vx = jitter * 12;
        p.oldX = p.x; p.oldY = p.y; p.oldZ = p.z;
        confine(i);
    }
    accumulator_ = droppedTime_ = 0;
}

int Liquid::cellOf(const Particle& p) const {
    const float h = Settings::SmoothingRadius;
    const int x = std::max(0, std::min(columns_ - 1, int(p.x / h)));
    const int y = std::max(0, std::min(rows_ - 1, int(p.y / h)));
    const int z = std::max(0, std::min(layers_ - 1, int(p.z / h)));
    return (z * rows_ + y) * columns_ + x;
}

void Liquid::grid() {
    std::fill(heads_, heads_ + columns_ * rows_ * layers_, int16_t(-1));
    for (int i = 0; i < count_; ++i) {
        const int cell = cellOf(particles_[i]);
        next_[i] = heads_[cell];
        heads_[cell] = int16_t(i);
    }
}

// Calls callback(i, j, nx, ny, nz, q) once for every pair closer than the
// smoothing radius, with n the unit vector from i to j and q = 1 - d / h.
template<class F> void Liquid::pairs(F callback) {
    const float h = Settings::SmoothingRadius, h2 = h * h;
    for (int i = 0; i < count_; ++i) {
        const auto& a = particles_[i];
        const int cx = std::max(0, std::min(columns_ - 1, int(a.x / h)));
        const int cy = std::max(0, std::min(rows_ - 1, int(a.y / h)));
        const int cz = std::max(0, std::min(layers_ - 1, int(a.z / h)));
        for (int z = std::max(0, cz - 1); z <= std::min(layers_ - 1, cz + 1); ++z)
            for (int y = std::max(0, cy - 1); y <= std::min(rows_ - 1, cy + 1); ++y)
                for (int x = std::max(0, cx - 1); x <= std::min(columns_ - 1, cx + 1); ++x)
                    for (int j = heads_[(z * rows_ + y) * columns_ + x]; j >= 0; j = next_[j]) {
                        if (j <= i) continue;
                        ++checks_;
                        const auto& b = particles_[j];
                        const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
                        const float d2 = dx * dx + dy * dy + dz * dz;
                        if (d2 >= h2) continue;
                        // Coincident centers get a deterministic separating normal.
                        if (d2 < 0.000001f) { callback(i, j, 1.0f, 0.0f, 0.0f, 0.999f); continue; }
                        const float d = std::sqrt(d2), inv = 1.0f / d;
                        callback(i, j, dx * inv, dy * inv, dz * inv, 1.0f - d / h);
                    }
    }
}

void Liquid::confine(int index) {
    auto& p = particles_[index];
    // Land a wall-clamped particle a random hair inside the wall, so particles
    // pushed into a corner never share coordinates (a density spike that
    // would throw them out again).
    const float inset = (hash(unsigned(index) * 31u + steps_) & 15) * 0.02f;
    const float right = width_ - WallMargin - 1, bottom = height_ - WallMargin - 1;
    const float back = Settings::BoxDepth - WallMargin;
    if (p.x < WallMargin) p.x = WallMargin + inset;
    if (p.x > right) p.x = right - inset;
    if (p.y < WallMargin) p.y = WallMargin + inset;
    if (p.y > bottom) p.y = bottom - inset;
    if (p.z < WallMargin) p.z = WallMargin + inset;
    if (p.z > back) p.z = back - inset;
}

void Liquid::step(float gx, float gy, float gz) {
    constexpr float dt = Settings::Step;
    ++steps_;
    // 1. Apply gravity and move every particle to a predicted position.
    for (int i = 0; i < count_; ++i) {
        auto& p = particles_[i];
        p.vx += gx * Settings::Gravity * dt;
        p.vy += gy * Settings::Gravity * dt;
        p.vz += gz * Settings::Gravity * dt;
        const float speed2 = p.vx * p.vx + p.vy * p.vy + p.vz * p.vz;
        if (speed2 > Settings::MaxSpeed * Settings::MaxSpeed) {
            const float scale = Settings::MaxSpeed / std::sqrt(speed2);
            p.vx *= scale; p.vy *= scale; p.vz *= scale;
        }
        p.oldX = p.x; p.oldY = p.y; p.oldZ = p.z;
        p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt;
        confine(i);
        p.density = p.nearDensity = 0;
        moveX_[i] = moveY_[i] = moveZ_[i] = 0;
    }
    grid();

    // 2. Densities, and Clavet viscosity in the same walk over the pairs.
    // Velocity is recovered from displacement at the end of the step, so a
    // velocity impulse can be applied as a position offset of impulse * dt.
    pairs([&](int i, int j, float nx, float ny, float nz, float q) {
        auto& a = particles_[i]; auto& b = particles_[j];
        const float q2 = q * q;
        a.density += q2; b.density += q2;
        a.nearDensity += q2 * q; b.nearDensity += q2 * q;
        const float closing = (a.vx - b.vx) * nx + (a.vy - b.vy) * ny + (a.vz - b.vz) * nz;
        if (closing <= 0) return;
        const float impulse = std::min(0.5f * closing, 0.5f * q *
            (Settings::ViscosityLinear * closing + Settings::ViscosityQuadratic * closing * closing)) * dt;
        moveX_[i] -= impulse * nx; moveY_[i] -= impulse * ny; moveZ_[i] -= impulse * nz;
        moveX_[j] += impulse * nx; moveY_[j] += impulse * ny; moveZ_[j] += impulse * nz;
    });

    // 3. Double-density relaxation. Pressure (signed) keeps the volume and,
    // where the liquid is sparse, pulls the surface together; near-pressure
    // (always positive) stops particles clumping.
    const float rest2 = 2 * restDensity_;
    pairs([&](int i, int j, float nx, float ny, float nz, float q) {
        const auto& a = particles_[i]; const auto& b = particles_[j];
        const float pressure = Settings::Pressure * (a.density + b.density - rest2);
        const float near = Settings::NearPressure * (a.nearDensity + b.nearDensity);
        const float push = clamp((pressure * q + near * q * q) * dt * dt * 0.5f, -0.35f, 1.2f);
        moveX_[i] -= nx * push; moveY_[i] -= ny * push; moveZ_[i] -= nz * push;
        moveX_[j] += nx * push; moveY_[j] += ny * push; moveZ_[j] += nz * push;
    });

    // 4. Apply the corrections, then measure velocity from the real motion.
    const float right = width_ - WallMargin - 1, bottom = height_ - WallMargin - 1;
    const float back = Settings::BoxDepth - WallMargin;
    for (int i = 0; i < count_; ++i) {
        auto& p = particles_[i];
        // Bound each correction, whatever the neighborhood density.
        p.x += clamp(moveX_[i], -1.8f, 1.8f);
        p.y += clamp(moveY_[i], -1.8f, 1.8f);
        p.z += clamp(moveZ_[i], -1.8f, 1.8f);
        confine(i);
        const float inX = p.vx, inY = p.vy, inZ = p.vz;
        p.vx = (p.x - p.oldX) / dt; p.vy = (p.y - p.oldY) / dt; p.vz = (p.z - p.oldZ) / dt;
        // On a wall: reflect the incoming normal speed and drag the tangential
        // speed a little.
        auto bounce = [](float& v, float incoming, bool low, bool high) {
            if (low && (v < 0 || incoming < 0)) v = std::max(std::fabs(v), std::fabs(incoming)) * Settings::Restitution;
            if (high && (v > 0 || incoming > 0)) v = -std::max(std::fabs(v), std::fabs(incoming)) * Settings::Restitution;
        };
        const bool l = p.x <= WallMargin + 0.4f, r = p.x >= right - 0.4f;
        const bool t = p.y <= WallMargin + 0.4f, d = p.y >= bottom - 0.4f;
        const bool f = p.z <= WallMargin + 0.4f, k = p.z >= back - 0.4f;
        bounce(p.vx, inX, l, r); bounce(p.vy, inY, t, d); bounce(p.vz, inZ, f, k);
        const float drag = 1 - Settings::WallFriction;
        if (l || r) { p.vy *= drag; p.vz *= drag; }
        if (t || d) { p.vx *= drag; p.vz *= drag; }
        if (f || k) { p.vx *= drag; p.vy *= drag; }
    }
}

int Liquid::update(float elapsed, float gx, float gy, float gz) {
    if (!std::isfinite(elapsed) || elapsed <= 0 || !std::isfinite(gx) || !std::isfinite(gy) || !std::isfinite(gz))
        return 0;
    gx = clamp(gx, -2, 2); gy = clamp(gy, -2, 2); gz = clamp(gz, -2, 2);
    // Drop excess time after a stall: the solver never takes a giant time step.
    const float accepted = std::min(elapsed, Settings::Step * Settings::MaxStepsPerFrame);
    droppedTime_ += elapsed - accepted;
    accumulator_ += accepted;
    checks_ = 0;
    int steps = 0;
    while (accumulator_ + 0.0000001f >= Settings::Step && steps < Settings::MaxStepsPerFrame) {
        step(gx, gy, gz); accumulator_ -= Settings::Step; ++steps;
    }
    accumulator_ = std::max(0.0f, accumulator_);
    return steps;
}

int Liquid::snapshot(Point3* out) const {
    for (int i = 0; i < count_; ++i) out[i] = {particles_[i].x, particles_[i].y, particles_[i].z};
    return count_;
}

void Liquid::impulse(float x, float y, float z) {
    for (int i = 0; i < count_; ++i) {
        particles_[i].vx += x; particles_[i].vy += y; particles_[i].vz += z;
    }
}
