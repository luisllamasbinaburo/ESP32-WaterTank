// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <M5Unified.h>
#include "Liquid.h"

// Draws the particles as one continuous body of water inside a tiled tank,
// with screen-space fluid rendering at half resolution:
//   1. splat every particle as a sphere into a depth and a thickness buffer,
//   2. smooth the depth (only across similar depths, so edges stay sharp),
//   3. rebuild surface normals from the smoothed depth,
//   4. shade: refracted tank wall, color absorbed through the water's
//      thickness, Fresnel reflection of the room, and a specular highlight,
//   5. scale the result up to the screen.
class WaterView {
public:
    // The simulator switches the stages on one at a time for the README.
    enum Effect : uint8_t {
        Smoothing = 1,     // blend the spheres into one surface
        Refraction = 2,    // bend the tank wall seen through the water
        Absorption = 4,    // thicker water is deeper in color
        Reflection = 8,    // Fresnel reflection and specular highlight
        Labels = 16,
        AllEffects = 31
    };
    static constexpr int Palettes = 4;

    uint8_t effects = AllEffects;

    // Allocates the half-resolution buffers. Returns false if out of memory.
    bool begin(int width, int height);
    void nextPalette();
    void showLabel(const char* text, float seconds = 1.4f);
    int palette() const { return palette_; }
    static const char* paletteName(int palette);

    // Draws the water from the particle positions.
    void draw(M5Canvas& canvas, const Point3* points, int count, float elapsed);

private:
    static constexpr uint16_t NoDepth = 0xFFFF;
    static constexpr int ThicknessLevels = 64;
    int width_ = 0, height_ = 0;       // screen
    int halfW_ = 0, halfH_ = 0;        // working resolution
    uint16_t* depth_ = nullptr;        // nearest water surface, fixed point
    uint16_t* scratch_ = nullptr;      // blur pass; then the shaded image
    uint16_t* thickness_ = nullptr;    // water crossed by the view ray, fixed point
    uint16_t* tank_ = nullptr;         // the empty tank, RGB565
    // Light carried through each thickness of water, per channel, 0..255.
    uint8_t transmit_[Palettes][ThicknessLevels][3]{};
    uint8_t specular_[256]{};
    int palette_ = 0, previous_ = 0;
    float sweep_ = 1;
    const char* label_ = nullptr;
    float labelTime_ = 0, labelLength_ = 1;
    void buildTables();
    void buildTank();
    // Region of the half-resolution buffers that holds water this frame and
    // that held water last frame; everything else is untouched.
    struct Box { int x0, y0, x1, y1; };
    Box box_{0, 0, 0, 0}, dirty_{0, 0, 0, 0};
    void splat(const Point3* points, int count);
    void smooth();
    void shade(int palette, int rowFrom, int rowTo);
    void upscale(uint16_t* pixels);
    void drawLabel(M5Canvas& canvas);
};
