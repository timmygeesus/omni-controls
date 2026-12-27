// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the keyboard and mouse bindings (setting `keyboard_bindings`, 1.2.302). The keys for
// every action live in one file, `bindings.txt` in the mod's own data folder (beside the memory
// cards; the log gives its place), one action a line: `strafe = MouseRight`. The file is made with the
// defaults when there is none, and read again when it changes, so a changed key works at once.
//
// How: OpenRAC's own keyboard controls press pad 0's buttons first; while the player uses the
// keyboard and mouse in play (OpenRAC's button labels say so, the cursor captured), this replaces
// that report's eight action buttons (L1, L2, R1, R2 and the four face buttons) and its movement
// stick with what the file's keys hold, before the game or the mod's other features read it. So a
// key OpenRAC uses for something else (its right click picks on the Quick Select with the mouse,
// through the movement stick) does only what the file says. While Quick Select is held the stick
// is left to OpenRAC (the ring is picked with it). The camera stick, the d-pad, Select and Start
// stay OpenRAC's. A controller's report is never touched.
#ifndef OMNI_RAC1_KEY_BINDINGS_H
#define OMNI_RAC1_KEY_BINDINGS_H

#include <string>

#include "openrac/mod.hpp"
#include "rac1/bindings.h"

namespace omni_controls::rac1::key_bindings {

// Takes pad 0's reports and reads (or makes) the file. `buttons` are the mod's actions' buttons
// (Strafe, Shoot, Stance). Returns false, with `why`, when the port can't tell the keyboard from a
// controller or has no keyboard (then OpenRAC's own keys stay as they are). Call before every other
// feature's on_pad, so they read the replaced buttons.
bool load(openrac::Mod& mod, const Bindings& buttons, bool trace, std::string& why);

// The key a prompt is answered with, by its name for a player ("E", "Left Click"): Activate's first key in the file, or
// Quick Select's when Activate has none. "" when neither has one, on a controller, or with OpenRAC's own keys in use.
std::string prompt_key();

}  // namespace omni_controls::rac1::key_bindings

#endif  // OMNI_RAC1_KEY_BINDINGS_H
