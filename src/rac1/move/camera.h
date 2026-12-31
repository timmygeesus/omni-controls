/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: how fast the right stick turns the Active Camera (Vanilla), and Up Your Arsenal's camera
 * values. The mod never turns the camera itself: each update it adjusts the gain the game is about
 * to use (the game reloads its own gain from its table every update anyway).
 *
 * Speeds are radians a tick at full stick; both games leave them unscaled on PAL.
 */
#ifndef OMNI_MOVE_CAMERA_H
#define OMNI_MOVE_CAMERA_H

#include <math.h>

#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"

/* Whose camera speed to use. Only the first game's and UYA's are offered in the launcher; the other
 * two remain for testing. */
enum {
    OMNI_CAMERA_RAC1 = 0,
    OMNI_CAMERA_RAC2 = 1,
    OMNI_CAMERA_TUNED = 2,   /* every step scaled so the default turns at rac2's fastest */
    OMNI_CAMERA_UYA = 3,
};

/* ---- the three games' speed tables ---- */

/* UYA has a 0-100 slider: speed = p/100 x 0.0567 + 0.0218 (rac3-decomp camera_follow_update). The
 * first game's three options map to the slider at 25, 50 and 75. */
#define UYA_CAMERA_SPEED_PER_OPTION 0.0567232035f
#define UYA_CAMERA_SPEED_BASE 0.021816615f

static inline float omni_uya_camera_speed(int option) {
    if (option < 0 || option > 2) {
        return 0.0f;
    }
    const float slider = (float)(option + 1) * 0.25f;
    return slider * UYA_CAMERA_SPEED_PER_OPTION + UYA_CAMERA_SPEED_BASE;
}

static inline float omni_rac1_camera_speed(int option) {
    static const float table[3] = {G1_CAMERA_SPEED_SLOW, G1_CAMERA_SPEED_MEDIUM, G1_CAMERA_SPEED_FAST};
    return (option >= 0 && option <= 2) ? table[option] : 0.0f;
}

static inline float omni_rac2_camera_speed(int option) {
    static const float table[3] = {G2_CAMERA_SPEED_SLOW, G2_CAMERA_SPEED_MEDIUM, G2_CAMERA_SPEED_FAST};
    return (option >= 0 && option <= 2) ? table[option] : 0.0f;
}

/* ---- this update's gain ---- */

/* `gain` is what the game set for the camera speed option (or another mod's change of it). Each
 * choice scales it rather than replacing it, so another mod's scaling survives. Anything that
 * isn't a sensible gain, or an option the game doesn't have, is passed through. */
static inline float omni_camera_gain(int choice, float gain, int option) {
    const float rac1 = omni_rac1_camera_speed(option);
    if (!isfinite(gain) || gain <= 0.0f || rac1 <= 0.0f) {
        return gain;
    }
    switch (choice) {
        case OMNI_CAMERA_RAC2: {
            const float rac2 = omni_rac2_camera_speed(option);
            /* The slow and medium steps are the same in both games: keep the gain exactly. */
            if (fabsf(rac2 - rac1) <= rac1 * 1e-6f) {
                return gain;
            }
            return gain * (rac2 / rac1);
        }
        case OMNI_CAMERA_UYA:
            return gain * (omni_uya_camera_speed(option) / rac1);
        case OMNI_CAMERA_TUNED:
            return gain * (omni_rac2_camera_speed(2) / omni_rac1_camera_speed(1));
        default:
            return gain;
    }
}

/* Whether the right stick is turning or pitching the camera this tick. x and y already have the
 * game's dead zone; the camera's flags can shut the turn (1) or the pitch (2), and the pitch only
 * reacts past its own dead zone. */
static inline int omni_camera_stick_active(float x, float y, int flags) {
    const int turning = isfinite(x) && x != 0.0f && (flags & 1) == 0;
    const int pitching = isfinite(y) && fabsf(y) > G1_CAMERA_PITCH_DEAD && (flags & 2) == 0;
    return turning || pitching;
}

/* ---- what a level asks of the follow camera, for a camera of the mod's own (1.2.725) ---- */

/* A place of the follow camera: `distance` behind him and `height` over his feet, looking at the point `look` over them,
 * its stick held at `tilt` (radians, + = the camera higher; what the level asks for it, the dead zone still in it). */
typedef struct {
    float distance, height, look, tilt;
} omni_follow_place;

/* How that place differs from the one the follow camera rests at: the way from the point looked at to the eye as a share
 * of the rest's, how much further down it looks (radians), and how much higher the point is. */
typedef struct {
    float length, down, look;
} omni_level_lean;

static inline void omni_follow_view(const omni_follow_place* p, float* length, float* down) {
    const float push = p->tilt / G1_CAMERA_FULL_TILT;
    const float past = fabsf(push) - G1_CAMERA_PITCH_DEAD;
    const float tilt = past > 0.0f ? copysignf(past / (1.0f - G1_CAMERA_PITCH_DEAD), push) * G1_CAMERA_FULL_TILT : 0.0f;
    const float back = p->distance * cosf(tilt);
    const float up = p->height + p->distance * sinf(tilt) - p->look;
    *length = sqrtf(back * back + up * up);
    *down = atan2f(up, back);
}

static inline omni_level_lean omni_level_lean_of(const omni_follow_place* asked) {
    const omni_follow_place rest = {G1_CAMERA_REST_DISTANCE, G1_CAMERA_REST_HEIGHT, G1_CAMERA_REST_LOOK, 0.0f};
    const omni_level_lean none = {1.0f, 0.0f, 0.0f};
    omni_level_lean lean = none;
    float length, down, rest_length, rest_down;
    if (!isfinite(asked->distance) || !isfinite(asked->height) || !isfinite(asked->look) || !isfinite(asked->tilt) ||
        !(asked->distance > 0.5f && asked->distance < 40.0f)) {
        return none;
    }
    omni_follow_view(asked, &length, &down);
    omni_follow_view(&rest, &rest_length, &rest_down);
    lean.length = length / rest_length;
    lean.down = down - rest_down;
    lean.look = asked->look - rest.look;
    return lean;
}

/* ---- under a low ceiling, and watching him fall (1.2.726) ---- */

/* The height to look from under a ceiling, as the follow camera's (follow_camera_springs): `look`, or `gap` under the
 * ceiling where that is lower, or half way between floor and ceiling where they are less than two gaps apart. No floor
 * found: -INFINITY. */
static inline float omni_under_ceiling(float look, float floor, float ceiling, float gap) {
    if (!isfinite(look) || !isfinite(ceiling) || !(ceiling > floor)) {
        return look;
    }
    return fminf(look, ceiling - floor < 2.0f * gap ? 0.5f * (floor + ceiling) : ceiling - gap);
}

/* The way from `eye` to `at` (yaw, pitch; radians), no steeper than `steepest`. Straight over or under it there is no way
 * round: `yaw` as it was. */
typedef struct {
    float yaw, pitch;
} omni_look;

static inline omni_look omni_look_at(const float eye[3], const float at[3], float yaw, float steepest) {
    const float x = at[0] - eye[0], y = at[1] - eye[1], z = at[2] - eye[2];
    const float flat = sqrtf(x * x + y * y);
    omni_look look;
    look.yaw = flat > 0.3f ? atan2f(y, x) : yaw;
    look.pitch = fmaxf(-steepest, fminf(steepest, atan2f(z, flat)));
    return look;
}

/* ---- UYA's other camera values (Camera type Responsive Classic; the setting "UYA camera" until 1.2.533) ---- */

/* rac3-decomp: camera_manual_input (the right stick's springs), the pitch steps, the recentring
 * after a sharp turn (camera_follow_params), and how much the camera trails behind him. */
#define UYA_CAM_INPUT_STIFFNESS 2.0f
#define UYA_CAM_INPUT_DAMPING 4.0f
#define UYA_CAM_PITCH_TRACK_STEP 0.02f
#define UYA_CAM_PITCH_RETURN_STEP 0.01f
#define UYA_CAM_PITCH_ANGLE_STEP 0.0305f
#define UYA_CAM_SLIDE_THRESHOLD 0.3f
#define UYA_CAM_SLIDE_SPRING 0.04f
#define G1_CAM_DRAG 0.75f
#define UYA_CAM_DRAG 0.85f

#endif /* OMNI_MOVE_CAMERA_H */
