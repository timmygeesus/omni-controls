/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the Up Your Arsenal strafe as pure decisions - which way the stick points, the
 * pause when changing sides, flips, the hip twist, turning to the camera from a stand, stepping the
 * run animation backwards for the backpedal, Shoot as the fire button, and strafing on walls.
 * Sources: rac2-decomp's strafe code (its sector, side, flip, drift and twist functions) and UYA's
 * (rac3-decomp hero_strafe_walk, hero_walk_jump).
 */
#ifndef OMNI_MOVE_STRAFE_H
#define OMNI_MOVE_STRAFE_H

#include <math.h>

#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/move/angles.h"

/* Which way the stick points: the numbering both games use. */
enum {
    OMNI_STICK_LEFT = 0,
    OMNI_STICK_RIGHT = 1,
    OMNI_STICK_FORWARD = 2,
    OMNI_STICK_BACK = 3
};

/* ---- the stick's direction ---- */

/* On screen: pad x to the right, y down. Back wins ties, then right, then left; else forward. */
static inline int omni_stick_sector(float x, float y) {
    const float a = atan2f(y, x);
    if (omni_angle_gap(a, OMNI_HALF_PI) < G2_STRAFE_SECTOR) {
        return OMNI_STICK_BACK;
    }
    if (omni_angle_gap(a, 0.0f) < G2_STRAFE_SECTOR) {
        return OMNI_STICK_RIGHT;
    }
    if (omni_angle_gap(a, OMNI_PI) < G2_STRAFE_SECTOR) {
        return OMNI_STICK_LEFT;
    }
    return OMNI_STICK_FORWARD;
}

static inline int omni_backpedalling(int sector, float stick) {
    return sector == OMNI_STICK_BACK && stick > G2_STRAFE_BACKPEDAL_STICK;
}

/* Strafing, the stick points into his back half: straight back or a back diagonal (pad y down,
 * as in omni_stick_sector). Stance's movement rests there; straight sideways is still the front. */
static inline int omni_stick_behind(float y) {
    return y > 0.0f;
}

/* Relative to his facing instead of the screen (the first game's own test, used by the flip). */
static inline int omni_stick_vs_facing(float move_yaw, float facing) {
    const float quarter = 0.785398185f;
    const float a = omni_angle_sub(move_yaw, facing);
    if (omni_angle_gap(a, OMNI_PI) < quarter) {
        return OMNI_STICK_BACK;
    }
    if (omni_angle_gap(a, -OMNI_HALF_PI) < quarter) {
        return OMNI_STICK_RIGHT;
    }
    if (omni_angle_gap(a, OMNI_HALF_PI) < quarter) {
        return OMNI_STICK_LEFT;
    }
    return OMNI_STICK_FORWARD;
}

/* ---- changing sides ---- */

/* Two short countdowns remember which side he strafed to last. */
typedef struct omni_side_timers {
    int left;
    int right;
} omni_side_timers;

/* This tick's factor on his speed. Swapping straight from right to left stops him for a moment;
 * swapping from left to right brings the speed back over a few ticks. Off his feet nothing slows. */
static inline float omni_side_change_factor(omni_side_timers* s, int sector, int on_foot) {
    if (s->left > 0) {
        s->left--;
    }
    if (s->right > 0) {
        s->right--;
    }
    if (!on_foot) {
        return 1.0f;
    }
    if (sector == OMNI_STICK_LEFT) {
        s->left = G2_STRAFE_SIDE_TICKS;
        return s->right != 0 ? G2_STRAFE_REVERSE : 1.0f;
    }
    if (sector == OMNI_STICK_RIGHT) {
        s->right = G2_STRAFE_SIDE_TICKS;
        if (s->left != 0) {
            return (float)(G2_STRAFE_SIDE_TICKS - s->left) / (float)G2_STRAFE_SIDE_TICKS;
        }
    }
    return 1.0f;
}

/* ---- facing the camera ---- */

static inline int omni_off_camera(float facing, float camera_yaw, float by) {
    return omni_angle_gap(facing, camera_yaw) >= by;
}

/* From a stand with a light stick, a strafe that isn't facing the camera walks him round to it
 * (the first game wouldn't start moving by itself). */
static inline int omni_strafe_standing_start(float facing, float camera_yaw, float stick) {
    if (stick > G2_STRAFE_START_STICK) {
        return 0;
    }
    return omni_off_camera(facing, camera_yaw, G2_STRAFE_START_ANGLE);
}

/* ---- flips ---- */

/* X while strafing flips him if the stick is pushed nearly all the way, any way but forward. */
static inline int omni_flip_wanted(float stick, int sector) {
    return stick > G2_FLIP_STICK && sector != OMNI_STICK_FORWARD;
}

/* The first game eases the flip's sideways drift toward its own goal by one step each tick (toward 0
 * close to landing). To land on `want` after that, start one step on the far side of its goal. */
static inline float omni_drift_for_rac1(float want, int rac1_to_zero, const omni_tick* t) {
    const float its_goal = rac1_to_zero ? 0.0f : G1_FLIP_DRIFT * t->ft;
    const float its_step = G1_FLIP_DRIFT_STEP * t->ft2;
    if (want > its_goal) {
        return want + its_step;
    }
    if (want < its_goal) {
        return want - its_step;
    }
    return want;
}

/* This tick's flip drift: UYA eases toward the stick times its rate (never under its minimum). */
static inline float omni_flip_drift(float drift, float stick, int rac1_to_zero, const omni_tick* t) {
    const float least = g2_speed(G2_FLIP_DRIFT_MIN, t);
    float goal = stick * g2_speed(G2_FLIP_DRIFT_PER_STICK, t);
    if (goal < least) {
        goal = least;
    }
    const float eased = omni_step_toward(drift, goal, g2_accel(G2_FLIP_DRIFT_STEP, t));
    return omni_drift_for_rac1(eased, rac1_to_zero, t);
}

static inline float omni_flip_drift_start(const omni_tick* t) {
    return g2_speed(G2_FLIP_DRIFT_START, t);
}

/* ---- A second fire button ("Shoot": the shoot action's button shown as the game's fire) ---- */

/* Button bits with `from` moved onto `to`. */
static inline unsigned omni_button_as(unsigned buttons, unsigned from, unsigned to) {
    const unsigned moved = (buttons & from) ? to : 0u;
    return (buttons & ~from) | moved;
}

/* The pad's button copies, as the game keeps them each poll. */
typedef struct omni_pad_copies {
    unsigned held, pressed, released, raw_held, raw_pressed, raw_released;
} omni_pad_copies;

/* The copies with `from` turned into `to`. `to`'s press and release are worked out again from last
 * poll's (already remapped) held buttons, so a held `from` presses `to` once; `lock` holds presses
 * back this poll, as the game can. */
static inline omni_pad_copies omni_remap_button(omni_pad_copies in, unsigned last_held, unsigned last_raw,
                                                int lock, unsigned from, unsigned to) {
    const unsigned both = from | to;
    omni_pad_copies out;
    out.held = omni_button_as(in.held, from, to);
    out.raw_held = omni_button_as(in.raw_held, from, to);
    const unsigned to_now = out.held & to;
    const unsigned press = lock ? 0u : (~last_held & out.held & to);
    const unsigned release = lock ? 0u : (to_now ? 0u : last_held & to);
    out.pressed = (in.pressed & ~both) | press;
    out.released = (in.released & ~both) | release;
    out.raw_pressed = (in.raw_pressed & ~both) | (~last_held & out.raw_held & to);
    out.raw_released = (in.raw_released & ~both) | (to_now ? 0u : last_raw & to);
    return out;
}

/* ---- the hip twist ---- */

/* How far his hips turn toward where he's going (the body turns the other way). */
static inline float omni_hip_twist(float going_yaw, float facing) {
    return omni_angle_sub(going_yaw, facing);
}

static inline int omni_hip_twist_on(float stick, int state, int backpedalling) {
    if (backpedalling || state == G1_STATE_HIGH_JUMP) {
        return 0;
    }
    return stick > G2_TWIST_STICK;
}

/* ---- the backpedal: a looping animation played backwards ---- */

/* A place in a looping animation: `time` of the way from key `frame` toward key `next`. */
typedef struct omni_anim_place {
    float time;
    int frame;
    int next;
} omni_anim_place;

/* Steps the place back by speed x the key's rate. Time carried over a key boundary is re-rated for
 * the key it lands in. Returns how many keys it went back over (at most one loop). */
static inline int omni_anim_step_back(omni_anim_place* p, float speed, const float* rates, int count) {
    if (count <= 0 || p->frame < 0 || p->frame >= count) {
        return 0;
    }
    int keys_back = 0;
    p->time -= speed * rates[p->frame];
    while (p->time < 0.0f && keys_back < count) {
        const int from = p->frame;
        const float from_rate = rates[from];
        p->next = from;
        p->frame = (from + count - 1) % count;
        const float carried = from_rate > 0.0f ? p->time / from_rate * rates[p->frame] : 0.0f;
        p->time = carried + 1.0f;
        keys_back++;
    }
    if (p->time < 0.0f) {
        p->time = 0.0f;
    }
    return keys_back;
}

/* The place in sixteenths of a key, the way the game times an animation's sound cues. */
static inline int omni_anim_sixteenths(const omni_anim_place* p) {
    return p->frame * 16 + (int)(p->time * 16.0f);
}

/* Whether going back from `from` to `to` (sixteenths) went past a cue at `at`; `wrapped` when the
 * step crossed the loop's start. */
static inline int omni_anim_passed_back(int from, int to, int at, int wrapped) {
    if (wrapped) {
        return at <= from || to < at;
    }
    return to < at && at <= from;
}

/* ---- strafing on walls and ceilings ---- */

/* His velocity strafing on a surface with its own gravity: the stick's world direction with the
 * part into the surface taken out, at `speed`. 0 (and `out` untouched) when there's no surface or
 * the stick points straight into it. */
static inline int omni_surface_velocity(const float stick[3], const float normal[3], float speed,
                                        float out[3]) {
    const float n_sq = normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2];
    if (n_sq < 1e-6f) {
        return 0;
    }
    const float into = (stick[0] * normal[0] + stick[1] * normal[1] + stick[2] * normal[2]) / n_sq;
    const float flat[3] = {stick[0] - into * normal[0], stick[1] - into * normal[1],
                           stick[2] - into * normal[2]};
    const float along_len = sqrtf(flat[0] * flat[0] + flat[1] * flat[1] + flat[2] * flat[2]);
    if (along_len < 1e-4f) {
        return 0;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = flat[i] / along_len * speed;
    }
    return 1;
}

/* Whether he may strafe under this gravity: always under normal gravity; under a surface's gravity
 * (mode 1) only when not standing and not in the Magneboots' own walk, swing or hop. */
static inline int omni_gravity_allows_strafe(int gravity_mode, int state) {
    if (gravity_mode == 0) {
        return 1;
    }
    if (gravity_mode != 1) {
        return 0;
    }
    switch (state) {
        case G1_STATE_IDLE:
        case G1_STATE_MAGNET_WALK:
        case G1_STATE_MAGNET_WRENCH:
        case G1_STATE_MAGNET_HOP:
            return 0;
        default:
            return 1;
    }
}

#endif /* OMNI_MOVE_STRAFE_H */
