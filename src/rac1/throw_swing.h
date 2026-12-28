// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ratchet's body poses, implemented in throw_swing.cpp:
//   * the throw swing: when the wrench is thrown without the game's own throw (strafe + Square,
//     Stance + Wrench), his upper body plays his first wrench swing while his legs keep running,
//     strafing or jumping;
//   * the Sprint animation (sprint_clip.h): while he sprints in the run, and nowhere else (1.2.652);
//   * the everyday face: some of the crouch's face all the time standing, walking or running;
//   * the left hand on a two-handed weapon (hand_hold.h): standing, walking, running and sprinting (1.2.659).
#ifndef OMNI_RAC1_THROW_SWING_H
#define OMNI_RAC1_THROW_SWING_H

#include "openrac/mod.hpp"
#include "rac1/stance_throw.h"

#include <string>

namespace omni_controls::rac1::throw_swing {

// The settings.
struct Amounts {
    bool sprint = false;         // Ready shows the sprint (with a speed boost or without)
    bool sprint_clip = true;     // ...as the Sprint animation (sprint_clip.h); off: it shows nothing
    float ready_pose = 0.0f;     // standing still with Ready held: this much of the vanilla crouch, 0 (none) to 1
    float everyday_face = 0.0f;  // the crouch face all the time standing, walking or running, 0 (none) to 1
    float catch_speed = stance_throw::kCatchSpeed;  // the moving Stance throw's catch: this many times as fast
    bool hand_hold = false;      // his left hand keeps its place on a two-handed weapon (hand_hold.h)
    float hand_steady = 1.0f;    // ...the place steadied over this many seconds (0: as the game's animation has it)
};

// Takes a callback after each game tick when any part is on: the throw swing (`swing`), the grapple's fire
// (`grapple`), the Sprint animation, the Ready pose, the everyday face (amounts.everyday_face above 0), or the left hand's hold. His head keeps
// facing ahead during the swing. Whether the Sprint animation shows this tick is the tag SprintMoves (tags.h,
// game.cpp); whether the Ready pose shows is throw_swing.cpp's `ready_stands`. Ready shows nothing else.
// Called again when a setting changes while playing (connect.h): the new values; what it learnt stays.
void load(openrac::Mod& mod, bool swing, bool grapple, const Amounts& amounts, bool trace);

// For the trace: the throw pose's last tick (how it was set, its weight, key, the Sprint animation's share, the left
// hand's hold and how far it was from its place before the arm was bent).
std::string trace_note();

}  // namespace omni_controls::rac1::throw_swing

#endif  // OMNI_RAC1_THROW_SWING_H
