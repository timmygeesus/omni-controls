/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Up Your Arsenal's jumps, apart from game memory. rac3-decomp is the PAL release, so its numbers
 * are per 50 Hz tick; here they are per second (speeds times 50, accelerations times 2500) or in
 * 60 Hz ticks, and the helpers convert them to this tick as rac1 scales its own.
 *
 * hero_change_state's jump case (src/levels/04_marcadia/L04_0050CB28.c, from line 550) fills the
 * jump block, which hero_jump_vertical (src/levels/shared/L01_004EF3A8.c, func_L01_004F1638) reads
 * as rac1's hero_integrate_velocity does: the height grows from its start to the held height while
 * X is held, the push up is sqrt(2 * height * gravity), and nothing lifts him before the takeoff
 * tick. Against rac1's (HeroEnterMoveState, rac1-decomp hero_vehicle_and_collision.c):
 *   - gravity 29.7 u/s^2, the fall's cap 50 u/s, the air's speed steps 20 and 11: the same;
 *   - the jump (7): from 1.42 to 2.7 (rac1 1.47 to 2.62) over 14 PAL ticks (rac1 15 at 60 Hz);
 *   - the running jump (9): from 1.42 to 2.7 (rac1 1.0 to 2.7), so a tap goes as high as a jump;
 *   - both leave the ground on their 2nd tick (takeoff 1; rac1 waits 5 ticks at 60 Hz, 6 at 50);
 *   - the double jump pushes up to 8.75 u/s (0.14 * 1.25 a PAL tick), rac1's push with the
 *     Heli-Pack (7 u/s without), cut to 0.47 / 0.7 more than 2.8 / 2.2 units above the takeoff
 *     (rac1 without the pack: 0.45 / 0.7 past 2.1 / 1.7), at 150 u/s^2 as rac1.
 */
#ifndef G1_UYA_MOVEMENT_UYA_H
#define G1_UYA_MOVEMENT_UYA_H

#include <math.h>
#include "rac1/data/rac2_numbers.h"

/* The jump and the running jump: start and held heights, the ticks the height grows over (60 Hz;
 * 14 PAL ticks), and the takeoff tick. */
#define UYA_JUMP_HEIGHT 1.42f
#define UYA_JUMP_HEIGHT_HELD 2.7f
#define UYA_JUMP_RAMP_TICKS 17
#define UYA_JUMP_TAKEOFF 1

/* The strafe flip (state 0xB), from hero_change_state's flip case (src/levels/shared/
 * L01_004FE668.c, from line 2019) and hero_update_state's (L01_004EF3A8.c, from line 1189):
 *   - it leaves the ground on its 2nd tick (takeoff 1; Going Commando and rac1 wait 5);
 *   - while strafing he turns to the camera with the strafe's own turn (hero_strafe_turn), where
 *     Going Commando and rac1 turn him to the takeoff yaw;
 *   - from its 12th PAL tick (14 at 60 Hz), under normal gravity and less than 3 units above the
 *     ground, a floor test 0.57 and 5.5 units ahead along his motion, from 2 above to 3 below the
 *     ground he took off from: with neither finding floor the drift is 0 that tick, so he comes
 *     down on the ledge instead of flipping off it. Going Commando has no such test. */
#define UYA_FLIP_TAKEOFF 1
#define UYA_FLIP_LEDGE_TICKS 14
#define UYA_FLIP_LEDGE_HEIGHT 3.0f
#define UYA_FLIP_LEDGE_NEAR 0.57f
#define UYA_FLIP_LEDGE_FAR 5.5f
#define UYA_FLIP_LEDGE_UP 2.0f
#define UYA_FLIP_LEDGE_DOWN 3.0f

/* Returns whether the flip's ledge test runs this tick: `timer` ticks into the flip, `height`
 * above the ground, under normal gravity (`normal_gravity`). */
static inline int uya_flip_ledge_test_on(int timer, float height, int normal_gravity,
                                         const omni_tick* t) {
    return normal_gravity && height < UYA_FLIP_LEDGE_HEIGHT
           && timer >= omni_g2_ticks(UYA_FLIP_LEDGE_TICKS, t);
}

/* Fills the ledge test's line `ahead` units along (dx, dy) from (x, y): from 2 above to 3 below
 * the ground's height `ground_z`. A direction of no length tests under him. */
static inline void uya_flip_ledge_line(float x, float y, float dx, float dy, float ground_z,
                                       float ahead, float from[3], float to[3]) {
    const float len = sqrtf(dx * dx + dy * dy);
    const float k = len > 0.0f ? ahead / len : 0.0f;

    from[0] = to[0] = x + dx * k;
    from[1] = to[1] = y + dy * k;
    from[2] = ground_z + UYA_FLIP_LEDGE_UP;
    to[2] = ground_z - UYA_FLIP_LEDGE_DOWN;
}

/* The run animation's rate in the run band (state.step 1): UYA's hero_walk_anim
 * (src/levels/shared/L01_005063E8.c, func_L01_005063E8) plays it at the speed per tick times 13
 * (10.833333 per PAL tick, the same per unit a second), rac1's update_hero_animation_for_movement_speed
 * at 14; both between 0.6 and 2.2. The walk band's (157) is the same in both. */
#define UYA_RUN_ANIM_RATE 13.0f
#define G1_RUN_ANIM_RATE 14.0f
#define RUN_ANIM_MIN 0.6f
#define RUN_ANIM_MAX 2.2f

/* Returns `speed * rate` between the run band's limits. */
static inline float uya_run_anim_clamp(float speed, float rate) {
    const float a = speed * rate;
    return a < RUN_ANIM_MIN ? RUN_ANIM_MIN : (a > RUN_ANIM_MAX ? RUN_ANIM_MAX : a);
}

/* Returns the run band's animation speed for ground speed `speed` (per tick, as rac1 scales it):
 * UYA's, when `anim` is rac1's own for that speed; otherwise `anim` as it is, set by something
 * else. */
static inline float uya_run_anim_speed(float anim, float speed) {
    const float rac1 = uya_run_anim_clamp(speed, G1_RUN_ANIM_RATE);
    const float d = anim - rac1;

    if (d > 1e-4f || d < -1e-4f) {
        return anim;
    }
    return uya_run_anim_clamp(speed, UYA_RUN_ANIM_RATE);
}

/* rac1's hold window: hero_integrate_velocity grows the height only while state_timer <=
 * scale_ticks(15), whatever the ramp. */
#define G1_JUMP_HOLD_TICKS 15

/* The double jump's push in u/s: UYA's, and rac1's without the Heli-Pack. */
#define UYA_DOUBLE_JUMP_PUSH 8.75f
#define G1_DOUBLE_JUMP_PUSH 7.0f
/* The rate both push at, u/s^2, and rac1's window for it (scale_ticks(8)). */
#define G1_DOUBLE_JUMP_PUSH_ACCEL 150.0f
#define G1_DOUBLE_JUMP_PUSH_TICKS 8

/* A jump's entry values. */
typedef struct uya_jump {
    float height;      /* unk430 and jump_height_start */
    float height_held; /* unk48C */
    int ramp;          /* unk498, in this tick's ticks */
    int takeoff;       /* takeoff_frame */
} uya_jump;

/* Returns whether `state` gets UYA's entry values: the jump and the running jump. */
static inline int uya_has_jump(int state) {
    return state == 0x7 || state == 0x9;
}

/* Returns UYA's entry values for the jump and the running jump, at this tick. The ramp is kept
 * within rac1's hold window, so a held X still reaches the full height. */
static inline uya_jump uya_jump_values(const omni_tick* t) {
    uya_jump j;
    int window = omni_g1_ticks(G1_JUMP_HOLD_TICKS, t);

    j.height = UYA_JUMP_HEIGHT;
    j.height_held = UYA_JUMP_HEIGHT_HELD;
    j.ramp = omni_g2_ticks(UYA_JUMP_RAMP_TICKS, t);
    // The ramp ends within the window, at least a tick long.
    if (j.ramp > window) {
        j.ramp = window;
    }
    if (j.ramp < 1) {
        j.ramp = 1;
    }
    j.takeoff = UYA_JUMP_TAKEOFF;
    return j;
}

/* rac1's ApproachValue: `v` moves toward `target` by at most `step`. */
static inline float uya_approach(float v, float target, float step) {
    if (v < target) {
        return v + step < target ? v + step : target;
    }
    return v - step > target ? v - step : target;
}

/* The double jump's push target in this tick's units: `push` u/s, cut by the height above the
 * takeoff `d` past `far` and `mid`. */
static inline float uya_push_target(float push, float d, float far, float far_cut, float mid,
                                    float mid_cut, const omni_tick* t) {
    float s = push * t->ft;

    if (d > far) {
        s *= far_cut;
    } else if (d > mid) {
        s *= mid_cut;
    }
    return s;
}

/* The double jump: given his upward speed `vz` before rac1's push and his height `d` above the
 * takeoff, returns what to add to the speed rac1's push left, so it is UYA's push instead. rac1
 * only raises the speed toward its target, never lowers it, and so does UYA. */
static inline float uya_double_jump_extra(float vz, float d, const omni_tick* t) {
    const float step = G1_DOUBLE_JUMP_PUSH_ACCEL * t->ft2;
    const float rac1 = uya_push_target(G1_DOUBLE_JUMP_PUSH, d, 2.1f, 0.45f, 1.7f, 0.7f, t);
    const float uya = uya_push_target(UYA_DOUBLE_JUMP_PUSH, d, 2.8f, 0.47f, 2.2f, 0.7f, t);
    const float after_rac1 = vz < rac1 ? uya_approach(vz, rac1, step) : vz;
    const float after_uya = vz < uya ? uya_approach(vz, uya, step) : vz;

    return after_uya - after_rac1;
}

/* ---- The hyper-strike (the jump attack, state 0x14) ----
 *
 * Its rise and fall are the same in both games (hero_update_state case 0x14 against rac1's
 * hero_update_movement): up toward 7.7 u/s (0.5 of it more than 2.25 units up, 0.7 more than 1.8)
 * at 150 u/s^2 while the state is under 9 ticks old, then held, then from its 15th tick down at
 * 130 u/s^2 to at most 37 u/s. Only the counting of those ticks at 50 Hz differs: rac1 lengthens
 * them with scale_ticks (11 and 14 become 17), Up Your Arsenal's PAL release shortens them as
 * rac2's does (7 and 12), so on PAL its rise is shorter and it comes down sooner. */
#define UYA_SLAM_RISE 7.7f
#define UYA_SLAM_RISE_ACCEL 150.0f
#define UYA_SLAM_RISE_TICKS 9
#define UYA_SLAM_FALL_TICKS 14
#define UYA_SLAM_FALL_ACCEL 130.0f
#define UYA_SLAM_FALL_CAP 37.0f

/* One tick of the hyper-strike's upward speed from `vz`, with the rise until `rise_ticks` and the
 * fall after `fall_ticks`, at the state's tick `timer` and `ground` units above the ground. */
static inline float uya_slam_vz(float vz, int timer, float ground, int rise_ticks, int fall_ticks,
                                const omni_tick* t) {
    float rise = UYA_SLAM_RISE * t->ft;

    if (ground > 2.25f) {
        rise *= 0.5f;
    } else if (ground > 1.8f) {
        rise *= 0.7f;
    }
    if (timer < rise_ticks) {
        return uya_approach(vz, rise, UYA_SLAM_RISE_ACCEL * t->ft2);
    }
    if (timer > fall_ticks) {
        vz -= UYA_SLAM_FALL_ACCEL * t->ft2;
        return vz < -UYA_SLAM_FALL_CAP * t->ft ? -UYA_SLAM_FALL_CAP * t->ft : vz;
    }
    return vz;
}

/* Returns what to add to the upward speed rac1's hyper-strike left this tick, so that it follows
 * Up Your Arsenal's tick counts. Nothing at 60 Hz, where both count 9 and 14: OpenRAC plays
 * both discs at 60 Hz, so this only acts on a game running at 50. */
static inline float uya_slam_extra(float vz, int timer, float ground, const omni_tick* t) {
    const float rac1 = uya_slam_vz(vz, timer, ground, omni_g1_ticks(UYA_SLAM_RISE_TICKS, t),
                                   omni_g1_ticks(UYA_SLAM_FALL_TICKS, t), t);
    const float uya = uya_slam_vz(vz, timer, ground, omni_g2_ticks(UYA_SLAM_RISE_TICKS, t),
                                  omni_g2_ticks(UYA_SLAM_FALL_TICKS, t), t);
    return uya - rac1;
}

#endif /* G1_UYA_MOVEMENT_UYA_H */
