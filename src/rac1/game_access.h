// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: reading and writing the game, shared by every feature file (owner, 1.2.163). Each
// feature has its own file; they all reach the game through these few helpers, so none needs
// game.cpp's insides. game.cpp binds them at load (game::bind), before any hook runs.
#ifndef OMNI_RAC1_GAME_ACCESS_H
#define OMNI_RAC1_GAME_ACCESS_H

#include <cstdint>

#include "openrac/mod.hpp"
#include "rac1/data/addresses.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac2_numbers.h"

namespace omni_controls::rac1::game {

using openrac::gaddr;

// The mod and the disc, from load on.
void bind(openrac::Mod& mod, const omni_disc& disc);
openrac::Mod& mod();
const omni_disc& disc();

template <class T>
T peek(gaddr at) {
    return mod().memory().read<T>(at);
}

template <class T>
void poke(gaddr at, T value) {
    mod().memory().write<T>(at, value);
}

// Where the console's 32 MB of RAM ends.
constexpr gaddr kRamEnd = 0x02000000u;

// A pointer the game stored is usable if it's set and lands in the console's 32 MB of RAM. Every such check asks this.
inline bool valid(gaddr at) {
    return at != 0 && at < kRamEnd;
}
// Whether `size` bytes at game address `at` are mapped in this process, read and write: main memory, or room the port
// made past it (an effect's records on its draw's stack, 1.2.243; OpenRAC's own copies of menu lists, as the pause
// Options list with its Video item, 1.2.492). Windows asks the system; Linux: main memory only.
bool reachable(gaddr at, std::uint32_t size);

// Three floats in a row (a place, a row of a turn): out[0..2] from at, at + 4, at + 8.
inline void peek3(gaddr at, float out[3]) {
    for (std::uint32_t i = 0; i < 3; ++i) {
        out[i] = peek<float>(at + 4 * i);
    }
}

gaddr hero_at(std::uint32_t field);  // a field of the hero (data/memory.h OMNI_HERO_*)
gaddr pad_at(std::uint32_t field);   // a field of the first pad (OMNI_PAD_*)
// The game has deleted this object, or is deleting it (its state byte: G1_MOBY_STATE_DELETED / _DELETING).
bool deleted(gaddr moby);
gaddr ready_item();  // the item in his hand (its moby) while it is out and ready (G1_ITEM_READY), else 0
// Level programs load to a different place per level, so level globals are relocated on each use.
gaddr level_at(std::uint32_t address);
float game_float(std::uint32_t address);  // a float of the main program

// He is in a level: one is loaded and his moby is there. Ask this before any level global.
bool hero_in_level();
// The game's scene mode, a level global: 0 in play, G1_GAME_MODE_* in a menu or at a vendor, another number in a scene.
int scene_mode();
// The game has taken play from him (a scene, a menu, a vendor).
inline bool in_scene() {
    return scene_mode() != 0;
}

// This tick's time units. Until the game has set them (a tick between 1/100 and 1/25 s, a scale near
// 1), NTSC's stand in.
omni_tick read_tick();

// Whether the player is on a controller now: OpenRAC's device in use (any key or the mouse switches it to the
// keyboard and mouse, the controller back). A controller replay (recorder_link) counts as a controller.
bool on_controller();

int state();         // the hero's movement state (G1_STATE_*)
bool running_state(int st);  // a running state: the run, or the run through water
int control_mode();  // the hero's control mode (G1_MODE_*)
// The control modes where Ratchet is on his feet (standing, running, in the air, landing, swinging,
// waiting on an item, crouching).
bool on_foot_mode(int mode);
// Whether the game's Fire button works what is in his hand now: on foot, on the Swingshot's line, on a rail, or
// steering a shot he launched (where Fire sets it off). The one place Shoot asks (r2_shoot.cpp): there it is Fire.
bool fire_works_his_item();

// The pad's press history: the ring slot `back` polls ago (1 = the newest) and that slot's buttons.
int ring_slot(int back);
gaddr ring_buttons(int slot);

// An animation sequence record's word `index` (its keys, then its sound cues).
gaddr key_word(gaddr seq_record, int index);

// The level's mobys, one walk each list (1.2.264). `each(o)` is called for every one, in the list's order, and
// returns false to stop there.
// The live list (the disc's active_mobies: a pointer each, ended by 0 or one outside main memory; at most 1024).
// Nothing on a disc where it isn't known.
template <class Each>
void each_live_moby(Each each) {
    if (disc().active_mobies == 0) {
        return;
    }
    const gaddr list = level_at(disc().active_mobies);
    for (std::uint32_t i = 0; i < 1024; ++i) {
        const gaddr o = peek<std::uint32_t>(list + 4 * i);
        if (!valid(o) || !each(o)) {
            return;
        }
    }
}
// The update list the weapons' target searches walk (the disc's moby_updates: its first moby, then each one's
// next, OMNI_MOBY_UPDATE_NEXT; rebuilt each frame, L00 0x2657B8; at most 4096). False (none walked) on a disc where it
// isn't known.
template <class Each>
bool each_updated_moby(Each each) {
    if (disc().moby_updates == 0) {
        return false;
    }
    gaddr o = peek<std::uint32_t>(level_at(disc().moby_updates));
    for (int n = 0; n < 4096 && valid(o); ++n) {
        if (!each(o)) {
            break;
        }
        o = peek<std::uint32_t>(o + OMNI_MOBY_UPDATE_NEXT);
    }
    return true;
}

}  // namespace omni_controls::rac1::game

#endif  // OMNI_RAC1_GAME_ACCESS_H
