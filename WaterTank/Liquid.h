// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "Config.h"
#include <cstdint>

// One particle of liquid. x, y are screen pixels; z is the depth behind the
// glass, from 0 (front) to the box depth (back).
// Particle position only: what the renderer needs, copied between cores.
struct Point3 { float x, y, z; };

struct Particle {
    float x, y, z, vx, vy, vz;
    float oldX, oldY, oldZ;
    float density, nearDensity;
};

// Particle liquid in a thin 3D box behind the screen, solved with Clavet's
// double-density relaxation.
class Liquid {
public:
    void begin(int width, int height, int count = Settings::ParticleCount);
    // Drops the liquid as a block from the side opposite to gravity.
    void reset(float gravityY = 1);
    // Gravity in g, screen axes: x right, y down, z into the screen.
    // Returns the number of fixed steps taken.
    int update(float elapsed, float gravityX, float gravityY, float gravityZ = 0);
    // Copies the particle positions; returns how many.
    int snapshot(Point3* out) const;
    void impulse(float x, float y, float z = 0);
    int count() const { return count_; }
    int width() const { return width_; }
    int height() const { return height_; }
    float depth() const { return Settings::BoxDepth; }
    float restDensity() const { return restDensity_; }
    const Particle& particle(int index) const { return particles_[index]; }
    uint32_t candidateChecks() const { return checks_; }
    float droppedTime() const { return droppedTime_; }
private:
    static constexpr int MaxCells = 2400;
    Particle particles_[Settings::MaxParticles]{};
    float moveX_[Settings::MaxParticles]{}, moveY_[Settings::MaxParticles]{}, moveZ_[Settings::MaxParticles]{};
    int16_t heads_[MaxCells]{}, next_[Settings::MaxParticles]{};
    int count_ = 0, width_ = 135, height_ = 240, columns_ = 0, rows_ = 0, layers_ = 0;
    float accumulator_ = 0, droppedTime_ = 0, restDensity_ = 1;
    uint32_t checks_ = 0, steps_ = 0;
    int cellOf(const Particle& p) const;
    void grid();
    void step(float gx, float gy, float gz);
    void confine(int index);
    template<class F> void pairs(F callback);
};
