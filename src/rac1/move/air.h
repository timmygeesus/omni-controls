/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: steering in the air the Up Your Arsenal way. Only how fast the stick moves him in
 * a jump changes (hero +0x424, set when a jump starts); jump heights stay the first game's.
 */
#ifndef OMNI_MOVE_AIR_H
#define OMNI_MOVE_AIR_H

#include <math.h>

#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/move/angles.h"

/* The states the first game treats as "in a jump" for air steering. */
static inline int omni_jump_state(int state) {
    static const unsigned char jumps[] = {
        G1_STATE_JUMP, G1_STATE_RUN_JUMP, G1_STATE_PACK_JUMP, G1_STATE_HIGH_JUMP, G1_STATE_UNUSED_JUMP,
        G1_STATE_THRUSTER_HIGH_JUMP, G1_STATE_DOUBLE_JUMP, G1_STATE_HELI_HIGH_JUMP, G1_STATE_PACK_LONG_JUMP,
        G1_STATE_WALL_JUMP, G1_STATE_WATER_JUMP, G1_STATE_LEDGE_JUMP, G1_STATE_SINK_JUMP, G1_STATE_CLANK_JUMP,
        G1_STATE_CLANK_LEDGE_JUMP, G1_STATE_GIANT_CLANK_JUMP, G1_STATE_RESPAWN_JUMP};
    for (unsigned i = 0; i < sizeof jumps; ++i) {
        if (state == jumps[i]) {
            return 1;
        }
    }
    return 0;
}

/* The air steering speed for a jump that has just started. The first game's two defaults (the
 * double jump's, and every other jump's) become UYA's; a jump with its own speed keeps it. */
static inline float omni_air_speed(int state, float now, const omni_tick* t) {
    const float tolerance = 1e-4f * t->ft;
    const int is_default_double = state == G1_STATE_DOUBLE_JUMP
                                  && fabsf(now - G1_DOUBLE_JUMP_AIR_SPEED * t->ft) < tolerance;
    if (is_default_double) {
        return g2_speed(G2_DOUBLE_JUMP_AIR_SPEED, t);
    }
    if (fabsf(now - G1_AIR_STICK_SPEED * t->ft) < tolerance) {
        return g2_speed(G2_AIR_STICK_SPEED, t);
    }
    return now;
}

/* ======== Steering the packs' long jumps (the mod's own: both games hold his way there) ========
 *
 * The stick turns him, and the way he flies with him, up to `limit` to either side of the way he took off. All angles
 * in radians, seconds for time. */
#define OMNI_LONG_JUMP_TURN 2.4434609f    /* how fast he turns at most: 140 degrees a second */
#define OMNI_LONG_JUMP_TURN_EASE 0.12f    /* seconds to that speed, and back to none */
#define OMNI_LONG_JUMP_TURN_NEAR 7.0f     /* near where the stick asks he slows: this many times the rest of it a second */
#define OMNI_LONG_JUMP_PUSH 0.2f          /* a push under this isn't one */

/* How far off his take-off way the stick asks him to be, not wrapped: past straight back it goes on round, so the limit
 * holds him on the side he came round by. `view`, the camera's way off the take-off way; `across`, the stick's way off the
 * camera's. Pushed back, the side is the one it asked last (the camera coming round behind him would otherwise make a
 * stick held back ask for the other side half way); pushed ahead, or thrown over at once, it is the side it points to. */
typedef struct {
    int held;      /* the stick was pushed last tick */
    float across;  /* ...so far off the camera's way */
    float asks;    /* ...and asked for this */
} omni_long_jump_stick;

static inline float omni_long_jump_asks(omni_long_jump_stick* s, float view, float across, float push) {
    const float turn = OMNI_TURN;
    float asks = view + across;

    if (push <= OMNI_LONG_JUMP_PUSH) {
        s->held = 0;
        return 0.0f;
    }
    if (s->held && fabsf(across) > 1.5707963f && fabsf(omni_wrap_angle(across - s->across)) < 1.0471976f) {
        while (asks - s->asks > 0.5f * turn) {
            asks -= turn;
        }
        while (asks - s->asks < -0.5f * turn) {
            asks += turn;
        }
    }
    s->held = 1;
    s->across = across;
    s->asks = asks;
    return asks;
}

/* His turning this tick (radians a second) from last tick's: `off`, how far off his take-off way he is now; `asks`,
 * how far the stick asks (omni_long_jump_asks); `push`, 0 to 1. Let go, he keeps the way he has. */
/* (`top`, his fastest turn, radians a second; `ease`, seconds to reach it, 0 at once. The slowing near where the stick
 * asks keeps its share of the top speed. A step never passes where the stick asks.) */
static inline float omni_long_jump_turn_at(float rate, float off, float asks, float push, float limit, float dt, float top,
                                           float ease) {
    float want = 0.0f;

    if (push > OMNI_LONG_JUMP_PUSH) {
        const float most = top * (push < 1.0f ? push : 1.0f);
        const float all = dt > 0.0f ? 1.0f / dt : 0.0f; /* the rest of the way in this one tick */
        float near = OMNI_LONG_JUMP_TURN_NEAR * top / OMNI_LONG_JUMP_TURN;
        near = near > all ? all : near;
        asks = asks > limit ? limit : asks < -limit ? -limit : asks;
        want = (asks - off) * near;
        want = want > most ? most : want < -most ? -most : want;
    }
    rate = ease > 0.0f ? omni_step_toward(rate, want, top / ease * dt) : want;
    /* Never past the limit (unless he is there already: then not further). */
    if (rate > 0.0f && off + rate * dt > limit) {
        rate = off < limit ? (limit - off) / dt : 0.0f;
    } else if (rate < 0.0f && off + rate * dt < -limit) {
        rate = off > -limit ? (-limit - off) / dt : 0.0f;
    }
    return rate;
}

static inline float omni_long_jump_turn(float rate, float off, float asks, float push, float limit, float dt) {
    return omni_long_jump_turn_at(rate, off, asks, push, limit, dt, OMNI_LONG_JUMP_TURN, OMNI_LONG_JUMP_TURN_EASE);
}

/* How much of the stick is a pull back, 0 to 1 (1.2.715): THE split between steering and braking. `back`, the stick's
 * way off the way he flies, radians, any sign; `within`, how near straight back a pull back begins. 0 outside that,
 * rising evenly to 1 straight back. The brake takes this share of the push and the steering the rest, so straight back
 * only brakes, to the side only steers, and between them one gives way to the other. */
static inline float omni_long_jump_back(float back, float within) {
    const float from = 0.5f * OMNI_TURN - within;
    const float a = fabsf(back);

    if (within <= 0.0f || a <= from) {
        return 0.0f;
    }
    return a >= 0.5f * OMNI_TURN ? 1.0f : (a - from) / within;
}

/* The steering stiffens toward the limit (1.2.710): the share of his turning kept when it takes him further from his
 * take-off way, falling evenly from all of it there to (1 - stiff) of it at the limit. Turning back toward the take-off
 * way keeps all of it. `stiff` 0 to 1; 0, the plain rule. */
static inline float omni_long_jump_stiffens(float rate, float off, float limit, float stiff) {
    float share;

    if (stiff <= 0.0f || limit <= 0.0f || rate * off <= 0.0f) {
        return rate;
    }
    share = fabsf(off) / limit;
    return rate * (1.0f - stiff * (share < 1.0f ? share : 1.0f));
}

/* Is he in a flight that began with the jump out of the water (1 or 0)? `was`: last tick's answer. It lasts through the
 * moves he makes in the air (double jump, glide, wrench, a throw, a hit) and ends in water, on ground, or on anything
 * he holds on to. Standing, running or crouching ends it whatever the air frames say (they clear a tick late). */
static inline int omni_water_flight(int was, int state, int mode, int air_frames) {
    if (state == G1_STATE_WATER_JUMP) {
        return 1;
    }
    if (!was || air_frames <= 0) {
        return 0;
    }
    return mode == G1_MODE_JUMP || mode == G1_MODE_FALL || mode == G1_MODE_LAND || mode == G1_MODE_ATTACK
           || mode == G1_MODE_HURT || mode == G1_MODE_ITEM_RELEASE_WAIT;
}

#endif /* OMNI_MOVE_AIR_H */
