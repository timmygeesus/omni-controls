/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: running on foot the Up Your Arsenal way (its run is Going Commando's), as pure
 * decisions. game.cpp reads the hero into an omni_run_view, asks these functions, and writes the
 * answers back. Nothing here touches game memory.
 *
 * One tick of the run, in the order the game does it:
 *   remember  - update the two run flags from last tick's heading error (omni_run_remember)
 *   spring    - pick the turn spring (omni_run_spring) and whether he may speed up (omni_run_share)
 *   speed     - pick the speed target and steps (omni_run_speed)
 * Then the game moves him along the stick while "along" is set, otherwise along his facing.
 */
#ifndef OMNI_MOVE_RUN_H
#define OMNI_MOVE_RUN_H

#include <math.h>

#include "rac1/move/angles.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"

/* What the run needs to know about him this tick. */
typedef struct omni_run_view {
    float stick;          /* how far the stick is pushed, 0..1 */
    float heading_error;  /* where the stick points minus where he faces, signed radians */
    float ground_speed;   /* his speed over the ground, this tick's units */
    int step;             /* the run's step; 1 is the "run band" */
    int wading;           /* running through water */
    int turn_held;        /* an item's animation holds his turn */
    int firing;           /* a hold-to-fire weapon is firing */
    float stick_flick;    /* how far the stick swung over the last few polls, radians */
    int strafing;         /* the mod's strafe is on */
} omni_run_view;

/* The two flags the run carries from tick to tick. */
typedef struct omni_run_memory {
    int along;          /* move the way the stick points, not the way he faces */
    int turning_round;  /* a sharp turnaround is under way */
} omni_run_memory;

/* A turn spring for the game's turn function, in this tick's units. */
typedef struct omni_spring {
    float accel;
    float damp;
    float limit;
} omni_spring;

/* A speed target with its speed-up and slow-down steps, in this tick's units. */
typedef struct omni_speed_step {
    float target;
    float up;
    float down;
} omni_speed_step;

/* ---- remember ---- */

static inline void omni_run_remember(omni_run_memory* m, const omni_run_view* v, const omni_tick* t) {
    const float off = fabsf(v->heading_error);
    const int full_stick = v->stick == 1.0f;

    if (!v->strafing) {
        /* Slow enough: go where the stick points; far enough off with a full stick: turn round. */
        if (v->ground_speed < g2_speed(G2_ALONG_SPEED, t)) {
            m->along = 1;
            if (off > G2_TURNAROUND_SLOW_ANGLE && full_stick) {
                m->turning_round = 1;
            }
        }
        /* A quick flick of a full stick well away turns him round at any speed. */
        if (v->stick_flick > G2_TURNAROUND_FLICK_ANGLE && off > G2_TURNAROUND_FLICK_ERROR && full_stick) {
            m->turning_round = 1;
            m->along = 1;
        }
        /* Nearly facing the stick again: back to running the way he faces. */
        if (off < G2_ALONG_CLEAR) {
            m->along = 0;
        }
    }

    /* The turnaround finishes once he nearly faces the stick. */
    if (m->turning_round && off < G2_TURNAROUND_CLEAR) {
        m->turning_round = 0;
    }
}

/* ---- spring ---- */

/* The run band: running freely, nothing holding the turn. It has its own spring and always speeds
 * up. */
static inline int omni_in_run_band(const omni_run_view* v, const omni_run_memory* m) {
    return v->step == 1 && !m->turning_round && !v->turn_held;
}

static inline omni_spring omni_spring_scaled(float accel, float damp, float limit, const omni_tick* t) {
    omni_spring s;
    s.accel = g2_spring(accel, t);
    s.damp = g2_spring(damp, t);
    s.limit = g2_turn_limit(limit, t);
    return s;
}

static inline omni_spring omni_run_spring(const omni_run_view* v, const omni_run_memory* m, const omni_tick* t) {
    const float stick = v->stick;
    float accel, damp = G2_WALK_TURN_DAMP, limit;

    if (omni_in_run_band(v, m)) {
        return omni_spring_scaled(G2_RUNBAND_TURN_ACCEL, G2_RUNBAND_TURN_DAMP, G2_RUNBAND_TURN_LIMIT, t);
    }

    /* Walking: the spring firms up with the stick. */
    if (stick == 1.0f) {
        accel = G2_WALK_TURN_ACCEL_MAX;
        limit = G2_WALK_TURN_LIMIT_MAX;
    } else {
        accel = omni_clamp(stick * G2_WALK_TURN_ACCEL_PER_STICK, G2_WALK_TURN_ACCEL_MIN, G2_WALK_TURN_ACCEL_MAX);
        limit = omni_clamp(stick * G2_WALK_TURN_LIMIT_PER_STICK, G2_WALK_TURN_LIMIT_MIN, G2_WALK_TURN_LIMIT_MAX);
    }

    if (m->turning_round) {
        accel = G2_TURNAROUND_TURN_ACCEL;
        limit = G2_TURNAROUND_TURN_LIMIT;
    } else if (v->firing) {
        /* Firing turns slower: a fixed spring at an almost full stick, else one that grows with it. */
        if (stick > G2_FIRING_FULL_STICK) {
            accel = G2_FIRING_ACCEL;
            damp = G2_FIRING_DAMP;
            limit = G2_FIRING_LIMIT;
        } else {
            accel = stick * G2_FIRING_ACCEL_PER_STICK;
            damp = G2_FIRING_DAMP_SLOW;
            limit = stick * G2_FIRING_LIMIT_PER_STICK;
        }
    }

    return omni_spring_scaled(accel, damp, limit, t);
}

/* Whether he may speed up this tick (1) or not (0): not while well off the stick's way with a light
 * stick or a held turn, unless in the run band or turning round with a held turn. */
static inline float omni_run_share(const omni_run_view* v, const omni_run_memory* m) {
    if (omni_in_run_band(v, m)) {
        return 1.0f;
    }
    const int hesitant = v->stick < G2_K_STICK || (v->turn_held && !m->turning_round);
    return (hesitant && fabsf(v->heading_error) > G2_K_ANGLE) ? 0.0f : 1.0f;
}

/* ---- speed ---- */

static inline omni_speed_step omni_run_speed(const omni_run_view* v, const omni_run_memory* m, float share,
                                             const omni_tick* t) {
    const float off = fabsf(v->heading_error);
    omni_speed_step s;

    s.target = 0.0f;
    if (v->stick >= G2_STICK_RELEASE) {
        s.target = G2_RUN_SPEED * v->stick * t->ft;
        if (v->wading) {
            s.target *= G2_WADING_SCALE;
            const float floor_speed = g2_speed(G2_WADING_MIN, t);
            if (s.target < floor_speed) {
                s.target = floor_speed;
            }
        }
    }
    s.up = share * g2_accel(G2_RUN_ACCEL, t);
    s.down = g2_accel(G2_RUN_BRAKE, t);

    if (m->turning_round) {
        /* The further off he faces, the lower the speed allowed, then scaled by the signed error. */
        float cap = g2_speed(G2_TURNAROUND_CAP, t) - off * g2_speed(G2_TURNAROUND_CAP_SLOPE, t);
        if (cap < 0.0f) {
            cap = 0.0f;
        }
        if (cap < s.target) {
            s.target = cap;
        }
        s.target *= omni_clamp(G2_TURNAROUND_SCALE_BASE - v->heading_error, 0.2f, 1.0f);
        s.down = g2_accel(G2_TURNAROUND_BRAKE, t);
    }

    /* A light stick well off the way slows him in proportion. */
    if (v->stick < G2_SLOW_STICK && off > G2_SLOW_ANGLE) {
        const float keep = 1.0f - off * G2_SLOW_FACTOR;
        s.target *= keep < 0.0f ? 0.0f : keep;
    }
    return s;
}

/* ---- braking and leaving the run ---- */

/* The slow-down step the first game itself asks for in its run (its turnaround doubles it). Anything
 * larger that arrives was scaled by another mod. */
static inline float omni_rac1_run_brake(int rac1_turning_round, const omni_tick* t) {
    return (rac1_turning_round ? G1_TURNAROUND_BRAKE : G1_RUN_BRAKE) * t->ft2;
}

/* States that brake to a stand the way idle does. */
static inline int omni_braking_state(int state) {
    switch (state) {
        case G1_STATE_IDLE:
        case G1_STATE_LOOK:
        case G1_STATE_ITEM_BUTTON_RELEASE_WAIT:
        case 0x1D:
        case G1_STATE_LOOK_RELEASE_WAIT:
        case 0x1F:
        case 0x70:
        case 0x71:
        case 0x72:
            return 1;
        default:
            return 0;
    }
}

/* How much harder UYA brakes than the first game in a state, as a factor on the slow-down step
 * (rac2's numbers are per tick squared: x3600 makes them per second squared). 1 where both agree. */
static inline float omni_brake_factor(int state, int on_ice) {
    if (state == G1_STATE_STOP) {
        return G2_STOP_BRAKE * 3600.0f / G1_STOP_BRAKE;
    }
    if (state == G1_STATE_CROUCH) {
        return on_ice ? 1.0f : G2_CROUCH_BRAKE * 3600.0f / G1_CROUCH_BRAKE;
    }
    if (omni_braking_state(state)) {
        return G2_IDLE_BRAKE * 3600.0f / G1_IDLE_BRAKE;
    }
    return 1.0f;
}

/* Whether he should drop out of the run to a stand: the stick is nearly let go and, if strafing,
 * he already faces the camera's way. */
static inline int omni_run_should_stop(float stick, int strafing, float off_camera) {
    if (stick >= G2_EXIT_STICK) {
        return 0;
    }
    return !strafing || off_camera < G2_EXIT_TURNED;
}

/* The speed his momentum is cut to when the run ends. */
static inline float omni_stop_speed_cap(const omni_tick* t) {
    return g2_speed(G2_EXIT_CLAMP, t);
}

/* Whether X while running gives the running jump (an almost full stick, not strafing). */
static inline int omni_running_jump(float stick, int strafing) {
    return stick > G2_RUN_JUMP_STICK && !strafing;
}

#endif /* OMNI_MOVE_RUN_H */
