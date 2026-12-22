// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: a stick as the pad report's two bytes (1.2.369). Three facts in one place:
//  - how OpenRAC turns a real controller's stick into the bytes (measured from the owner's 1.2.365
//    recording: game.csv's bytes against controller.csv; its launcher's stick settings at their
//    defaults): the push's length squared (at most 1), its way spread to the square (the bigger axis
//    full at a full push), each axis not exactly 0 starting at the game's dead zone's edge and growing
//    by kOpenracStickRange;
//  - that turned round: the push the player made, from those bytes;
//  - the bytes the game reads as an exact push (its own reading turned round, rac1_numbers.h).
// Bytes grow right and down; pushes here are right + and up +.
#ifndef OMNI_RAC1_STICK_SHAPE_H
#define OMNI_RAC1_STICK_SHAPE_H

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "rac1/data/rac1_numbers.h"

namespace omni_controls::rac1::stick_shape {

inline constexpr float kOpenracStickRange = 80.0f;
inline constexpr int kOpenracMiddleX = 128;  // the bytes a resting stick sends
inline constexpr int kOpenracMiddleY = 127;

// A real stick (XInput's -32768..32767, up +) as OpenRAC sends it.
inline void openrac_bytes(int vx, int vy, std::uint8_t& bx, std::uint8_t& by) {
    const float x = static_cast<float>(vx) / 32768.0f, y = static_cast<float>(vy) / 32768.0f;
    const float length = std::sqrt(x * x + y * y);
    float ox = 0.0f, oy = 0.0f;
    if (length > 0.0f) {
        const float push = std::fmin(length, 1.0f) * std::fmin(length, 1.0f);
        const float most = std::fmax(std::fabs(x), std::fabs(y));
        ox = x == 0.0f ? 0.0f : std::copysign(G1_STICK_DEAD + kOpenracStickRange * std::fabs(x) / most * push, x);
        oy = y == 0.0f ? 0.0f : std::copysign(G1_STICK_DEAD + kOpenracStickRange * std::fabs(y) / most * push, y);
    }
    bx = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(128.0f + ox)), 0, 255));
    by = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(127.0f - oy)), 0, 255));
}

// The player's push from OpenRAC's bytes: its length (0..1) and each axis over the bigger one's
// (`sx`, `sy`: -1..1, the bigger axis +-1). Length 0 = resting.
inline float player_push(std::uint8_t bx, std::uint8_t by, float& sx, float& sy) {
    const auto axis = [](int offset) {
        const int a = std::abs(offset);
        return a < G1_STICK_DEAD ? 0.0f : std::copysign((a - G1_STICK_DEAD) / kOpenracStickRange, static_cast<float>(offset));
    };
    const float x = axis(bx - kOpenracMiddleX), y = axis(kOpenracMiddleY - by);
    const float squared = std::fmax(std::fabs(x), std::fabs(y));  // the bigger axis = the length squared
    if (squared <= 0.0f) {
        sx = sy = 0.0f;
        return 0.0f;
    }
    sx = x / squared;
    sy = y / squared;
    return std::sqrt(std::fmin(squared, 1.0f));
}

// The byte the game reads as a push of v (-1 .. 1, + = right or down): its own reading turned round,
// so a diagonal is exactly as long as a straight push.
inline std::uint8_t game_byte(float v) {
    if (v == 0.0f) {
        return G1_STICK_MIDDLE + 1;  // the middle a resting stick sends
    }
    const float a = G1_STICK_DEAD + std::fmin(std::fabs(v), 1.0f) * G1_STICK_RANGE;
    return static_cast<std::uint8_t>(G1_STICK_MIDDLE + std::copysign(a, v) + std::copysign(0.5f, v));
}

// The same, rounded outward: the game reads at least v. On a diagonal both axes read a little over,
// so a full push still reads as exactly full (the game caps the length at 1; the run's turn rules ask
// for exactly 1).
inline std::uint8_t game_byte_at_least(float v) {
    if (v == 0.0f) {
        return G1_STICK_MIDDLE + 1;
    }
    const float a = std::ceil(G1_STICK_DEAD + std::fmin(std::fabs(v), 1.0f) * G1_STICK_RANGE - 1e-4f);
    return static_cast<std::uint8_t>(G1_STICK_MIDDLE + std::copysign(a, v));
}

// The push the game reads from a byte (-1 .. 1, + = right or down): rac1_numbers.h's reading.
inline float game_push(std::uint8_t b) {
    const int offset = static_cast<int>(b) - G1_STICK_MIDDLE;
    const int a = std::abs(offset);
    if (a < G1_STICK_DEAD) {
        return 0.0f;
    }
    return std::copysign(std::fmin(1.0f, static_cast<float>(a - G1_STICK_DEAD) / G1_STICK_RANGE), static_cast<float>(offset));
}

}  // namespace omni_controls::rac1::stick_shape

#endif  // OMNI_RAC1_STICK_SHAPE_H
