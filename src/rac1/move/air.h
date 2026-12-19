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

/* The states the first game treats as "in a jump" for air steering. */
static inline int omni_jump_state(int state) {
    static const unsigned char jumps[] = {0x07, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
                                          0x11, 0x12, 0x1C, 0x3C, 0x49, 0x4C, 0x5E, 0x69};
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

#endif /* OMNI_MOVE_AIR_H */
