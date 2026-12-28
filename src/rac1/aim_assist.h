// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: aim assist in the aim camera, on a controller (1.2.647; tied to the crosshair's enemy 1.2.648). Two
// helpers, each with its own slider (0: off), for the enemy the crosshair is on: the very one in the player's lock-on
// cone that the crosshair turns red on and the target reticle marks (lock_cam::crosshair_enemy_now; owner, 1.2.648:
// no cone or pick of its own):
// - the slowdown (aim_assist_slowdown): the player's own turn is slower while the crosshair is on an enemy;
// - the pull (aim_assist_pull): while the player pushes a stick, the view turns a share of the way that enemy moved
//   across it (his strafing, its own movement), no faster than a top speed. It never turns the view by itself.
// It changes only how the view turns: no shot, lock-on or reticle asks it.
//
// The enemy is chosen once a tick, after the level's tick (after_level_tick); the camera's step (game_camera.inc's
// view_after_input, which runs twice a tick and must answer the same both times) only reads what was worked out.
// The decisions themselves are move/aim_assist.h's.
#ifndef OMNI_RAC1_AIM_ASSIST_H
#define OMNI_RAC1_AIM_ASSIST_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::aim_assist {

// The settings, each 0..1 (0: that helper off), and the trace. Called at each settings pass.
void set(float slowdown, float pull, bool trace);

// Once a tick, after the level's tick. `aiming`: the aim camera is his and its view is the one shown, fully in;
// `view`: that view; `dt`: the tick's length, seconds. Not aiming, both helpers off, the keyboard and mouse in use,
// or the crosshair on no enemy: nothing is held, and the two answers below change nothing.
void after_level_tick(bool aiming, const openrac_camera& view, float dt);

// What the player's turn speed is multiplied by this tick (1: no slowdown).
float turn_scale();
// The pull's turn this tick, radians (yaw + = left, pitch + = up). False: none.
bool pull(float& yaw, float& pitch);

}  // namespace omni_controls::rac1::aim_assist

#endif  // OMNI_RAC1_AIM_ASSIST_H
