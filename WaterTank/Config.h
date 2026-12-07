// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace Settings {
// --- Liquid ---------------------------------------------------------------
constexpr int ParticleCount = 640;
constexpr int MaxParticles = 900;
// The screen is the front glass of a box this many pixels deep.
constexpr float BoxDepth = 26.0f;
// Particle spacing at rest, and interaction radius (about 1.65x spacing, so
// every particle sees roughly 18 neighbors).
constexpr float Spacing = 7.0f;
constexpr float SmoothingRadius = 11.5f;
// Double-density relaxation stiffness, in px/s^2 per unit of density error.
constexpr float Pressure = 9000.0f;
constexpr float NearPressure = 18000.0f;
// Clavet viscosity: share of the closing speed between two touching
// neighbors removed per step (linear), plus a term that grows with speed.
constexpr float ViscosityLinear = 0.05f;
constexpr float ViscosityQuadratic = 0.00008f;   // per px/s
constexpr float Gravity = 900.0f;          // px/s^2 per g
constexpr float Restitution = 0.3f;        // speed kept when bouncing off a wall
constexpr float WallFriction = 0.04f;      // tangential speed lost per step on a wall
constexpr float MaxSpeed = 600.0f;
constexpr float Step = 1.0f / 90.0f;
constexpr int MaxStepsPerFrame = 3;
// --- Rendering ------------------------------------------------------------
constexpr float Focal = 80.0f;             // perspective: smaller = stronger
// --- Device ---------------------------------------------------------------
constexpr unsigned FrameMicros = 16667;
constexpr int Rotation = 0;
// Accelerometer to screen axes (x right, y down, z into the screen).
// Flip a sign if the liquid moves the wrong way on your device.
constexpr float ImuXSign = -1.0f;
constexpr float ImuYSign = 1.0f;
constexpr float ImuZSign = 1.0f;
constexpr bool ShowStats = false;
static_assert(ParticleCount > 0 && ParticleCount <= MaxParticles, "Invalid particle count");
}
