// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Pause the classic hyperstrike turn" (pause_classic_hyperstrike_turn), a vanilla
// bug fix, its own feature (1.2.163). On the game's Active Camera (Vanilla), the stick turns the camera not at
// all during the wrench slam, then the turn fades back in.
#ifndef OMNI_RAC1_FIX_HYPERSTRIKE_TURN_H
#define OMNI_RAC1_FIX_HYPERSTRIKE_TURN_H

#include "rac1/game_access.h"

namespace omni_controls::rac1::fix_hyperstrike_turn {

// At load: on or off (the setting, read in game.cpp's read_options).
void load(bool on);

// In the Active Camera (Vanilla)'s update (`cam`: the camera's moby): how much of the stick's turn the camera
// gets this update, 0 to 1 (1 when off, or not the game's Active Camera (Vanilla)).
float turn_scale(game::gaddr cam);

}  // namespace omni_controls::rac1::fix_hyperstrike_turn

#endif  // OMNI_RAC1_FIX_HYPERSTRIKE_TURN_H
