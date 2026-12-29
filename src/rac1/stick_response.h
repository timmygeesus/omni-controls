// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Movement stick: modern response" (1.2.369). OpenRAC squares a controller's stick and
// the game ignores the first part of each axis, so a gentle push (about 40%) doesn't move Ratchet at
// all; newer games (Rift Apart: 40% walks him) answer the stick in a straight line after a small dead
// zone. With it on, the movement stick's push the player made (stick_shape::player_push) is handed to
// the game shaped (Shape: a dead zone, a curve, full a little before the edge), its way kept, the same at every angle (a round
// stick: since 1.2.537; a diagonal read stronger on OpenRAC's square). A controller only (the keyboard's
// keys send exact pushes already), and the replay of a recording (it is a controller's).
#ifndef OMNI_RAC1_STICK_RESPONSE_H
#define OMNI_RAC1_STICK_RESPONSE_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::stick_response {

// The response's shape (developer sliders; 1.2.706).
struct Shape {
    float dead_zone = 0.10f;  // a push under this share of the stick's travel does nothing
    float full_at = 0.95f;    // a push of this share or more is a full push
    float curve = 1.3f;       // between them: 1 a straight line, over 1 gentler near the dead zone
};

// Registers its pad callback: load it after the recorder's link (its replay comes first) and before
// the keyboard bindings (they write the stick themselves).
// `on`: the setting; called again when it changes while playing (connect.h). Returns whether it is on.
bool load(openrac::Mod& mod, bool on, bool trace, const Shape& shape);

// Whether the stick the game reads this tick is the modern response's (on, a controller in use): its
// push is already the player's at every angle, so UYA's stick measure (made for the square) stays off.
bool shaping();

}  // namespace omni_controls::rac1::stick_response

#endif  // OMNI_RAC1_STICK_RESPONSE_H
