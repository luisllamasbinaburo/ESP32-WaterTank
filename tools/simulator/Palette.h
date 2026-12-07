// Copyright (c) 2026 Luis Llamas. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <vector>

// Offline weighted median-cut. Preserve the transparency key and the most
// common enclosure/background colors exactly, then spend the remaining
// entries on the shaded RGB565 spheres.
inline std::map<uint32_t, uint8_t> MakePalette(
    const std::vector<std::vector<uint32_t>>& frames, std::vector<uint32_t>& palette) {
    struct Sample { uint32_t color, count; };
    std::map<uint32_t, uint32_t> histogram;
    for (const auto& frame : frames) for (auto c : frame) ++histogram[c];
    std::vector<Sample> samples;
    for (const auto& item : histogram) samples.push_back({item.first, item.second});
    // The transparency key (above 0xFFFFFF) always gets its own entry.
    std::sort(samples.begin(), samples.end(), [](const Sample& a, const Sample& b) {
        if ((a.color > 0xFFFFFF) != (b.color > 0xFFFFFF)) return a.color > 0xFFFFFF;
        return a.count > b.count;
    });
    std::map<uint32_t, uint8_t> lookup;
    const int reserved = std::min(8, int(samples.size()));
    for (int i = 0; i < reserved; ++i) {
        lookup[samples[i].color] = uint8_t(palette.size());
        palette.push_back(samples[i].color);
    }
    samples.erase(samples.begin(), samples.begin() + reserved);
    struct Box { std::vector<int> ids; };
    std::vector<Box> boxes;
    if (!samples.empty()) {
        Box first;
        first.ids.resize(samples.size());
        std::iota(first.ids.begin(), first.ids.end(), 0);
        boxes.push_back(std::move(first));
    }
    while (boxes.size() + palette.size() < 256) {
        int chosen = -1, channel = 0;
        double bestScore = -1;
        for (int i = 0; i < int(boxes.size()); ++i) {
            if (boxes[i].ids.size() < 2) continue;
            int low[3]{255, 255, 255}, high[3]{0, 0, 0};
            uint64_t count = 0;
            for (int id : boxes[i].ids) {
                const auto& s = samples[id]; count += s.count;
                for (int c = 0; c < 3; ++c) {
                    const int value = int((s.color >> (c * 8)) & 255);
                    low[c] = std::min(low[c], value); high[c] = std::max(high[c], value);
                }
            }
            for (int c = 0; c < 3; ++c) {
                const double score = (high[c] - low[c]) * std::sqrt(double(count));
                if (score > bestScore) { bestScore = score; chosen = i; channel = c; }
            }
        }
        if (chosen < 0) break;
        auto& ids = boxes[chosen].ids;
        const int shift = channel * 8;
        std::sort(ids.begin(), ids.end(), [&](int a, int b) {
            return ((samples[a].color >> shift) & 255) < ((samples[b].color >> shift) & 255);
        });
        uint64_t total = 0, partial = 0;
        for (int id : ids) total += samples[id].count;
        size_t split = 0;
        do { partial += samples[ids[split++]].count; } while (partial < total / 2 && split < ids.size() - 1);
        split = std::min(split, ids.size() - 1);
        Box right;
        right.ids.assign(ids.begin() + split, ids.end());
        ids.resize(split);
        boxes.push_back(std::move(right));
    }
    for (const auto& box : boxes) {
        uint64_t sum[3]{}, count = 0;
        for (int id : box.ids) {
            const auto& s = samples[id]; count += s.count;
            for (int c = 0; c < 3; ++c) sum[c] += uint64_t((s.color >> (c * 8)) & 255) * s.count;
        }
        palette.push_back(uint32_t((sum[2] / count << 16) | (sum[1] / count << 8) | (sum[0] / count)));
    }
    for (const auto& s : samples) {
        unsigned best = ~0u; uint8_t index = 0;
        for (size_t i = 0; i < palette.size(); ++i) {
            if (palette[i] > 0xFFFFFF) continue;   // transparency key, never a match
            const int r = int(s.color >> 16) - int(palette[i] >> 16);
            const int g = int((s.color >> 8) & 255) - int((palette[i] >> 8) & 255);
            const int b = int(s.color & 255) - int(palette[i] & 255);
            const unsigned distance = unsigned(2 * r * r + 3 * g * g + b * b);
            if (distance < best) { best = distance; index = uint8_t(i); }
        }
        lookup[s.color] = index;
    }
    return lookup;
}
