/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: angle and number helpers that behave the way both games' own helpers do. Angles
 * are radians kept in (-pi, pi]; a bad value read from memory (NaN, infinity) counts as 0.
 */
#ifndef OMNI_MOVE_ANGLES_H
#define OMNI_MOVE_ANGLES_H

#include <math.h>

#define OMNI_PI 3.14159265358979f
#define OMNI_HALF_PI 1.5707963267949f
/* The same numbers as the code writes them where it turns and converts (floats: one name, one literal). */
#define OMNI_TURN 6.2831853f           /* a full turn, in radians */
#define OMNI_DEG_PER_RAD 57.29578f     /* radians x this = degrees; degrees / this = radians */
#define OMNI_RAD_PER_DEG 0.017453292f  /* degrees x this = radians */

/* An angle brought into (-pi, pi]. */
static inline float omni_wrap_angle(float a) {
    if (!isfinite(a)) {
        return 0.0f;
    }
    a = fmodf(a, 2.0f * OMNI_PI);
    if (a > OMNI_PI) {
        a -= 2.0f * OMNI_PI;
    } else if (a <= -OMNI_PI) {
        a += 2.0f * OMNI_PI;
    }
    return a;
}

/* The signed turn from b to a. */
static inline float omni_angle_sub(float a, float b) {
    return omni_wrap_angle(a - b);
}

/* How far apart two angles are, 0..pi. */
static inline float omni_angle_gap(float a, float b) {
    return fabsf(omni_wrap_angle(a - b));
}

/* v moved toward target by at most step, never overshooting. */
static inline float omni_step_toward(float v, float target, float step) {
    if (v < target) {
        v += step;
        return v > target ? target : v;
    }
    v -= step;
    return v < target ? target : v;
}

/* x kept within lo..hi. */
static inline float omni_clamp(float x, float lo, float hi) {
    if (x < lo) {
        return lo;
    }
    return x > hi ? hi : x;
}

#endif /* OMNI_MOVE_ANGLES_H */
