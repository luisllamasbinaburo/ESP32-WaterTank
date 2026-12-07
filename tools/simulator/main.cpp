// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
// PC simulator: runs the real sketch against a fake M5Unified, then records the
// README images or opens an interactive window (Windows).
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "Arduino.h"
#include "M5Unified.h"
#include "../../WaterTank/WaterTank.ino"
#include "GifWriter.h"
#include "PngWriter.h"
#include "Palette.h"
#include <chrono>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace {
// ---------------------------------------------------------------- device frame
constexpr int ScreenW = SimDisplay::PANEL_W, ScreenH = SimDisplay::PANEL_H;
constexpr int Nub = 3;                                  // side buttons stick out
constexpr int BodyX = Nub, BodyW = ScreenW + 28, BodyH = ScreenH + 70;
constexpr int ImageW = BodyW + 2 * Nub, ImageH = BodyH;
constexpr int ScreenX = BodyX + 14, ScreenY = 19;
constexpr uint32_t BodyColor = 0xFF6A13, BodyEdge = 0xB94409, BodyLight = 0xFF8A3D;
constexpr uint32_t BezelColor = 0x080C12, ButtonColor = 0x252A30, ButtonLit = 0x5A6470;

uint32_t rgb(uint16_t c) {
    return ((c >> 11) * 255 / 31 << 16) | (((c >> 5) & 63) * 255 / 63 << 8) | ((c & 31) * 255 / 31);
}
bool rounded(int x, int y, int left, int top, int w, int h, int r) {
    if (x < left || y < top || x >= left + w || y >= top + h) return false;
    const int dx = x - std::max(left + r, std::min(left + w - r - 1, x));
    const int dy = y - std::max(top + r, std::min(top + h - r - 1, y));
    return dx * dx + dy * dy <= r * r;
}

// The screen inside a StickC Plus shaped body (no logos): front button A under
// the screen, button B on the right side, power on the left. Pressed buttons
// light up so the GIF shows what changed the palette.
std::vector<uint32_t> compose(bool pressedA = false, bool pressedB = false) {
    std::vector<uint32_t> image(ImageW * ImageH, TRANSPARENT_KEY);
    for (int y = 0; y < ImageH; ++y) for (int x = 0; x < ImageW; ++x) {
        uint32_t c = TRANSPARENT_KEY;
        if (rounded(x, y, 0, 52, Nub + 2, 34, 1)) c = BodyEdge;                                   // power
        if (rounded(x, y, ImageW - Nub - 2, 60, Nub + 2, 40, 1)) c = pressedB ? ButtonLit : BodyEdge;  // B
        if (rounded(x, y, BodyX, 0, BodyW, BodyH, 18)) c = BodyEdge;
        if (rounded(x, y, BodyX + 2, 2, BodyW - 4, BodyH - 4, 16)) c = BodyColor;
        if (rounded(x, y, BodyX + 3, 3, 4, BodyH - 40, 2)) c = BodyLight;                        // left sheen
        if (rounded(x, y, BodyX + 9, 14, ScreenW + 10, ScreenH + 10, 6)) c = BezelColor;
        if (rounded(x, y, BodyX + (BodyW - 49) / 2, ScreenY + ScreenH + 21, 49, 16, 5))
            c = pressedA ? ButtonLit : ButtonColor;
        image[y * ImageW + x] = c;
    }
    for (int y = 0; y < ScreenH; ++y) for (int x = 0; x < ScreenW; ++x)
        image[(y + ScreenY) * ImageW + x + ScreenX] = rgb(M5.Display.readPixel(x, y));
    return image;
}
// The bare screen, for the render-layer breakdown.
std::vector<uint32_t> screen() {
    std::vector<uint32_t> image(ScreenW * ScreenH);
    for (int y = 0; y < ScreenH; ++y) for (int x = 0; x < ScreenW; ++x)
        image[y * ScreenW + x] = rgb(M5.Display.readPixel(x, y));
    return image;
}
std::vector<uint32_t> sideBySide(const std::vector<std::vector<uint32_t>>& images, int w, int h, int gap, int& outW) {
    const int n = int(images.size());
    outW = n * w + (n - 1) * gap;
    std::vector<uint32_t> out(size_t(outW) * h, TRANSPARENT_KEY);
    for (int i = 0; i < n; ++i)
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            out[size_t(y) * outW + i * (w + gap) + x] = images[i][size_t(y) * w + x];
    return out;
}

// ---------------------------------------------------------------- recording
// Sets the accelerometer for a device rolled by `angle` (0 = upright,
// positive = clockwise) and tipped back by `tilt` (0 = upright, pi/2 = lying
// face up).
void setGravity(float angle, float tilt = 0) {
    const float upright = std::cos(tilt);
    M5.Imu.ax = -std::sin(angle) * upright;
    M5.Imu.ay = std::cos(angle) * upright;
    M5.Imu.az = std::sin(tilt);
}
float smooth(float t) { t = std::min(1.0f, std::max(0.0f, t)); return t * t * (3 - 2 * t); }
// Gravity script for the demo, in seconds. All motion comes from the real
// firmware loop; nothing is keyframed on the particles.
void scriptedGravity(float t) {
    if (t < 1.8f) return setGravity(0);                                       // drop and title
    if (t < 3.4f) return setGravity(0.95f * std::sin((t - 1.8f) * 3.9f));    // slosh
    if (t < 5.4f) {                                                           // turn over and back
        const float turn = smooth((t - 3.4f) / 0.8f) - smooth((t - 4.5f) / 0.8f);
        return setGravity(2.9f * turn);
    }
    if (t < 7.4f) {                                                           // lay it flat, swirl
        const float lay = smooth((t - 5.4f) / 0.7f) - smooth((t - 6.8f) / 0.6f);
        const float swirl = (t - 5.4f) * 4.5f;
        const float wobble = 0.5f * smooth((t - 5.9f) / 0.4f);
        M5.Imu.ax = -std::sin(swirl) * wobble * lay;
        M5.Imu.ay = std::cos(swirl) * wobble * lay + (1 - lay);
        M5.Imu.az = lay;
        return;
    }
    setGravity(0.7f * std::sin((t - 7.4f) * 6.0f) * std::max(0.2f, 1 - (t - 7.4f) / 1.6f));   // shake
}
// One firmware frame of `ms` milliseconds with optional button presses.
void tick(uint32_t ms, bool pressA = false, bool pressB = false) {
    M5.BtnA.pending = pressA; M5.BtnB.pending = pressB;
    SimAdvance(ms);
    loop();
}
void settle(int frames) { for (int i = 0; i < frames; ++i) tick(17); }

int record(const std::string& output) {
    std::filesystem::create_directories(output);
    setup();

    // --- demo.gif: title and drop, slosh, turn over, palette changes, shake.
    constexpr float PressTimes[] = {3.4f, 5.4f, 7.4f};
    constexpr int TickMs = 17, Stride = 3, Ticks = 520;
    std::vector<std::vector<uint32_t>> frames;
    double loopMs = 0, maxMs = 0;
    uint64_t checks = 0;
    int litA = 0;
    for (int i = 0; i < Ticks; ++i) {
        const float t = i * TickMs / 1000.0f;
        bool press = false;
        for (float when : PressTimes) press |= t <= when && when < t + TickMs / 1000.0f;
        if (press) litA = 12;
        scriptedGravity(t);
        const auto before = std::chrono::steady_clock::now();
        tick(TickMs, press);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
        loopMs += ms; maxMs = std::max(maxMs, ms); checks += liquid.candidateChecks();
        if (i % Stride == 0) frames.push_back(compose(litA > 0));
        if (litA > 0) --litA;
    }
    std::vector<uint32_t> colors;
    const auto indices = MakePalette(frames, colors);
    GifWriter gif;
    if (!gif.Open((output + "/demo.gif").c_str(), ImageW, ImageH, 1, colors)) return 1;
    gif.SetTransparent(indices.at(TRANSPARENT_KEY));
    std::vector<uint8_t> pixels(ImageW * ImageH);
    for (const auto& frame : frames) {
        for (size_t p = 0; p < pixels.size(); ++p) pixels[p] = indices.at(frame[p]);
        gif.AddFrame(pixels, (TickMs * Stride + 5) / 10);
    }
    gif.Close();
    std::printf("Recorded %zu frames, %zu colors, %d particles.\n", frames.size(), colors.size(), liquid.count());
    std::printf("PC sketch loop: mean %.3f ms, max %.3f ms; %.0f candidate checks/frame (not ESP32 timings).\n",
                loopMs / Ticks, maxMs, double(checks) / Ticks);

    // --- palettes.png: one liquid state in all four palettes.
    while (view.palette() != 0) view.nextPalette();
    liquid.reset();
    setGravity(0); settle(150);
    setGravity(1.1f); settle(16);
    std::vector<std::vector<uint32_t>> shots;
    for (int p = 0; p < WaterView::Palettes; ++p) {
        view.draw(canvas, drops, liquid.snapshot(drops), 5.0f);   // long step: finish sweep, hide label
        canvas.pushSprite(0, 0);
        shots.push_back(compose());
        view.nextPalette();
    }
    int w = 0;
    auto strip = sideBySide(shots, ImageW, ImageH, 10, w);
    WritePng(output + "/palettes.png", strip, w, ImageH);

    // --- stages.png: the rendering stages switched on one at a time.
    while (view.palette() != 0) view.nextPalette();
    liquid.reset();
    setGravity(0); settle(150);
    setGravity(-1.0f, 0.4f); settle(20);
    const uint8_t steps[] = {
        0,
        WaterView::Smoothing,
        WaterView::Smoothing | WaterView::Absorption,
        WaterView::Smoothing | WaterView::Absorption | WaterView::Refraction,
        WaterView::Smoothing | WaterView::Absorption | WaterView::Refraction | WaterView::Reflection,
    };
    shots.clear();
    for (uint8_t effects : steps) {
        view.effects = effects;
        view.draw(canvas, drops, liquid.snapshot(drops), 0.0f);
        canvas.pushSprite(0, 0);
        shots.push_back(screen());
    }
    view.effects = WaterView::AllEffects;
    strip = sideBySide(shots, ScreenW, ScreenH, 8, w);
    WritePng(output + "/stages.png", strip, w, ScreenH);
    return 0;
}

#ifdef _WIN32
// ---------------------------------------------------------------- interactive
bool running = true, dragging = false, keyA = false, keyB = false;
int mouseX = 0, mouseY = 0;
LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CLOSE: DestroyWindow(window); return 0;
    case WM_DESTROY: running = false; PostQuitMessage(0); return 0;
    case WM_LBUTTONDOWN: dragging = true; SetCapture(window); return 0;
    case WM_LBUTTONUP: dragging = false; ReleaseCapture(); return 0;
    case WM_MOUSEMOVE:
        mouseX = int(short(LOWORD(lParam))); mouseY = int(short(HIWORD(lParam))); return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) DestroyWindow(window);
        if (wParam == 'A' || wParam == VK_SPACE) keyA = true;
        if (wParam == 'R' || wParam == 'B') keyB = true;
        return 0;
    }
    return DefWindowProc(window, message, wParam, lParam);
}
int interactive(bool smokeTest = false) {
    HINSTANCE instance = GetModuleHandle(nullptr);
    WNDCLASSW cls{};
    cls.lpfnWndProc = windowProc; cls.hInstance = instance;
    cls.lpszClassName = L"WaterTankSimulator"; cls.hCursor = LoadCursor(nullptr, IDC_ARROW);
    if (!RegisterClassW(&cls)) return 1;
    RECT rect{0, 0, ImageW * 3, ImageH * 3};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND window = CreateWindowW(cls.lpszClassName, L"Liquid Balls | drag / arrows: tilt | F: lay flat | Space: color | R: reset",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    ShowWindow(window, smokeTest ? SW_HIDE : SW_SHOW);
    setup();
    auto last = std::chrono::steady_clock::now();
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = ImageW; bmi.bmiHeader.biHeight = -ImageH;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    int rendered = 0, litA = 0, litB = 0;
    while (running) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessage(&msg); }
        if (!running) break;
        auto now = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();
        if (ms < 17) { Sleep(1); continue; }
        last = now;
        RECT client; GetClientRect(window, &client);
        float gx = 0, gy = 0.9f;
        if (dragging) {
            gx = std::max(-1.5f, std::min(1.5f, (mouseX - client.right * 0.5f) / (client.right * 0.35f)));
            gy = std::max(-1.5f, std::min(1.5f, (mouseY - client.bottom * 0.5f) / (client.bottom * 0.35f)));
        }
        if (GetAsyncKeyState(VK_LEFT) & 0x8000) gx -= 1.2f;
        if (GetAsyncKeyState(VK_RIGHT) & 0x8000) gx += 1.2f;
        if (GetAsyncKeyState(VK_UP) & 0x8000) gy = -1.2f;
        if (GetAsyncKeyState(VK_DOWN) & 0x8000) gy = 1.2f;
        M5.Imu.ax = -gx; M5.Imu.ay = gy;
        // Hold F to lay the device flat: gravity points into the screen.
        M5.Imu.az = (GetAsyncKeyState('F') & 0x8000) ? 0.95f : 0.0f;
        if (keyA) litA = 12;
        if (keyB) litB = 12;
        tick(uint32_t(ms), keyA, keyB);
        keyA = keyB = false;
        // Black behind the transparent corners.
        auto image = compose(litA > 0, litB > 0);
        for (auto& c : image) if (c == TRANSPARENT_KEY) c = 0x0d1117;
        if (litA > 0) --litA;
        if (litB > 0) --litB;
        HDC dc = GetDC(window);
        StretchDIBits(dc, 0, 0, client.right, client.bottom, 0, 0, ImageW, ImageH,
                     image.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
        ReleaseDC(window, dc);
        if (smokeTest && ++rendered == 8) DestroyWindow(window);
    }
    if (smokeTest) std::puts("PASS: native window created, rendered eight frames and closed.");
    return 0;
}
#endif
}

int main(int argc, char** argv) {
    if (argc > 1 && (std::string(argv[1]) == "--interactive" || std::string(argv[1]) == "--check-window")) {
#ifdef _WIN32
        return interactive(std::string(argv[1]) == "--check-window");
#else
        std::fprintf(stderr, "Interactive mode requires Windows. Recording works on all platforms.\n"); return 1;
#endif
    }
    return record(argc > 1 ? argv[1] : "docs/images");
}
