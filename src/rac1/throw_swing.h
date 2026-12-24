// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ratchet's upper-body poses, implemented in throw_swing.cpp:
//   * the throw swing: when the wrench is thrown without the game's own throw (strafe + Square,
//     Stance + Wrench), his upper body plays his first wrench swing while his legs keep running,
//     strafing or jumping;
//   * the Stance pose: while Stance is held on the ground (Stance "Pack jump" or "Combo
//     button"), part of the game's crouch blended onto him without stopping him (body, each arm,
//     face, and the legs while he stands still), each part by its own slider;
//   * the everyday face: some of the crouch's face all the time standing, walking or running.
//     Holding Stance shows whichever face amount is higher: the two never add up.
#ifndef OMNI_RAC1_THROW_SWING_H
#define OMNI_RAC1_THROW_SWING_H

#include "openrac/mod.hpp"
#include "rac1/stance_throw.h"

#include <string>

namespace omni_controls::rac1::throw_swing {

// The launcher's sliders, each 0 (nothing) to 1 (all the way).
struct Amounts {
    // The Stance pose: how far each part goes toward the full crouch pose.
    float stationary_crouch = 0.5f;  // whole vanilla crouch while standing
    float body = 0.75f;          // the spine and neck
    float left_arm = 0.0f;       // each arm (layered on his own arm movement)
    float right_arm = 0.0f;
    float face = 0.6f;           // the face
    float legs = 0.0f;           // the hips, legs and tail during the transition out of the stance
    float ears = 0.25f;          // both ears toward his low-health droop (a layer)
    float ears_perk = 0.0f;      // both ears pricked up: the droop's change the other way
    // The Stance sprint's movement while he sprints (1 = his own, up to 2 = twice as big).
    bool sprint = false;         // the sprint's movement is on (with a speed boost or without)
    bool sprint_clip = true;     // it plays the Sprint animation (sprint_clip.h); off: the run with the numbers below
    float arm_swing = 1.35f;     // the arms' swing
    float chest_twist = 1.25f;   // the chest's twist
    float skate_left = 0.0f;     // each arm toward the ice skate's wide stance (a layer)
    float skate_right = 0.0f;
    float head_follow = 0.6f;    // how much the head follows the shoulders (1 fixed to the chest)
    float everyday_face = 0.0f;  // the crouch face all the time standing, walking or running
    float catch_speed = stance_throw::kCatchSpeed;  // the moving Stance throw's catch: this many times as fast
};

// Takes a callback after each game tick when any part is on: the throw swing (`swing`), the Stance
// ready stance (`stance`), or the everyday face (amounts.everyday_face above 0). His head keeps
// facing ahead during the swing. Whether the sprint's movement (arm swing, chest twist, skate arms)
// shows this tick is the tag SprintMoves (tags.h, game.cpp).
// Called again when a setting changes while playing (connect.h): the new values; what it learnt stays.
void load(openrac::Mod& mod, bool swing, bool stance, bool grapple, const Amounts& amounts, bool trace);

// For the trace: the throw pose's last tick (how it was set, its weight, key, stance).
std::string trace_note();

}  // namespace omni_controls::rac1::throw_swing

#endif  // OMNI_RAC1_THROW_SWING_H
