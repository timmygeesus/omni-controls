// SPDX-License-Identifier: GPL-3.0-or-later
//
// A projectile the mod owns: a point that flies along its velocity (straight, or turning toward a
// target), tested each tick against the level and its objects with the game's own line test
// (collision_line, as the game's shots ask it), and ending where it hits, when its life runs out or
// when it is out of reach. It draws nothing and damages nothing: the weapon that fires it decides what
// rides on it (the Suck Cannon: the enemy it fires, suck_cannon.cpp) and what a hit does.
#ifndef UYA_MOVEMENT_PROJECTILE_H
#define UYA_MOVEMENT_PROJECTILE_H

#include "openrac/mod.hpp"

#include <cmath>

namespace omni_controls::rac1::projectile {

// Why a projectile's flight ended (or that it flies on).
enum End {
    FLYING,
    HIT_LEVEL,     // the level's walls or ground
    HIT_MOBY,      // an object (Shot::hit_slot says which)
    LIFE_OVER,     // its life ran out
    OUT_OF_REACH,  // further than its reach from where the reach is measured (the shooter)
};

struct Shot {
    float point[3] = {};     // where it is
    float velocity[3] = {};  // units a tick
    float life = 0.0f;       // how long it flies, 60ths of a second (counted with the frame scale)
    float age = 0.0f;        // how long it has flown, 60ths of a second
    float reach = 0.0f;      // how far from the shooter it may go (0: no limit)
    float gravity = 0.0f;    // how much it falls, units a tick a tick at frame scale 1 (x frame scale squared; 0: flies straight)
    int hit_slot = -1;       // the object it hit (HIT_MOBY), its slot
    float normal[3] = {};    // the face it hit's normal
};

// Turns v toward `to` (from `from`), keeping its speed: the shot then heads straight at it.
inline void head_at(float v[3], const float from[3], const float to[3]) {
    const float speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (speed <= 0.0f || length < 1e-4f) {
        return;
    }
    for (int i = 0; i < 3; ++i) {
        v[i] = d[i] * (speed / length);
    }
}

// Turns v so that, falling by `gravity` a tick a tick (as fly lets it fall: it moves, then falls), it
// lands on `to` (from `from`), keeping its speed, as a thrown ball or a cannon: of the two ways (flat
// and high), the one nearer the way it heads now. Too far for its speed: 45 degrees up toward it (its
// longest throw) and false. No gravity, or `to` straight above or below: heads straight at it.
inline bool lob_at(float v[3], const float from[3], const float to[3], float gravity) {
    const float half = gravity * 0.5f;  // fly's steps run half a tick's fall behind the smooth curve
    const float speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + (v[2] + half) * (v[2] + half));
    const float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float flat = std::sqrt(d[0] * d[0] + d[1] * d[1]);
    if (gravity <= 0.0f || flat < 1e-4f || speed <= 0.0f) {
        head_at(v, from, to);
        return true;
    }
    const float s2 = speed * speed;
    const float room = s2 * s2 - gravity * (gravity * flat * flat + 2.0f * d[2] * s2);
    const bool reaches = room >= 0.0f;
    float slope = 1.0f;  // tan of the angle up
    if (reaches) {
        const float low = (s2 - std::sqrt(room)) / (gravity * flat);
        const float high = (s2 + std::sqrt(room)) / (gravity * flat);
        const float vflat = std::sqrt(v[0] * v[0] + v[1] * v[1]);
        const float now = vflat > 1e-6f ? (v[2] + half) / vflat : low;  // its slope now
        slope = std::fabs(high - now) < std::fabs(low - now) ? high : low;
    }
    const float c = 1.0f / std::sqrt(1.0f + slope * slope);
    v[0] = d[0] / flat * speed * c;
    v[1] = d[1] / flat * speed * c;
    v[2] = speed * slope * c - half;
    return reaches;
}


// What the line test passes over (the shooter, the shot's own passenger, ...): true to fly on.
using Skip = bool (*)(int slot);

// One tick of flight: moves the point along its velocity up to the first thing on the way (not one
// `ignore` or `skip` names), then lets it fall by its gravity, ages it by frame_scale, and checks its
// life and its reach from `from`.
// Returns how it ended (FLYING: it flies on); the point is where it ended.
End fly(openrac::Mod& mod, Shot& s, float frame_scale, int ignore, Skip skip, const float from[3]);

// The game's lob at a set speed across (the Bomb, Decoy and Doom gloves' throws, L00 0x2C3790, 0x2D33E0,
// 0x2C8680): across toward `to` at `speed` units a tick, and up just enough to come down on it after the ticks
// that takes, as the game flies it (it moves, then falls by `fall`). `facing`: the way when `to` is straight
// above or below.
inline void throw_across(float v[3], const float from[3], const float to[3], float speed, float fall, float facing) {
    const float dx = to[0] - from[0];
    const float dy = to[1] - from[1];
    const float across = std::sqrt(dx * dx + dy * dy);
    if (across > 1e-4f) {
        v[0] = dx / across * speed;
        v[1] = dy / across * speed;
    } else {
        v[0] = std::cos(facing) * speed;
        v[1] = std::sin(facing) * speed;
    }
    const float n = std::fmax(across / speed, 1.0f);  // ticks to get there
    v[2] = (to[2] - from[2] + fall * n * (n - 1.0f) * 0.5f) / n;
}

// The game's 45-degree lob (the Mine Glove's throw, L00 0x2C2C30): as fast up as across, and a point at or above
// the 45-degree line taken as just under it (as the game). Worked out a tick at a time (it moves, then falls by
// `fall`), so it comes down on `to`. Not copied: the game's shortest throw, 1 across (owner 1.2.237: a point at his
// feet was thrown 1 out to his left, from his hand).
inline void throw_45(float v[3], const float from[3], const float to[3], float fall, float facing) {
    const float dx = to[0] - from[0];
    const float dy = to[1] - from[1];
    const float flat = std::sqrt(dx * dx + dy * dy);
    const float across = flat;
    float dz = to[2] - from[2];
    if (dz >= across) {
        dz = across - 0.01f;
    }
    // across = speed x n and dz = speed x n - fall x n(n - 1)/2, so n(n - 1) = 2(across - dz)/fall
    const float n = fall > 0.0f ? 0.5f + std::sqrt(0.25f + 2.0f * (across - dz) / fall) : 1.0f;
    const float speed = across / n;
    if (flat > 1e-4f) {
        v[0] = dx / flat * speed;
        v[1] = dy / flat * speed;
    } else {
        v[0] = std::cos(facing) * speed;
        v[1] = std::sin(facing) * speed;
    }
    v[2] = speed;
}

}  // namespace omni_controls::rac1::projectile

#endif  // UYA_MOVEMENT_PROJECTILE_H
