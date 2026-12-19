// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: Strafe as a toggle (setting `strafe_button` = Toggle, owner 1.2.311). A press of the
// Strafe action's button turns the strafe on, the next turns it off.
//
// How: in pad 0's raw report, before every other reader (after the keyboard bindings, which press the
// button for a key), the button is shown held while the toggle is on and not held while it is off. So
// everything that asks "is Strafe held" (game.cpp's pad hook, extras) works unchanged. Only while he
// is on foot (tag OnFoot): elsewhere (Swingshot, grind rails, a ledge) the report is left as it is, so
// the button does what the game does with it, and the toggle keeps its state for when he is back on
// foot. Out of play (tag Playing off: menus, a cutscene, a vehicle, a level change) the toggle turns
// off.
#ifndef OMNI_RAC1_STRAFE_TOGGLE_H
#define OMNI_RAC1_STRAFE_TOGGLE_H

#include <cstdint>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::strafe_toggle {

// Takes pad 0's reports. `button` is the Strafe action's (Bindings::strafe). Call after the keyboard
// bindings' load and before every other feature's on_pad.
void load(openrac::Mod& mod, std::uint32_t button, bool trace);

}  // namespace omni_controls::rac1::strafe_toggle

#endif  // OMNI_RAC1_STRAFE_TOGGLE_H
