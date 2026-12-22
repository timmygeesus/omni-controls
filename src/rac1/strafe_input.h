// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the player's Strafe input, the one place it is read (owner, 1.2.508: "make the mod around what
// states the game is in, not what buttons are pressed; the buttons are just the inputs").
//
// asked() is whether the player asks for strafing now: with Strafing on Hold, the Strafe action held; on Toggle,
// a press turns it on, the next off. It is read from pad 0's raw report (the player's own input: the controller,
// or a key or mouse button bound to Strafe, key_bindings.cpp), never from the hero's copies of the pad, which the
// game blanks while the Quick Select is up (pad mode 2): so the Quick Select, or any mod's, never turns strafing
// mode, the passive camera or aiming off (until 1.2.507 it did, with Hold and Toggle). The modes (modes.h) turn
// this into strafing mode, the camera and aiming; every feature asks those, never a button.
//
// Toggle: only on foot (tag OnFoot) does a press count; elsewhere (Swingshot, grind rails, a ledge) the button is
// the game's and the toggle keeps its state for when he is back on foot. Out of play (tag Playing off: menus, a
// cutscene, a vehicle, a level change) the toggle turns off. (Until 1.2.507 the toggle showed the button held in
// the report instead, strafe_toggle.cpp: the Quick Select's blanking hid that too.)
#ifndef OMNI_RAC1_STRAFE_INPUT_H
#define OMNI_RAC1_STRAFE_INPUT_H

#include <cstdint>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::strafe_input {

// Takes pad 0's reports. `button` is the Strafe action's (Bindings::strafe). Call after the keyboard bindings'
// load (they press the button for a key) and before every other feature's on_pad. `on`: anything asks the Strafe
// input (off: asked() stays false). Called again when a setting changes while playing (connect.h).
void load(openrac::Mod& mod, std::uint32_t button, bool toggle, bool trace, bool on);

// Whether the player asks for strafing now (false before load).
bool asked();

}  // namespace omni_controls::rac1::strafe_input

#endif  // OMNI_RAC1_STRAFE_INPUT_H
