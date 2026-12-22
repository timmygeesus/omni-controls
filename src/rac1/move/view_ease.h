/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: one view easing into another, as pure decisions (no game memory).
 *
 * A view is eased as its place and its angles, never as its rows: rows made of a mixture aren't at right angles, and
 * the port refuses them. Angles are radians: the yaw the way it looks on the flat, the pitch up, the roll its left side
 * raised.
 */
#ifndef OMNI_MOVE_VIEW_EASE_H
#define OMNI_MOVE_VIEW_EASE_H

#include <math.h>

typedef struct omni_view {
    float eye[3];
    double yaw;
    double pitch;
    double roll;
} omni_view;

/* A view from its eye and its rows (forward, left, up). */
static inline omni_view omni_view_of(const float eye[3], const float forward[3], const float left[3]) {
    omni_view v;
    double sy, cy, sp, cp, flat, side, lift;
    int i;

    for (i = 0; i < 3; ++i) {
        v.eye[i] = eye[i];
    }
    flat = sqrt((double)forward[0] * forward[0] + (double)forward[1] * forward[1]);
    v.yaw = atan2(forward[1], forward[0]);
    v.pitch = atan2(forward[2], flat);
    /* How far its left row is turned round the way it looks, from the level one. */
    sy = sin(v.yaw), cy = cos(v.yaw), sp = sin(v.pitch), cp = cos(v.pitch);
    side = -sy * left[0] + cy * left[1];
    lift = -sp * cy * left[0] - sp * sy * left[1] + cp * left[2];
    v.roll = atan2(lift, side);
    return v;
}

/* The rows of a view, exactly at right angles. */
static inline void omni_view_rows(const omni_view* v, float forward[3], float left[3], float up[3]) {
    const double sy = sin(v->yaw), cy = cos(v->yaw), sp = sin(v->pitch), cp = cos(v->pitch);
    const double sr = sin(v->roll), cr = cos(v->roll);
    const double l[3] = {-sy, cy, 0.0}, u[3] = {-sp * cy, -sp * sy, cp};
    int i;

    forward[0] = (float)(cy * cp);
    forward[1] = (float)(sy * cp);
    forward[2] = (float)sp;
    for (i = 0; i < 3; ++i) {
        left[i] = (float)(l[i] * cr + u[i] * sr);
        up[i] = (float)(u[i] * cr - l[i] * sr);
    }
}

/* The angle from `from`, `w` of the way (0..1) to `to`, the short way round. */
static inline double omni_angle_ease(double from, double to, double w) {
    return from + remainder(to - from, 6.283185307179586) * w;
}

static inline omni_view omni_view_ease(const omni_view* from, const omni_view* to, float w) {
    omni_view v;
    int i;

    for (i = 0; i < 3; ++i) {
        v.eye[i] = from->eye[i] + (to->eye[i] - from->eye[i]) * w;
    }
    v.yaw = omni_angle_ease(from->yaw, to->yaw, w);
    v.pitch = omni_angle_ease(from->pitch, to->pitch, w);
    v.roll = omni_angle_ease(from->roll, to->roll, w);
    return v;
}

/* ---- Straight in to a thing seen ahead ----
 * The view `w` of the way (0..1) from `from` into `to`, the view of a thing that was at `at` when it began. The thing stays
 * where it was on the picture all the way: the eye keeps the same way off it, as the view sees it, and only comes
 * nearer. With no turn between the two views that is the straight line; with one, the eye swings round the thing as it
 * turns. No other sideways move. */
static inline omni_view omni_view_into(const omni_view* from, const float at[3], const omni_view* to, float w) {
    omni_view v = omni_view_ease(from, to, w);
    omni_view a = *from, b = v;
    float fa[3], la[3], ua[3], fb[3], lb[3], ub[3];
    float ahead = 0.0f, aside = 0.0f, above = 0.0f;
    int i;

    a.roll = b.roll = 0.0;  /* (a roll turns the picture, not the way there) */
    omni_view_rows(&a, fa, la, ua);
    omni_view_rows(&b, fb, lb, ub);
    for (i = 0; i < 3; ++i) {
        const float d = at[i] - from->eye[i];
        ahead += d * fa[i];
        aside += d * la[i];
        above += d * ua[i];
    }
    for (i = 0; i < 3; ++i) {
        const float thing = at[i] + (to->eye[i] - at[i]) * w;
        v.eye[i] = thing - (ahead * fb[i] + aside * lb[i] + above * ub[i]) * (1.0f - w);
    }
    return v;
}

/* How near `eye` is to his body: to the upright line from his feet, `tall` high. */
static inline float omni_view_near(const float eye[3], const float feet[3], float tall) {
    const float dx = eye[0] - feet[0], dy = eye[1] - feet[1];
    const float up = eye[2] - feet[2];
    const float dz = up < 0.0f ? up : up > tall ? up - tall : 0.0f;

    return sqrtf(dx * dx + dy * dy + dz * dz);
}

#endif /* OMNI_MOVE_VIEW_EASE_H */
