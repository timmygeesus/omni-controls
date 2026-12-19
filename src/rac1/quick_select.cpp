// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Quick Select (level 00's program, PAL):
//   - Ratchet's update (L00 0x22A43C): Triangle pressed makes the ring, a HUD element whose update
//     is Hud_QuickSelect_Update (rac1.hud.quick_select.update, L00 0x238530), run each level tick
//     until it has closed. Triangle let go twice within 20 ticks (hero +0x22D6, L00 0x22A634) swaps
//     to the last weapon: the double tap. His update must see those presses and releases, so a tap
//     never holds the world.
//   - The ring: +0x70 grows while Triangle is held and shrinks once it is let go; at 0 the ring is
//     gone. +0x7B is 1 once the stick or the d-pad may choose. +0x74 is the slot chosen (-2 none).
//     Triangle let go: the chosen weapon is asked for (hero +0x20B8). Each update blanks his
//     buttons and stick for the next pad poll (pad +0x1CC = 2), so "the ring was updated" is the
//     time his input is blanked.
// The pause: once Triangle has been held longer than a tap with the ring up, the level's tick is
// left out (the world is held) and only the ring's update runs, through the hook point's entry. The
// tick Triangle is let go the level runs again, so his update sees the release and the ring takes
// the choice the game's own way.
// Sounds: the game's own freeze (main program, PAL 0x1FBCC0 / 0x1FDEE0) pauses sound group 29 with
// 0x12E528 and lets it go on with 0x12E558 (each followed by 0x12DDC0, which sends the sound
// commands); the music has its own calls, so it plays on. The pause does the same with group 29.
#include "rac1/quick_select.h"

#include <cstdint>
#include <cstdio>
#include <string>

#include "openrac/games/rac1.hpp"
#include "rac1/data/memory.h"
#include "rac1/move/pad.h"

namespace omni_controls::rac1::quick_select {
namespace {

namespace hp = openrac::rac1;

constexpr std::uint32_t RING_SHOWN = 0x70;   // byte: grows while Triangle is held, 0 = gone
constexpr std::uint32_t RING_SLOT = 0x74;    // the slot chosen, -2 none
constexpr std::uint32_t RING_CHOOSE = 0x7B;  // byte: 1 once the stick or d-pad may choose
// How long Triangle must be held, the ring up, before the world is held, in 60ths of a second:
// Going Commando's 4 (a tap is shorter).
constexpr float HOLD_AFTER = 4.0f;
constexpr int SOUND_GROUP = 29;  // the effects the game's own freeze pauses (not the music)
using SoundGroupCall = void (*)(std::int32_t group);
using SoundSendCall = void (*)();
SoundGroupCall s_sound_pause = nullptr;
SoundGroupCall s_sound_go_on = nullptr;
SoundSendCall s_sound_send = nullptr;
bool s_sounds_paused = false;

openrac::Mod* s_mod = nullptr;
hp::Hud_QuickSelect_Update::fn s_ring_update = nullptr;  // the ring's update, as the game calls it
bool s_pause = false;
bool s_trace = false;
openrac::gaddr s_hero = 0;

std::uint32_t s_ring = 0;   // the ring's address, from its last update
bool s_seen = false;        // the ring was updated in the last tick
bool s_now = false;         // ...and in this one
bool s_triangle = false;    // Triangle held on the first pad, from its last report
int s_triangle_ticks = 0;   // level ticks in a row that began with Triangle held
float s_triangle_time = 0;  // ...as 60ths of a second
bool s_held = false;        // the last tick was held
unsigned s_held_ticks = 0;  // the ticks held in a row

void trace_tick(bool held) {
    if (!s_trace || s_ring == 0) {
        return;
    }
    const auto& m = s_mod->memory();
    char line[200];
    std::snprintf(line, sizeof line,
                  "qs %s tri %d ring shown %d slot %d choose %d | state %#x item %d asked %d",
                  held ? "held" : "runs", s_triangle_ticks, m.read<std::uint8_t>(s_ring + RING_SHOWN),
                  m.read<std::int32_t>(s_ring + RING_SLOT), m.read<std::int8_t>(s_ring + RING_CHOOSE),
                  s_hero ? m.read<std::int32_t>(s_hero + OMNI_HERO_STATE) : -1,
                  s_hero ? m.read<std::int32_t>(s_hero + OMNI_HERO_ITEM_ID) : -1,
                  s_hero ? m.read<std::int32_t>(s_hero + OMNI_HERO_ITEM_ASKED) : -1);
    s_mod->info(line);
}

}  // namespace

bool load(openrac::Mod& mod, bool pause, bool trace, openrac::gaddr hero) {
    s_mod = &mod;
    s_trace = trace;
    s_hero = hero;
    if (pause) {
        s_ring_update = mod.hook_entry<hp::Hud_QuickSelect_Update>();
        if (s_ring_update == nullptr) {
            mod.warn("Quick Select pause is off: this OpenRAC can't run the Quick Select on its own");
        }
    }
    s_pause = pause && s_ring_update != nullptr;
    if (s_pause && mod.version() == "pal") {
        s_sound_pause = mod.function<SoundGroupCall>("func_0012E528");
        s_sound_go_on = mod.function<SoundGroupCall>("func_0012E558");
        s_sound_send = mod.function<SoundSendCall>("func_0012DDC0");
    }
    if (s_pause && (s_sound_pause == nullptr || s_sound_go_on == nullptr || s_sound_send == nullptr)) {
        s_sound_pause = s_sound_go_on = nullptr;
        s_sound_send = nullptr;
        mod.info("Quick Select pause: sounds play on (not found on this disc)");
    }

    if (s_pause) {
        mod.on_pad([](int port, std::uint8_t* report, int size) {
            if (port != 0 || size < 2) {
                return;
            }
            const unsigned word = static_cast<unsigned>(report[0]) | (static_cast<unsigned>(report[1]) << 8);
            s_triangle = omni_pad_raw_held(word, G1_BUTTON_QUICK_SELECT) != 0;
        });
    }

    // The ring's update: where it is.
    mod.hook<hp::Hud_QuickSelect_Update>([](auto original, std::uint32_t ring) {
        original(ring);
        s_ring = ring;
        s_now = true;
    });
    return s_pause;
}

// Pauses or lets go on the effects, as the game's own freeze does.
void sounds_paused(bool paused) {
    if (paused == s_sounds_paused || s_sound_pause == nullptr) {
        return;
    }
    s_sounds_paused = paused;
    (paused ? s_sound_pause : s_sound_go_on)(SOUND_GROUP);
    s_sound_send();
}

bool hold(float frame_scale) {
    s_seen = s_now;
    s_now = false;
    if (!s_pause) {
        return false;
    }
    s_triangle_ticks = s_triangle ? s_triangle_ticks + 1 : 0;
    s_triangle_time = s_triangle ? s_triangle_time + frame_scale : 0.0f;
    if (s_mod == nullptr || s_mod->loaded_level() < 0) {
        sounds_paused(false);
        s_held = false;
        s_held_ticks = 0;
        return false;
    }

    const bool hold_now = s_seen && s_ring != 0 && s_triangle && s_triangle_time > HOLD_AFTER;
    if (s_seen) {
        trace_tick(hold_now);
    }
    if (hold_now) {
        if (!s_held && s_trace) {
            s_mod->info("Quick Select held open: world held");
        }
        sounds_paused(true);
        s_held = true;
        ++s_held_ticks;
        return true;
    }
    if (s_held && s_trace) {
        s_mod->info("Quick Select let go: world runs again after " + std::to_string(s_held_ticks)
                    + " ticks held");
    }
    sounds_paused(false);
    s_held = false;
    s_held_ticks = 0;
    return false;
}

void run_ring() {
    if (s_ring_update != nullptr && s_ring != 0) {
        s_ring_update(s_ring);  // runs the hook above too: it notes the ring again
    }
}

bool ring_up() { return s_now || s_seen; }

}  // namespace omni_controls::rac1::quick_select
