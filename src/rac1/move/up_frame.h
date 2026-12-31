/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the axes the mod's camera works in, as pure decisions (no game memory).
 *
 * On the Magneboots' metal down is into the metal, so "up", "level" and "how high" are another way there than the
 * world's. Everything the camera works out (its angles, its heights, what it tests for walls) is in these axes, whose z is
 * his up; what comes from the world goes in through omni_up_in, what goes back out through omni_up_out. While they are
 * the world's own (`tilted` 0) both give back the very numbers they were given.
 */
#ifndef OMNI_MOVE_UP_FRAME_H
#define OMNI_MOVE_UP_FRAME_H

#include <math.h>

typedef struct omni_up {
    double axis[3][3]; /* its x, y and z (up), in the world: at right angles, each 1 long */
    int tilted;        /* 0: the world's own */
} omni_up;

static inline double omni_up_dot(const double a[3], const double b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
static inline void omni_up_cross(const double a[3], const double b[3], double out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

/* The world's own axes. */
static inline omni_up omni_up_world(void) {
    const omni_up u = {{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}, 0};
    return u;
}

/* A place or a way of the world's, in its axes, and back. (`out` may be the same three numbers.) */
static inline void omni_up_in(const omni_up* u, const float world[3], float out[3]) {
    const double w[3] = {world[0], world[1], world[2]};
    int i;

    for (i = 0; i < 3; ++i) {
        out[i] = u->tilted ? (float)omni_up_dot(u->axis[i], w) : world[i];
    }
}
static inline void omni_up_out(const omni_up* u, const float in[3], float world[3]) {
    const double v[3] = {in[0], in[1], in[2]};
    int i;

    for (i = 0; i < 3; ++i) {
        world[i] = u->tilted ? (float)(v[0] * u->axis[0][i] + v[1] * u->axis[1][i] + v[2] * u->axis[2][i]) : in[i];
    }
}

/* The way in the world (radians round) of a level way in its axes. */
static inline float omni_up_heading(const omni_up* u, float yaw) {
    const double c = cos(yaw), s = sin(yaw);

    return u->tilted ? (float)atan2(c * u->axis[0][1] + s * u->axis[1][1], c * u->axis[0][0] + s * u->axis[1][0]) : yaw;
}

/* The turn that takes its up to `up`: the line turned about, as long as the angle (radians), in the world. The other way up
 * (within about 11 degrees of it) every way over is as short: about `over` then, the way the view looks, so the picture
 * rolls over and he is still looking where he was, not behind him. */
static inline void omni_up_off(const omni_up* u, const float up[3], const float over[3], float off[3]) {
    const double* z = u->axis[2];
    const double length = sqrt((double)up[0] * up[0] + (double)up[1] * up[1] + (double)up[2] * up[2]);
    double to[3], about[3], along, angle, size;
    int i;

    off[0] = off[1] = off[2] = 0.0f;
    if (!(length > 1e-3) || !isfinite(length)) {
        return;
    }
    for (i = 0; i < 3; ++i) {
        to[i] = up[i] / length;
    }
    omni_up_cross(z, to, about);
    along = omni_up_dot(z, to);
    size = sqrt(omni_up_dot(about, about));
    angle = atan2(size, along);
    if (along < -0.98) {
        const double way[3] = {over[0], over[1], over[2]};
        const double in = omni_up_dot(way, z);
        double line[3], reach;

        for (i = 0; i < 3; ++i) {
            line[i] = way[i] - z[i] * in;
        }
        reach = sqrt(omni_up_dot(line, line));
        if (reach > 1e-3) {
            angle = atan2(omni_up_dot(line, about) / reach, along);
            for (i = 0; i < 3; ++i) {
                off[i] = (float)(line[i] / reach * angle);
            }
            return;
        }
    }
    for (i = 0; i < 3 && size > 1e-9; ++i) {
        off[i] = (float)(about[i] / size * angle);
    }
}

/* Turned by `turn` (as omni_up_off gives it). Never round its own up: the picture tilts, it doesn't spin. */
static inline void omni_up_turn(omni_up* u, const float turn[3]) {
    double t[3], angle, c, s, x;
    int i, n;

    x = turn[0] * u->axis[2][0] + turn[1] * u->axis[2][1] + turn[2] * u->axis[2][2];
    for (i = 0; i < 3; ++i) {
        t[i] = turn[i] - u->axis[2][i] * x;
    }
    angle = sqrt(omni_up_dot(t, t));
    u->tilted = 1;
    if (!(angle > 1e-9) || !isfinite(angle)) {
        return;
    }
    c = cos(angle), s = sin(angle);
    for (i = 0; i < 3; ++i) {
        t[i] /= angle;
    }
    for (n = 0; n < 3; ++n) {
        double* a = u->axis[n];
        double side[3];
        const double in = omni_up_dot(t, a) * (1.0 - c);

        omni_up_cross(t, a, side);
        for (i = 0; i < 3; ++i) {
            a[i] = a[i] * c + side[i] * s + t[i] * in;
        }
    }
    /* Exactly at right angles again, however many turns there have been. */
    x = sqrt(omni_up_dot(u->axis[2], u->axis[2]));
    for (i = 0; i < 3; ++i) {
        u->axis[2][i] /= x;
    }
    x = omni_up_dot(u->axis[0], u->axis[2]);
    for (i = 0; i < 3; ++i) {
        u->axis[0][i] -= u->axis[2][i] * x;
    }
    x = sqrt(omni_up_dot(u->axis[0], u->axis[0]));
    for (i = 0; i < 3; ++i) {
        u->axis[0][i] /= x;
    }
    omni_up_cross(u->axis[2], u->axis[0], u->axis[1]);
}

/* Its up the world's again (or as good as): the world's own axes from here. Gives what to add to a level way in it, for the
 * same way in the world's: walking over walls and back, it can have come some way round. */
static inline float omni_up_level(omni_up* u) {
    const float round = omni_up_heading(u, 0.0f);

    *u = omni_up_world();
    return round;
}

#endif /* OMNI_MOVE_UP_FRAME_H */
