// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: steering the game's own code for one tick (AGENTS.md section 9, "steer the game's own code; don't
// replace it"). The mod shows the game a word or a press just before it decides, and game.cpp puts it back at the
// start of the next tick, unless the game has changed it since. game.cpp keeps these edits (tick_edit, ring_press,
// ring_hide); the files that steer his movement (enhanced_moves.cpp) reach them here. Defined in game.cpp.
#ifndef OMNI_RAC1_STEER_H
#define OMNI_RAC1_STEER_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::steer {

// A hero word for this tick. `always`: put back even if his state has changed since (the animation frame and blend
// flag, which the animation code works out again from its own copy anyway).
void edit_float(openrac::gaddr at, float value, bool always = false);
void edit_int(openrac::gaddr at, std::int32_t value, bool always = false);
// A 16-bit hero value (at an even address): its whole word is edited, the other half kept.
void edit_short(openrac::gaddr at, std::int16_t value, bool always = false);
// Presses added to one poll of the pad's press history (its ring slot), or hidden from its newest `polls` polls.
void add_press(int slot, std::uint32_t bits);
void hide_presses(std::uint32_t mask, int polls);
// Polls since `mask` was last pressed, counted from 1; 0: not in the press history.
int press_age(std::uint32_t mask);
// How far the player himself turned the camera last tick (the stick or the mouse; + = left), radians: never what the
// camera does by itself, as following him. `moved`: how far the view turned since last tick, whoever turned it.
float players_camera_turn(float moved);
// What was decided this tick, for the trace line (" plain-jump", " exit"...).
void note(const std::string& what);

}  // namespace omni_controls::rac1::steer

#endif  // OMNI_RAC1_STEER_H
