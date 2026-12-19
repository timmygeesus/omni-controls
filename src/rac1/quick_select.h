// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Quick Select's ring, for "Quick Select Time Freeze" (quick_select_time_freeze): watched so he
// keeps moving while it is up, and held still while Triangle is held. With the setting off nothing
// here is loaded: the mod leaves the Quick Select alone, for other mods that change it.
#ifndef UYA_MOVEMENT_QUICK_SELECT_H
#define UYA_MOVEMENT_QUICK_SELECT_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::quick_select {

// Takes the ring's hook point (rac1.hud.quick_select.update) and, for the pause, the pad reports.
// `hero` is the hero's address on this disc (for the trace). Returns whether the pause is on (false when this OpenRAC can't run
// the ring on its own). Throws openrac::Error to refuse.
bool load(openrac::Mod& mod, bool pause, bool trace, openrac::gaddr hero);

// At the start of each level tick (game.cpp's rac1.level.update_play hook): whether to hold the
// world this tick (the pause on, the ring up, Triangle held for longer than a tap). The effects'
// sounds are paused while it holds. `frame_scale`: this tick in 60ths of a second.
bool hold(float frame_scale);

// In place of a held level tick: the ring's own update, nothing else.
void run_ring();

// Whether the ring is up (updated this tick or the last). While it is, the game blanks his buttons
// and stick (pad mode 2), after Triangle is let go too, until the ring has closed.
bool ring_up();

}  // namespace omni_controls::rac1::quick_select

#endif  // UYA_MOVEMENT_QUICK_SELECT_H
