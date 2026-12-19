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

/* ---- UYA's other camera values (setting "UYA camera") ---- */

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
