# Water Tank PC simulator

Runs the actual `WaterTank.ino`, `Liquid.cpp` and `WaterView.cpp`. A small fake Arduino/M5Unified layer provides the framebuffer (with the same big-endian RGB565 byte order as an M5GFX sprite), accelerometer, buttons and deterministic time. No ESP32 or display is needed.

## Interactive mode (Windows)

From the repository root, with CMake and Visual Studio 2022 C++ tools installed:

```powershell
.\Simulate.ps1
```

Drag the mouse while holding the left button to point gravity toward the cursor. Arrow keys also tilt the screen, and holding F lays the device flat (gravity into the screen). Space or A changes the liquid; R or B drops the water again; Escape closes the window. Resizing the window scales the view; physics stays at 135 × 240.

## Build and record

```powershell
cmake -S tools/simulator -B tools/simulator/build
cmake --build tools/simulator/build --config Release
ctest --test-dir tools/simulator/build -C Release --output-on-failure
.\tools\simulator\build\Release\water_sim.exe docs/images
```

The recording mode also builds on Linux/macOS with a C++17 compiler. Run `tools/simulator/build/water_sim docs/images` there. Interactive mode uses Win32.

`Simulate.ps1 -Render` or `bash tools/simulator/make_images.sh` builds and records, then compresses the images if ImageMagick is available.

| File | Content |
| --- | --- |
| `docs/images/demo.gif` | Nine seconds: title and drop, slosh, turning over, lying flat with a swirl, three liquid changes (button A lights up) and a shake |
| `docs/images/palettes.png` | The same water as the four liquids |
| `docs/images/stages.png` | The rendering stages switched on one by one: raw spheres, smoothing, absorption, refraction, reflection |

The recorder advances firmware time by 17 ms per tick and stores one frame in three (about 20 frames/s). Buttons are pressed through the fake M5Unified, exactly as on the device. PNG captures keep the full RGB565 output at 2× scale. The GIF uses a weighted median-cut palette for the water shading and keeps the enclosure colors and a transparent background. The device frame is an illustration, not a photograph.

## Verification

The physics test exercises a minute of shaking, the reset drop, all four boundaries, finite positions and bounded speed, gravity reversal, fixed-step timing, a five-second stall, invalid input, maximum grid size and the local neighbor search. The native window test creates a hidden window, paints eight frames and closes it.

The printed benchmark measures the desktop firmware loop, including drawing. It does not estimate ESP32 frame rate, I2C latency or SPI transfer time.

The fake hardware layer, GIF writer and PNG writer were adapted from Luis Llamas's ESP32-BrickBreaker simulator. The font includes its original Adafruit BSD license notice.
