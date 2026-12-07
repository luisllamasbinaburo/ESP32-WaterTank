# ESP32 Water Tank

A small tank of water behind the screen of an M5StickC Plus. Tilt it to pour, turn it over to splash, lay it flat to spread the water over the back wall.

<p align="center">
  <img src="docs/images/demo.gif" width="254" alt="Blue water drops into a tiled tank, sloshes, turns over and spreads, then changes to lagoon, sea and cherry colors inside a simulated StickC Plus">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-ESP32-orange" alt="ESP32">
  <img src="https://img.shields.io/badge/device-M5StickC_Plus-FF6A13" alt="M5StickC Plus">
  <img src="https://img.shields.io/badge/framework-Arduino-00979D" alt="Arduino">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-AGPL--3.0-blue" alt="AGPL-3.0"></a>
</p>

The water is 640 particles moving in a real 3D box, 26 pixels deep, whose front glass is the screen. They are not drawn as particles. The renderer melts them into one smooth surface and shades it like water: the tiled tank shows through it, bent by refraction, the color deepens where the water is thick, and the rounded edges catch the light.

The animation above is generated on a PC from the **actual sketch, solver and renderer**. The orange enclosure is an illustration, not a hardware recording.

## Features

- 3D particle water in a tiled tank seen in perspective.
- Screen-space fluid rendering: one continuous surface, not balls.
- Refraction, Beer–Lambert absorption, Fresnel reflection and a specular highlight.
- Four liquids with different absorption: Water, Lagoon, Sea and Cherry.
- Gravity on all three accelerometer axes: lay the device flat and the water spreads over the back wall.
- Clavet double-density relaxation with viscosity, fixed physics step.
- Physics on one core and rendering on the other, in parallel.
- Work limited to the area that holds water; buffers allocated once at startup.
- Windows interactive simulator, reproducible GIF recorder and physics checks.

<p align="center">
  <img src="docs/images/palettes.png" width="720" alt="The same water as Water, Lagoon, Sea and Cherry">
</p>

## How it works

### The solver

The water is solved with **double-density relaxation** (Clavet, Beaudoin and Poulin, *Particle-based Viscoelastic Fluid Simulation*, 2005). It is position based: velocity is not integrated from forces but measured from how far each particle really moved, so the water stays stable when you shake the device.

Each step, at a fixed 1/90 s:

1. **Predict.** Add accelerometer gravity and move each particle.
2. **Find neighbors.** Sort the particles into a grid of 11.5-pixel cells; neighbors can only be in the 3 × 3 × 3 cells around.
3. **Density and viscosity.** For a neighbor at distance `d`, with `q = 1 - d / h`, density accumulates `q²` and near-density `q³`. Neighbors that approach each other lose part of their closing speed.
4. **Relax.** Pressure pushes crowded particles apart and pulls sparse ones together, which gives the surface its cohesion. Near-pressure stops clumping.
5. **Recover velocity** from the corrected displacement. Particles on a wall bounce and drag a little along it.

Rest density is computed at startup from a perfect lattice at the rest spacing, so spacing and radius can change without retuning.

### The renderer

The surface is built at half resolution (68 × 120) and scaled up, which keeps it cheap and makes it soft, as water is:

<p align="center">
  <img src="docs/images/stages.png" width="700" alt="Five screens: raw spheres; smoothed surface; with absorption; with refraction; with reflection and highlights">
</p>

1. **Splat.** Each particle is a sphere of radius 5.6 px, projected with a pinhole camera. Per pixel, keep the nearest sphere surface (a depth buffer) and add up the length of every sphere the view ray crosses (a thickness buffer).
2. **Smooth.** Blur the depth, but only between pixels at similar depths: the spheres melt into one surface, while a drop in front of the pool stays separate. The thickness is blurred too, which softens the edges.
3. **Normals.** The slope of the smoothed depth gives the surface normal. A missing neighbor counts as farther away, which rounds the edges.
4. **Shade.** The tank wall is looked up behind the water, shifted by the normal and the thickness (refraction). Each color channel is absorbed along the path (`exp(-k·thickness)`, so thick water is deep and thin water clear) and light scattered inside the water tints the deep parts. A Fresnel term adds a reflection of a bright room above, strong only at grazing angles, plus a specular highlight.

The tank itself is rendered once, at startup, with 4 × 4 supersampling: a tiled back wall and four side walls in perspective, lit from above. Each frame only clears, smooths and shades the rectangle that holds water; the rest of the screen is the stored tank.

### Two cores

The ESP32 has two cores, and the sketch uses both. The physics runs in its own FreeRTOS task on core 0, as fast as real time allows; the Arduino loop on core 1 reads the IMU, draws and sends the frame. They meet only to hand over a copy of the particle positions, under a mutex, so neither waits for the other's work. In the PC simulator the same code runs in one thread, so recordings are reproducible.

The idea of a 3D box behind the screen comes from V4C38's [esp32-fluidbox](https://github.com/V4C38/esp32-fluidbox) (MIT). The surface rendering is the screen-space fluid technique used in games, scaled down to an ESP32.

## Hardware

No external components or wiring are required.

| Device | Status |
| --- | --- |
| M5StickC Plus, 135 × 240 | 🟡 Compiles; not tested on hardware |
| PC simulator, 135 × 240 | Verified with MSVC 19.44 / Visual Studio 2022 |

M5Unified handles the screen, buttons and IMU. Other M5Stack devices should work through M5Unified, but they have not been compiled or tested.

## Controls

| Input | Action |
| --- | --- |
| Tilt / turn / shake | Change gravity and move the water |
| Lay it face up | Gravity points into the screen: the water spreads over the back wall |
| Button A (front, M5) | Next liquid: Water → Lagoon → Sea → Cherry |
| Button B (side) | Drop the water again from the top |

## Getting started — Arduino IDE

Verified toolchain: **Arduino-ESP32 4.0.0**, **M5Unified 0.3.1** and **M5GFX 0.3.1**. The StickC Plus build uses 570,243 bytes of flash and 107,580 bytes of static RAM; the framebuffer and the water buffers (about 130 KB) are allocated at startup.

1. Install the Arduino IDE.
2. In **File → Preferences → Additional boards manager URLs**, add:

   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

3. In Boards Manager, install **esp32 by Espressif Systems**, version **4.0.0**.
4. In Library Manager, install **M5Unified 0.3.1** and **M5GFX 0.3.1**. These are the versions used for verification; earlier versions have not been checked.
5. Select **Tools → Board → esp32 → M5StickCPlus**, then select its serial port.
6. Open [`WaterTank/WaterTank.ino`](WaterTank/WaterTank.ino) and upload it.

For Arduino CLI, from the repository root:

```powershell
arduino-cli compile --fqbn esp32:esp32:m5stack_stickc_plus WaterTank
```

## Configuration

Edit [`WaterTank/Config.h`](WaterTank/Config.h).

| Setting | Default | Effect |
| --- | --- | --- |
| `ParticleCount` | 640 | Amount of water, and most of the CPU cost; maximum 900 |
| `BoxDepth` | 26 | Depth of the tank behind the screen, in pixels |
| `Spacing`, `SmoothingRadius` | 7 / 11.5 | Rest distance between particles and interaction radius (keep about 1.65×) |
| `Pressure`, `NearPressure` | 9000 / 18000 | Volume response and resistance to clumping |
| `ViscosityLinear`, `ViscosityQuadratic` | 0.05 / 0.00008 | Higher is thicker, more honey than water |
| `Gravity` | 900 | Acceleration in pixels/s² per g |
| `Restitution`, `WallFriction` | 0.3 / 0.04 | Wall bounce, and tangential drag per step on a wall |
| `Step`, `MaxStepsPerFrame` | 1/90 s / 3 | Physics step, and catch-up limit after a slow frame |
| `Focal` | 80 | Perspective strength: smaller is stronger |
| `FrameMicros` | 16667 | Display pacing target, about 60 frames/s |
| `ImuXSign`, `ImuYSign`, `ImuZSign` | −1 / +1 / +1 | Accelerometer mapping; flip one if the water moves the wrong way |
| `ShowStats` | false | Show frames per second and physics steps per second |

The liquids (absorption per channel and scattered color) and the rendering constants are at the top of [`WaterTank/WaterView.cpp`](WaterTank/WaterView.cpp).

Memory: about 57 KiB for the solver, 21 KiB for the two copies of the positions, 64 KiB for the four half-resolution buffers (allocated at startup) and the 64,800-byte framebuffer. No PSRAM is needed.

The frame pacing is a **target, not a measured ESP32 frame rate**. Enable `ShowStats` to measure frames and physics steps per second on the device. The physics needs 90 steps/s to run in real time; below that the water moves in slow motion rather than becoming unstable. To gain headroom, lower `ParticleCount` first.

## Simulator

On Windows, install CMake and the Visual Studio 2022 C++ tools. From the repository root:

```powershell
powershell -ExecutionPolicy Bypass -File .\Simulate.ps1
```

**Drag** to point gravity toward the cursor, or use the **arrow keys**. Hold **F** to lay the device flat. **Space/A** changes the liquid, **R/B** drops the water again and **Escape** exits. The simulator compiles and runs the same firmware loop as the device.

To regenerate the README images:

```powershell
powershell -ExecutionPolicy Bypass -File .\Simulate.ps1 -Render
```

Run the checks:

```powershell
ctest --test-dir tools/simulator/build -C Release --output-on-failure
```

See [the simulator documentation](tools/simulator/README.md) for details.

## Project structure

```text
WaterTank/            Arduino sketch
  WaterTank.ino       setup/loop: IMU, buttons, frame pacing, physics task
  Config.h            tunable settings
  Liquid.h/.cpp       3D particle solver
  WaterView.h/.cpp    screen-space water renderer and the tank
tools/simulator/      fake hardware, interactive viewer, recorder and checks
docs/images/          generated GIF and PNG images
Simulate.ps1          Windows build, play and record entry point
```

## License

Made by [Luis Llamas](https://www.luisllamas.es).

[AGPL-3.0-or-later](LICENSE). The simulator hardware shim and image writers are adapted from Luis Llamas's ESP32-BrickBreaker project under the same license. The simulator's Adafruit font keeps its BSD notice.
