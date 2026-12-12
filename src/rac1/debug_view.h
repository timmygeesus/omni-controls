// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: on-screen debug views (Debug section of the settings), drawn over the game.
//   Aim laser:  while L2 strafes, a thin line from where the shot leaves to where it is aimed, with a
//               ball at each end: red for guns, yellow for the wrench in hand, a green ball otherwise.
//   Info panel: a small box with Ratchet's state, speed, stick and what the mod just did.
//   Ghost wrench: a bright marker on the thrown wrench and a trail of its flight (wrench_ghost.h).
#ifndef OMNI_RAC1_DEBUG_VIEW_H
#define OMNI_RAC1_DEBUG_VIEW_H

#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::debug_view {

// Takes the overlay if either view is on. Returns false if this OpenRAC can't draw overlays.
bool load(openrac::Mod& mod, bool aim_laser, bool info_panel, bool wrench_ghost);

// The info panel's text for this tick (one line per '\n'); game.cpp sets it each hero tick.
void set_panel(const std::string& text);

}  // namespace omni_controls::rac1::debug_view

#endif  // OMNI_RAC1_DEBUG_VIEW_H
