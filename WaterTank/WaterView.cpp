// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
#include "WaterView.h"
#include <algorithm>
#include <cmath>
#include <new>

namespace {
struct Rgb { float r, g, b; };
// Water color comes from physics, not from paint: each channel is absorbed
// along the path through the water (Beer-Lambert), and light scattered inside
// the water tints the deep parts.
struct Liquid3 { const char* name; Rgb absorb; Rgb scatter; };
constexpr Liquid3 Liquids[WaterView::Palettes] = {
    {"WATER",  {0.042f, 0.014f, 0.008f}, {16, 96, 150}},
    {"LAGOON", {0.040f, 0.006f, 0.014f}, {12, 150, 132}},
    {"SEA",    {0.060f, 0.020f, 0.022f}, {6, 66, 82}},
    {"CHERRY", {0.006f, 0.070f, 0.058f}, {150, 14, 36}},
};
constexpr float DepthScale = 512;       // depth buffer units per pixel
constexpr float DepthOffset = 16;       // depth stored as (z + offset) * scale
constexpr float ThicknessScale = 16;    // thickness buffer units per pixel
constexpr float SplatRadius = 5.6f;     // sphere radius of one particle, pixels
constexpr float EdgeBend = 3.0f;        // pixels a missing neighbor counts as farther away
constexpr float Refract = 0.30f;        // tank offset, half pixels per normal unit per pixel of water

inline uint16_t rgb565(int r, int g, int b) {
    r = std::min(255, std::max(0, r)); g = std::min(255, std::max(0, g)); b = std::min(255, std::max(0, b));
    return uint16_t(((r & 248) << 8) | ((g & 252) << 3) | (b >> 3));
}
inline void unpack(uint16_t c, int& r, int& g, int& b) {
    r = (c >> 11) << 3; g = ((c >> 5) & 63) << 2; b = (c & 31) << 3;
    r |= r >> 5; g |= g >> 6; b |= b >> 5;
}
inline uint16_t swap(uint16_t c) { return uint16_t((c >> 8) | (c << 8)); }
inline uint16_t average(uint16_t a, uint16_t b) { return uint16_t(((a & 0xF7DE) + (b & 0xF7DE)) >> 1); }
inline unsigned hash(unsigned x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; return x; }
inline float scaleAt(float z) { return Settings::Focal / (Settings::Focal + z); }
}

const char* WaterView::paletteName(int palette) {
    return Liquids[((palette % Palettes) + Palettes) % Palettes].name;
}

void WaterView::nextPalette() {
    previous_ = palette_;
    palette_ = (palette_ + 1) % Palettes;
    sweep_ = 0;
    showLabel(Liquids[palette_].name);
}

void WaterView::showLabel(const char* text, float seconds) {
    label_ = text; labelTime_ = 0; labelLength_ = std::max(0.3f, seconds);
}

bool WaterView::begin(int width, int height) {
    width_ = width; height_ = height;
    halfW_ = (width + 1) / 2; halfH_ = (height + 1) / 2;
    const size_t n = size_t(halfW_) * halfH_;
    depth_ = new (std::nothrow) uint16_t[n];
    scratch_ = new (std::nothrow) uint16_t[n];
    thickness_ = new (std::nothrow) uint16_t[n];
    tank_ = new (std::nothrow) uint16_t[n];
    if (!depth_ || !scratch_ || !thickness_ || !tank_) return false;
    std::fill(depth_, depth_ + n, NoDepth);
    std::fill(thickness_, thickness_ + n, uint16_t(0));
    buildTables();
    buildTank();
    return true;
}

void WaterView::buildTables() {
    for (int p = 0; p < Palettes; ++p)
        for (int t = 0; t < ThicknessLevels; ++t) {
            const float d = float(t);
            transmit_[p][t][0] = uint8_t(255 * std::exp(-Liquids[p].absorb.r * d));
            transmit_[p][t][1] = uint8_t(255 * std::exp(-Liquids[p].absorb.g * d));
            transmit_[p][t][2] = uint8_t(255 * std::exp(-Liquids[p].absorb.b * d));
        }
    for (int i = 0; i < 256; ++i) specular_[i] = uint8_t(255 * std::pow(i / 255.0f, 70.0f));
}

// The empty tank seen through the front glass: a tiled back wall and four
// side walls receding to it in perspective, lit from above. Built once, with
// 4x4 supersampling so the grout lines stay smooth.
void WaterView::buildTank() {
    const float depth = Settings::BoxDepth;
    const float cx = width_ * 0.5f, cy = height_ * 0.5f;
    const float back = scaleAt(depth);
    constexpr float Tile = 14, Grout = 1.0f;
    auto sample = [&](float X, float Y) -> Rgb {
        // Which surface does this point see? Try the back wall, then the side
        // walls, keeping the nearest hit.
        float bestZ = 1e9f, u = 0, v = 0, light = 0;
        {
            const float x = cx + (X - cx) / back, y = cy + (Y - cy) / back;
            if (x >= 0 && x <= width_ && y >= 0 && y <= height_) { bestZ = depth; u = x; v = y; light = 0.80f; }
        }
        auto side = [&](float s, bool vertical, float lightOfWall) {
            if (s < back || s > 1) return;
            const float z = Settings::Focal / s - Settings::Focal;
            if (z >= bestZ) return;
            const float a = vertical ? cy + (Y - cy) / s : cx + (X - cx) / s;
            if (a < 0 || a > (vertical ? height_ : width_)) return;
            bestZ = z; u = z; v = a; light = lightOfWall;
        };
        if (X < cx) side((cx - X) / cx, true, 0.92f);                       // left, facing the light
        if (X > cx) side((X - cx) / (width_ - cx), true, 0.74f);            // right
        if (Y < cy) side((cy - Y) / cy, false, 0.58f);                      // ceiling
        if (Y > cy) side((Y - cy) / (height_ - cy), false, 1.0f);           // floor
        // Darker further in, as light from above fades into the tank.
        light *= 1 - 0.25f * std::min(1.0f, bestZ / depth);
        const float gu = std::fmod(u + 1000 * Tile, Tile), gv = std::fmod(v + 1000 * Tile, Tile);
        const bool grout = gu < Grout || gv < Grout;
        const unsigned tile = hash(unsigned(int((u + 1000 * Tile) / Tile) * 73 + int((v + 1000 * Tile) / Tile) * 9277));
        const float vary = 0.96f + (tile & 7) * 0.01f;
        const Rgb c = grout ? Rgb{150, 176, 188} : Rgb{206 * vary, 230 * vary, 238 * vary};
        return {c.r * light, c.g * light, c.b * light};
    };
    for (int j = 0; j < halfH_; ++j) for (int i = 0; i < halfW_; ++i) {
        Rgb sum{0, 0, 0};
        for (int sy = 0; sy < 4; ++sy) for (int sx = 0; sx < 4; ++sx) {
            const Rgb c = sample(2 * i + (sx + 0.5f) * 0.5f, 2 * j + (sy + 0.5f) * 0.5f);
            sum.r += c.r; sum.g += c.g; sum.b += c.b;
        }
        tank_[j * halfW_ + i] = rgb565(int(sum.r / 16), int(sum.g / 16), int(sum.b / 16));
    }
}

// Every particle is a small sphere. Keep the nearest surface per pixel and add
// up the water each view ray crosses. Only the area that held water last frame
// needs clearing; the rest of the buffers is already empty.
void WaterView::splat(const Point3* points, int count) {
    for (int y = dirty_.y0; y < dirty_.y1; ++y) {
        std::fill(depth_ + y * halfW_ + dirty_.x0, depth_ + y * halfW_ + dirty_.x1, NoDepth);
        std::fill(thickness_ + y * halfW_ + dirty_.x0, thickness_ + y * halfW_ + dirty_.x1, uint16_t(0));
    }
    const float cx = width_ * 0.5f, cy = height_ * 0.5f;
    int bx0 = halfW_, by0 = halfH_, bx1 = 0, by1 = 0;
    for (int k = 0; k < count; ++k) {
        const Point3& p = points[k];
        const float s = scaleAt(p.z);
        const float hx = (cx + (p.x - cx) * s) * 0.5f, hy = (cy + (p.y - cy) * s) * 0.5f;
        const float r = SplatRadius * s * 0.5f, r2 = r * r;
        const float toWorld = 2 / s;
        const int x0 = std::max(0, int(hx - r)), x1 = std::min(halfW_ - 1, int(hx + r));
        const int y0 = std::max(0, int(hy - r)), y1 = std::min(halfH_ - 1, int(hy + r));
        if (x0 > x1 || y0 > y1) continue;
        bx0 = std::min(bx0, x0); by0 = std::min(by0, y0);
        bx1 = std::max(bx1, x1 + 1); by1 = std::max(by1, y1 + 1);
        for (int y = y0; y <= y1; ++y) {
            const float dy = y + 0.5f - hy;
            for (int x = x0; x <= x1; ++x) {
                const float dx = x + 0.5f - hx, d2 = dx * dx + dy * dy;
                if (d2 >= r2) continue;
                const float half = std::sqrt(r2 - d2) * toWorld;   // half chord, pixels
                const int i = y * halfW_ + x;
                const uint16_t z = uint16_t(std::max(0.0f, (p.z - half + DepthOffset) * DepthScale));
                if (z < depth_[i]) depth_[i] = z;
                thickness_[i] = uint16_t(std::min(65535.0f, thickness_[i] + 2 * half * ThicknessScale));
            }
        }
    }
    if (bx0 >= bx1) { box_ = dirty_ = {0, 0, 0, 0}; return; }
    // Grow by the blur reach, which spreads the thickness two pixels further.
    box_ = {std::max(0, bx0 - 2), std::max(0, by0 - 2), std::min(halfW_, bx1 + 2), std::min(halfH_, by1 + 2)};
    dirty_ = box_;
}

// Separable blurs. Depth only mixes with similar depths (a bilateral filter),
// so the surface turns smooth but a drop in front of the pool stays apart.
void WaterView::smooth() {
    static constexpr int Weights[5] = {1, 4, 6, 4, 1};
    const int threshold = int(3 * DepthScale);
    // A pass runs along `along` (from a0 to a1) on every line from l0 to l1.
    auto depthPass = [&](const uint16_t* in, uint16_t* out, int step, int a0, int a1, int l0, int l1, int lineStep) {
        for (int l = l0; l < l1; ++l) for (int a = a0; a < a1; ++a) {
            const int i = l * lineStep + a * step;
            const int c = in[i];
            if (c == NoDepth) { out[i] = NoDepth; continue; }
            int sum = 0, weight = 0;
            for (int t = -2; t <= 2; ++t) {
                const int b = a + t;
                if (b < a0 || b >= a1) continue;
                const int d = in[l * lineStep + b * step];
                if (d == NoDepth || std::abs(d - c) > threshold) continue;
                sum += d * Weights[t + 2]; weight += Weights[t + 2];
            }
            out[i] = uint16_t(sum / weight);
        }
    };
    auto plainPass = [&](const uint16_t* in, uint16_t* out, int step, int a0, int a1, int l0, int l1, int lineStep) {
        for (int l = l0; l < l1; ++l) for (int a = a0; a < a1; ++a) {
            int sum = 0, weight = 0;
            for (int t = -2; t <= 2; ++t) {
                const int b = a + t;
                if (b < a0 || b >= a1) continue;
                sum += in[l * lineStep + b * step] * Weights[t + 2]; weight += Weights[t + 2];
            }
            out[l * lineStep + a * step] = uint16_t(sum / weight);
        }
    };
    const Box& b = box_;
    for (int round = 0; round < 2; ++round) {
        depthPass(depth_, scratch_, 1, b.x0, b.x1, b.y0, b.y1, halfW_);         // rows
        depthPass(scratch_, depth_, halfW_, b.y0, b.y1, b.x0, b.x1, 1);         // columns
    }
    plainPass(thickness_, scratch_, 1, b.x0, b.x1, b.y0, b.y1, halfW_);
    plainPass(scratch_, thickness_, halfW_, b.y0, b.y1, b.x0, b.x1, 1);
}

void WaterView::shade(int palette, int rowFrom, int rowTo) {
    const Liquid3& liquid = Liquids[palette];
    // Light from the top left, slightly in front of the glass.
    const float lx = -0.40f, ly = -0.80f, lz = -0.45f;
    float hx = lx, hy = ly, hz = lz - 1;
    const float hl = 1 / std::sqrt(hx * hx + hy * hy + hz * hz);
    hx *= hl; hy *= hl; hz *= hl;
    const float bend = EdgeBend * DepthScale;
    const bool reflect = effects & Reflection;
    for (int y = rowFrom; y < rowTo; ++y) for (int x = box_.x0; x < box_.x1; ++x) {
        const int i = y * halfW_ + x;
        const float thick = thickness_[i] / ThicknessScale;
        const uint16_t tank = tank_[i];
        // Coverage: full once the ray crosses a couple of pixels of water.
        const float alpha = std::min(1.0f, thick * 0.45f);
        const int c = depth_[i];
        if (alpha <= 0.02f || c == NoDepth) { scratch_[i] = tank; continue; }

        // Surface normal from the depth slope. A missing neighbor counts as
        // farther away, which rounds the edges of the water.
        auto at = [&](int xx, int yy) {
            if (xx < 0 || yy < 0 || xx >= halfW_ || yy >= halfH_) return float(c) + bend;
            const int d = depth_[yy * halfW_ + xx];
            return d == NoDepth ? float(c) + bend : float(d);
        };
        // Neighbors are two half pixels apart: 4 screen pixels.
        float nx = (at(x + 1, y) - at(x - 1, y)) / (4 * DepthScale);
        float ny = (at(x, y + 1) - at(x, y - 1)) / (4 * DepthScale);
        float nz = -1;
        const float len = 1 / std::sqrt(nx * nx + ny * ny + 1);
        nx *= len; ny *= len; nz *= len;

        // Refraction: the tank wall seen through the water shifts with the
        // slope of the surface and with how much water is in the way.
        int tx = x, ty = y;
        if (effects & Refraction) {
            const float k = Refract * std::min(thick, 30.0f);
            tx = std::max(0, std::min(halfW_ - 1, int(x + nx * k + 0.5f)));
            ty = std::max(0, std::min(halfH_ - 1, int(y + ny * k + 0.5f)));
        }
        int br, bg, bb;
        unpack(tank_[ty * halfW_ + tx], br, bg, bb);

        // Absorption along the path, plus light scattered back by the water.
        float r, g, b;
        if (effects & Absorption) {
            const int level = std::min(ThicknessLevels - 1, int(thick));
            const uint8_t* t = transmit_[palette][level];
            r = (br * t[0] + liquid.scatter.r * (255 - t[0])) / 255.0f;
            g = (bg * t[1] + liquid.scatter.g * (255 - t[1])) / 255.0f;
            b = (bb * t[2] + liquid.scatter.b * (255 - t[2])) / 255.0f;
        } else {
            r = br * 0.55f + liquid.scatter.r * 0.45f;
            g = bg * 0.55f + liquid.scatter.g * 0.45f;
            b = bb * 0.55f + liquid.scatter.b * 0.45f;
        }

        if (reflect) {
            // Fresnel: water reflects little face on and a lot at grazing
            // angles, so the rounded edges catch the light of the room.
            const float facing = -nz, edge = 1 - facing;
            const float fresnel = 0.03f + 0.97f * edge * edge * edge * edge * edge;
            // The reflected ray looks up (bright window) or down (dark room).
            const float up = std::min(1.0f, std::max(0.0f, 0.45f - 2 * facing * ny * 0.9f));
            const float er = 30 + 215 * up, eg = 42 + 210 * up, eb = 58 + 200 * up;
            const float f = std::min(1.0f, fresnel * 1.6f);
            r += (er - r) * f; g += (eg - g) * f; b += (eb - b) * f;
            const float ndoth = std::max(0.0f, nx * hx + ny * hy + nz * hz);
            const float spec = specular_[int(ndoth * 255)];
            r += spec; g += spec; b += spec;
        }
        int tr, tg, tb;
        unpack(tank, tr, tg, tb);
        r = tr + (r - tr) * alpha; g = tg + (g - tg) * alpha; b = tb + (b - tb) * alpha;
        scratch_[i] = rgb565(int(r), int(g), int(b));
    }
}

// 2x upscale with linear interpolation, into the sprite in display byte order.
void WaterView::upscale(uint16_t* pixels) {
    for (int y = 0; y < height_; ++y) {
        const int j0 = std::min(halfH_ - 1, y >> 1), j1 = std::min(halfH_ - 1, j0 + (y & 1));
        const uint16_t* a = scratch_ + j0 * halfW_;
        const uint16_t* b = scratch_ + j1 * halfW_;
        uint16_t* out = pixels + y * width_;
        for (int x = 0; x < width_; ++x) {
            const int i0 = std::min(halfW_ - 1, x >> 1), i1 = std::min(halfW_ - 1, i0 + (x & 1));
            const uint16_t top = (x & 1) ? average(a[i0], a[i1]) : a[i0];
            const uint16_t bottom = (x & 1) ? average(b[i0], b[i1]) : b[i0];
            out[x] = swap((y & 1) ? average(top, bottom) : top);
        }
    }
}

void WaterView::draw(M5Canvas& canvas, const Point3* points, int count, float elapsed) {
    auto* pixels = static_cast<uint16_t*>(canvas.getBuffer());
    if (!pixels || !depth_ || canvas.width() != width_ || canvas.height() != height_) return;
    if (!std::isfinite(elapsed) || elapsed < 0) elapsed = 0;
    sweep_ = std::min(1.0f, sweep_ + elapsed / 0.7f);
    labelTime_ += elapsed;

    splat(points, count);
    if (effects & Smoothing) smooth();
    // Outside the water there is only the tank.
    for (int y = 0; y < halfH_; ++y) {
        uint16_t* row = scratch_ + y * halfW_;
        const uint16_t* tank = tank_ + y * halfW_;
        if (y < box_.y0 || y >= box_.y1) { std::copy(tank, tank + halfW_, row); continue; }
        std::copy(tank, tank + box_.x0, row);
        std::copy(tank + box_.x1, tank + halfW_, row + box_.x1);
    }
    // The new liquid washes down the screen from the top.
    const int front = sweep_ >= 1 ? halfH_ : std::max(0, std::min(halfH_, int(sweep_ * halfH_)));
    const int split = std::max(box_.y0, std::min(box_.y1, front));
    shade(palette_, box_.y0, split);
    shade(previous_, split, box_.y1);
    upscale(pixels);
    if (effects & Labels) drawLabel(canvas);
}

void WaterView::drawLabel(M5Canvas& canvas) {
    if (!label_ || labelTime_ >= labelLength_) return;
    const float fade = std::min({1.0f, labelTime_ * 6, (labelLength_ - labelTime_) * 3});
    const int x = canvas.width() / 2, y = 14;
    const int level = int(fade * 255);
    canvas.setTextSize(1);
    canvas.setTextDatum(textdatum_t::middle_center);
    canvas.setTextColor(rgb565(level / 4, level / 4, level / 4));
    canvas.drawString(label_, x + 1, y + 1);
    canvas.setTextColor(rgb565(level, level, level));
    canvas.drawString(label_, x, y);
}
