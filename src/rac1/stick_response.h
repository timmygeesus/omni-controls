// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Movement stick: modern response" (1.2.369). OpenRAC squares a controller's stick and
// the game ignores the first part of each axis, so a gentle push (about 40%) doesn't move Ratchet at
// all; newer games (Rift Apart: 40% walks him) answer the stick in a straight line after a small dead
// zone. With it on, the movement stick's push the player made (stick_shape::player_push) is handed to
// the game as (push - kDeadZone) / (1 - kDeadZone), its way kept. A controller only (the keyboard's
// keys send exact pushes already), and the replay of a recording (it is a controller's).
#ifndef OMNI_RAC1_STICK_RESPONSE_H
#define OMNI_RAC1_STICK_RESPONSE_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::stick_response {

// Registers its pad callback: load it after the recorder's link (its replay comes first) and before
// the keyboard bindings (they write the stick themselves).
bool load(openrac::Mod& mod, bool trace);

}  // namespace omni_controls::rac1::stick_response

#endif  // OMNI_RAC1_STICK_RESPONSE_H
