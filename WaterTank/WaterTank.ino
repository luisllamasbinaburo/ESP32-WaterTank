// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
// Water Tank: a small tank of 3D particle water behind the screen of an
// M5StickC Plus. Tilt it to pour, lay it flat to spread the water.
//
// On the ESP32 the physics runs on core 0 and the rendering on core 1, at the
// same time. They meet only to hand over a copy of the particle positions.
#include <M5Unified.h>
#include "Config.h"
#include "Liquid.h"
#include "WaterView.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

#if defined(ARDUINO_ARCH_ESP32)
#define TWO_CORES 1
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#else
#define TWO_CORES 0   // PC simulator: one thread, deterministic
#endif

Liquid liquid;
WaterView view;
M5Canvas canvas(&M5.Display);
Point3 drops[Settings::MaxParticles];          // what the renderer draws
int dropCount = 0;
uint32_t lastFrame = 0, statsTime = 0, frameCount = 0, stepCount = 0, framesPerSecond = 0, stepsPerSecond = 0;
bool displayReady = false;
// Filtered gravity in g: x right, y down, z into the screen. Written by the
// render loop (which reads the IMU), read by the physics.
volatile float gravityX = 0, gravityY = 1, gravityZ = 0;
volatile bool resetRequested = false;

// Runs the solver for `elapsed` seconds of real time; returns the steps taken.
int stepPhysics(float elapsed) {
    if (resetRequested) { liquid.reset(gravityY); resetRequested = false; }
    return liquid.update(elapsed, gravityX, gravityY, gravityZ);
}

#if TWO_CORES
Point3 shared[Settings::MaxParticles];         // latest positions from the physics
int sharedCount = 0;
volatile uint32_t physicsSteps = 0;
SemaphoreHandle_t sharedLock;

void physicsTask(void*) {
    uint32_t last = micros();
    for (;;) {
        const uint32_t now = micros();
        const int taken = stepPhysics((now - last) * 0.000001f);
        last = now;
        if (taken > 0) {
            physicsSteps = physicsSteps + taken;
            xSemaphoreTake(sharedLock, portMAX_DELAY);
            sharedCount = liquid.snapshot(shared);
            xSemaphoreGive(sharedLock);
        } else {
            vTaskDelay(1);   // ahead of real time: let core 0 breathe
        }
    }
}
#endif

void setup() {
    auto config = M5.config();
    M5.begin(config);
    M5.Display.setRotation(Settings::Rotation);
    M5.Display.setBrightness(160);
    canvas.setColorDepth(16);
    displayReady = canvas.createSprite(M5.Display.width(), M5.Display.height()) != nullptr
                   && view.begin(canvas.width(), canvas.height());
    if (!displayReady) {
        M5.Display.fillScreen(0);
        M5.Display.setTextColor(0xFFFF);
        M5.Display.drawString("Out of memory", 2, 10);
        return;
    }
    liquid.begin(canvas.width(), canvas.height());
    dropCount = liquid.snapshot(drops);
    view.showLabel("WATER TANK", 1.8f);
#if TWO_CORES
    sharedLock = xSemaphoreCreateMutex();
    sharedCount = liquid.snapshot(shared);
    xTaskCreatePinnedToCore(physicsTask, "physics", 4096, nullptr, 1, nullptr, 0);
#endif
    lastFrame = statsTime = micros();
}

void loop() {
    if (!displayReady) { delay(100); return; }
    const uint32_t now = micros();
    const uint32_t elapsed = now - lastFrame;
    if (elapsed < Settings::FrameMicros) { delay(1); return; }
    lastFrame = now;
    const float dt = elapsed * 0.000001f;

    M5.update();
    if (M5.BtnA.wasPressed()) view.nextPalette();
    if (M5.BtnB.wasPressed()) resetRequested = true;
    float ax = 0, ay = 0, az = 0;
    if (M5.Imu.getAccel(&ax, &ay, &az) && std::isfinite(ax) && std::isfinite(ay) && std::isfinite(az)) {
        // Light low-pass filter: removes IMU noise but keeps shakes.
        const float blend = 1.0f - std::exp(-dt * 22.0f);
        gravityX = gravityX + (ax * Settings::ImuXSign - gravityX) * blend;
        gravityY = gravityY + (ay * Settings::ImuYSign - gravityY) * blend;
        gravityZ = gravityZ + (az * Settings::ImuZSign - gravityZ) * blend;
    }

#if TWO_CORES
    xSemaphoreTake(sharedLock, portMAX_DELAY);
    dropCount = sharedCount;
    std::copy(shared, shared + sharedCount, drops);
    xSemaphoreGive(sharedLock);
    stepCount = physicsSteps;
#else
    stepCount += stepPhysics(dt);
    dropCount = liquid.snapshot(drops);
#endif
    view.draw(canvas, drops, dropCount, dt);

    ++frameCount;
    if (now - statsTime >= 1000000) {
        static uint32_t lastSteps = 0;
        framesPerSecond = frameCount; stepsPerSecond = stepCount - lastSteps;
        frameCount = 0; lastSteps = stepCount; statsTime = now;
    }
    if (Settings::ShowStats) {
        char text[40];
        std::snprintf(text, sizeof(text), "%u fps  %u steps/s", unsigned(framesPerSecond), unsigned(stepsPerSecond));
        canvas.setTextDatum(textdatum_t::top_left);
        canvas.setTextColor(0xFFFF);
        canvas.drawString(text, 4, 4);
    }
    canvas.pushSprite(0, 0);
}
