// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Liquid.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
void valid(const Liquid& fluid) {
    const float r = 2.5f;   // wall margin
    for (int i = 0; i < fluid.count(); ++i) {
        const auto& p = fluid.particle(i);
        require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z), "finite position");
        require(std::isfinite(p.vx) && std::isfinite(p.vy) && std::isfinite(p.vz), "finite velocity");
        require(p.x >= r - 0.001f && p.x <= fluid.width() - r - 0.999f, "horizontal containment");
        require(p.y >= r - 0.001f && p.y <= fluid.height() - r - 0.999f, "vertical containment");
        require(p.z >= r - 0.001f && p.z <= fluid.depth() - r + 0.001f, "depth containment");
        require(std::fabs(p.vx) < 900 && std::fabs(p.vy) < 900 && std::fabs(p.vz) < 900, "bounded energy");
    }
}
int main() {
    Liquid a, b;
    a.begin(135, 240); b.begin(135, 240);
    for (int i = 0; i < 240; ++i) a.update(1.0f / 60, 0.4f, 0.9f);
    for (int i = 0; i < 120; ++i) b.update(1.0f / 30, 0.4f, 0.9f);
    for (int i = 0; i < a.count(); ++i) {
        require(std::fabs(a.particle(i).x - b.particle(i).x) < 0.001f, "frame-rate independent x");
        require(std::fabs(a.particle(i).y - b.particle(i).y) < 0.001f, "frame-rate independent y");
    }
    a.update(5, 1, -1);
    require(a.droppedTime() > 4.9f, "stall time dropped"); valid(a);
    const float saved = a.particle(0).x;
    a.update(std::numeric_limits<float>::quiet_NaN(), 1, 1);
    a.update(0.1f, std::numeric_limits<float>::infinity(), 1);
    require(a.particle(0).x == saved, "invalid inputs ignored");
    for (int i = 0; i < 3600; ++i) {
        const float t = i / 60.0f;
        if (i % 173 == 0) a.impulse(140 * std::sin(t * 5), -190);
        a.update(1.0f / 60, 1.7f * std::sin(t * 3.7f), 1.7f * std::cos(t * 2.3f), std::sin(t * 1.3f));
        valid(a);
    }
    require(a.count() == Settings::ParticleCount, "particle count conserved");
    a.reset();
    for (int i = 0; i < 180; ++i) a.update(1.0f / 60, 0, 1);
    float meanY = 0;
    for (int i = 0; i < a.count(); ++i) meanY += a.particle(i).y / a.count();
    require(meanY > 165, "liquid settles under gravity");
    // Candidate work must be far below three all-pairs passes per substep.
    require(a.candidateChecks() < uint32_t(a.count() * a.count()), "local neighbor search");
    a.update(1.0f / 60, 0, -1);
    for (int i = 0; i < 240; ++i) a.update(1.0f / 60, 0, -1);
    meanY = 0;
    for (int i = 0; i < a.count(); ++i) meanY += a.particle(i).y / a.count();
    require(meanY < 80, "inverted gravity moves liquid to ceiling");
    // Reset drops the block from the side opposite to gravity.
    a.reset(1);
    float startY = 0;
    for (int i = 0; i < a.count(); ++i) startY += a.particle(i).y / a.count();
    require(startY < 60, "reset drops from the top");
    a.reset(-1);
    startY = 0;
    for (int i = 0; i < a.count(); ++i) startY += a.particle(i).y / a.count();
    require(startY > 180, "reset with inverted gravity drops from the bottom");
    a.begin(135, 240, 1);
    a.impulse(-300, -100);
    bool bounced = false;
    for (int i = 0; i < 30; ++i) {
        a.update(Settings::Step, 0, 0);
        if (a.particle(0).vx > 1) bounced = true;
        valid(a);
    }
    require(bounced, "left wall reflects momentum");
    // Gravity into the screen spreads the liquid over the back wall.
    a.begin(135, 240);
    for (int i = 0; i < 240; ++i) a.update(1.0f / 60, 0, 0, 1);
    float meanZ = 0;
    for (int i = 0; i < a.count(); ++i) meanZ += a.particle(i).z / a.count();
    require(meanZ > a.depth() * 0.55f, "liquid lies on the back wall");
    a.begin(320, 240, Settings::MaxParticles);   // M5Stack Core2 sized screen
    for (int i = 0; i < 100; ++i) { a.update(1.0f / 60, 2, -2, 1); valid(a); }
    a.begin(80, 160); valid(a);
    std::puts("PASS: 60-second shake, bounds, energy, gravity reversal, back wall, reset drop, wall bounce, timing, stalls, grid and capacity.");
}
