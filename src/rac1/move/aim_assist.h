/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the aim camera's aim assist, as pure decisions (no game memory). Two helpers, each with its own
 * share (0: off): the slowdown (the player's own turn is slower with the crosshair on an enemy) and the pull
 * (the view turns a share of the way the enemy moved across it). Angles are radians.
 */
#ifndef OMNI_MOVE_AIM_ASSIST_H
#define OMNI_MOVE_AIM_ASSIST_H

#include <math.h>

/* The slowdown: what the player's turn speed is multiplied by with the crosshair on an enemy. `share` 0..1 (the
 * setting), `most` how much of the speed a full share takes away (0..1). */
static inline float omni_aim_assist_scale(float share, float most) {
    const float cut = share * most;

    return cut <= 0.0f ? 1.0f : cut >= 1.0f ? 0.0f : 1.0f - cut;
}

/* How far a thing `to` away from the eye (x, y, z) turned across the view by moving `moved`: round (yaw, + = left,
 * as atan2(y, x) grows) and up (pitch). Nothing for a thing at the eye or straight over it. */
static inline void omni_aim_assist_turn(const float to[3], const float moved[3], float* yaw, float* pitch) {
    const float flat2 = to[0] * to[0] + to[1] * to[1];
    const float dist2 = flat2 + to[2] * to[2];

    *yaw = 0.0f;
    *pitch = 0.0f;
    if (!(flat2 > 1e-4f) || !isfinite(dist2)) {
        return;
    }
    *yaw = (to[0] * moved[1] - to[1] * moved[0]) / flat2;
    {
        const float flat = sqrtf(flat2);
        const float out = (to[0] * moved[0] + to[1] * moved[1]) / flat; /* its move straight away, on the flat */
        *pitch = (flat * moved[2] - to[2] * out) / dist2;
    }
}

/* The pull's turn this tick: `share` of the way the enemy turned, no more than `top` either way. */
static inline float omni_aim_assist_pull(float turned, float share, float top) {
    const float turn = turned * share;

    return turn > top ? top : turn < -top ? -top : turn;
}

#endif /* OMNI_MOVE_AIM_ASSIST_H */
