// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls on the first Ratchet & Clank (game.cpp).
#ifndef OMNI_RAC1_GAME_H
#define OMNI_RAC1_GAME_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1 {

// Checks the disc is one the mod knows, reads the launcher settings and connects to the game.
// Throws openrac::Error, with the reason, when it can't run.
void load(openrac::Mod& mod);

}  // namespace omni_controls::rac1

#endif  // OMNI_RAC1_GAME_H
