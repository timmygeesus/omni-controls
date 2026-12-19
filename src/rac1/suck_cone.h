// SPDX-License-Identifier: GPL-3.0-or-later
//
// Debug view "Suck Cannon pull cone" (setting suck_cone): while the Suck Cannon is in his hand, the
// region its pull takes enemies from, as the game's own test decides it (weapons.h, G1_SUCK_*): a
// cone of +-12 degrees in yaw and in pitch around the gun's aim, out to 15 units (cyan), and the
// wide +-110 degrees close in, within 3 units (yellow). Lines only; the beam's own picture is the
// game's. Looks only.
#ifndef UYA_MOVEMENT_SUCK_CONE_H
#define UYA_MOVEMENT_SUCK_CONE_H

#include "openrac/mod.hpp"
#include "rac1/data/addresses.h"
#include "rac1/debug_view.h"

namespace omni_controls::rac1::suck_cone {

void load(openrac::Mod& mod, const omni_disc& disc);

// The cone's lines for this tick, up to max into out (none without the Suck Cannon in hand);
// returns how many.
int lines(debug_view::Line* out, int max);

}  // namespace omni_controls::rac1::suck_cone

#endif  // UYA_MOVEMENT_SUCK_CONE_H
