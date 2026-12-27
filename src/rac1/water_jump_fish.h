// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "The fish and the water jump" (water_jump_fish), part of the Water jump (1.2.636). The big fish of
// Rilgar's sea (class 35, L05 0x2D28D0) counts down while he swims on the surface and eats him at 0. Out of the water it
// starts the wait again (3 s, 10 s inside its own area), except in the game's jump out of the water (state 0x12): there
// the wait runs on. The mod's double jump and glide out of the water are other states, so each one started the wait
// again and he could cross the whole sea. Now the fish is shown state 0x12 during its own update for as long as a
// flight that began with that jump lasts (move/air.h omni_water_flight): the game's own rule, through the whole flight.
#ifndef OMNI_RAC1_WATER_JUMP_FISH_H
#define OMNI_RAC1_WATER_JUMP_FISH_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::water_jump_fish {

// The settings pass: takes the fish's update hook at the start whatever the setting (connect.h); later calls set `on`.
void load(openrac::Mod& mod, bool on, bool trace);

}  // namespace omni_controls::rac1::water_jump_fish

#endif  // OMNI_RAC1_WATER_JUMP_FISH_H
