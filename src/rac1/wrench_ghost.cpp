// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the ghost wrench (wrench_ghost.h).
//
// How the game flies the thrown wrench (rac1-decomp: wrench_update, states 10 out and 11 back):
// each tick it moves, then checks the line from its old place to its new one against the level.
// On a hit it plays a clink, halves its speed and turns back (state 11); running out of speed also
// turns it back, but at speed 0. It also lifts itself above the floor unless the hero's byte
// +0x20B3 is set (magnet gravity). A throw right at a nearby wall starts with a "collided" flag
// (its data +0x76).
//
// The wrench updates with the other objects at the start of the level's tick, before Ratchet
// (level_update_play: objects, then coordinate_hero_frame_update). OpenRAC's per-object gate
// doesn't see it, so this works between ticks instead:
//   end of a tick:  a turn back with speed left is a bounce: state 10 again, speed doubled back.
//                   The collided flag cleared. The trail point recorded. While it flies, the
//                   no-lift byte set for the next tick's object updates.
//   Ratchet's update starting: the no-lift byte back as it was.
// The clink and the sparks still happen at each wall it passes; enemies are still hit.
#include "rac1/wrench_ghost.h"

#include <cstdint>
#include <string>

namespace omni_controls::rac1::wrench_ghost {

namespace {

using openrac::gaddr;

constexpr std::uint32_t kHeroItemMoby = 0x1090;
constexpr std::uint32_t kHeroItemId = 0x10B8;
constexpr std::uint32_t kHeroNoGroundLift = 0x20B3;  // the gravity mode byte; the wrench reads it
constexpr int kWrenchItem = 8;

constexpr std::uint32_t kMobyPosition = 0x10;
constexpr std::uint32_t kMobyState = 0x20;  // u8: 10 flying out, 11 coming back
constexpr std::uint32_t kMobyData = 0x78;   // the wrench's own data
constexpr std::uint32_t kDataSpeed = 0x60;
constexpr std::uint32_t kDataCollided = 0x76;  // s16
constexpr int kOut = 10;
constexpr int kBack = 11;

openrac::Mod* g_mod = nullptr;
gaddr g_hero = 0;
bool g_on = false;
bool g_trace = false;
int g_last_state = 0;        // the wrench's state at the end of the last tick
bool g_lift_saved = false;   // the no-lift byte is ours until Ratchet's update
std::uint8_t g_saved_lift = 0;
int g_bounces = 0;
Trail g_trail;

bool usable(gaddr a) { return a != 0 && a < 0x02000000u; }

void say(const std::string& text) {
    if (g_trace) {
        g_mod->info("ghost wrench: " + text);
    }
}

gaddr wrench_moby() {
    auto m = g_mod->memory();
    if (m.read<std::int32_t>(g_hero + kHeroItemId) != kWrenchItem) {
        return 0;
    }
    const gaddr item = m.read<std::uint32_t>(g_hero + kHeroItemMoby);
    return usable(item) ? item : 0;
}

}  // namespace

void load(openrac::Mod& mod, gaddr hero, bool trace) {
    g_mod = &mod;
    g_hero = hero;
    g_trace = trace;
    g_on = true;
    g_last_state = 0;
    g_lift_saved = false;
    g_bounces = 0;
    g_trail = Trail{};
    mod.info("Ghost wrench: on (the thrown wrench passes through walls)");
}

bool on() { return g_on; }

void hero_starting() {
    if (!g_on || !g_lift_saved) {
        return;
    }
    g_lift_saved = false;
    g_mod->memory().write<std::uint8_t>(g_hero + kHeroNoGroundLift, g_saved_lift);
}

void end_of_tick() {
    if (!g_on) {
        return;
    }
    // Ratchet's update didn't run this tick (a scene, a pause): the byte back first.
    hero_starting();

    auto m = g_mod->memory();
    const gaddr moby = wrench_moby();
    const gaddr data = usable(moby) ? m.read<std::uint32_t>(moby + kMobyData) : 0;
    int state = usable(moby) ? m.read<std::uint8_t>(moby + kMobyState) : 0;
    const bool flying = usable(data) && (state == kOut || state == kBack);

    if (flying) {
        if (state == kOut && !g_trail.flying) {
            g_trail.count = 0;  // a new throw
            g_bounces = 0;
            say("throw seen");
        }
        g_trail.flying = true;
        g_trail.ticks_since = 0;

        const float speed = m.read<float>(data + kDataSpeed);
        if (g_last_state == kOut && state == kBack) {
            if (speed > 0.0f) {
                m.write<std::uint8_t>(moby + kMobyState, static_cast<std::uint8_t>(kOut));
                m.write<float>(data + kDataSpeed, speed * 2.0f);
                state = kOut;
                ++g_bounces;
                say("bounce off a wall undone (" + std::to_string(g_bounces) + " this throw)");
            } else {
                say("turning back: out of speed");
            }
        }
        m.write<std::int16_t>(data + kDataCollided, 0);

        if (g_trail.count < Trail::kMax) {
            for (int i = 0; i < 3; ++i) {
                g_trail.points[g_trail.count][i] = m.read<float>(moby + kMobyPosition + 4u * i);
            }
            g_trail.count += 1;
        }

        // No floor lift for its next update (at the start of the next tick, before Ratchet's).
        g_saved_lift = m.read<std::uint8_t>(g_hero + kHeroNoGroundLift);
        g_lift_saved = true;
        m.write<std::uint8_t>(g_hero + kHeroNoGroundLift, 1);
    } else if (g_trail.flying) {
        g_trail.flying = false;
        g_trail.ticks_since = 0;
    } else if (g_trail.ticks_since < 100000) {
        g_trail.ticks_since += 1;
    }
    g_last_state = state;
}

const Trail& trail() { return g_trail; }

}  // namespace omni_controls::rac1::wrench_ghost
