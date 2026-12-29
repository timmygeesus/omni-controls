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
 *     (rac1 without the pack: 0.45 / 0.7 past 2.1 / 1.7), at 150 u/s^2 as rac1, for 7 PAL ticks
 *     (rac1 10 at 50 Hz; both 8 at 60). With something 1.0-2.7 units over his head UYA cuts to
 *     0.45 / 0.7 past 2.1 / 1.7. rac1 with the pack (L00 0x2147F4-0x21496C, read on the disc,
 *     2026-12-20): 8.75 cut past 2.7 / 2.1, no ceiling test.
 */
#ifndef OMNI_RAC1_UYA_H
#define OMNI_RAC1_UYA_H

#include <math.h>
#include "rac1/data/rac1_numbers.h"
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
/* Jump, then the crouch's button, is the pack's long jump while the jump is under this many frames old (rac1: 7). */
#define UYA_JUMP_CROUCH_TICKS 3
/* The jump out of a landing is taken while he has been off the ground under this many frames (rac1: 4 ticks). */
#define UYA_LAND_JUMP_AIR_TICKS 8
/* A flip begun while strafing with the stick over this gets the strafe flip's drift (UYA's state entry). */
#define UYA_FLIP_DRIFT_STICK 0.3f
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
/* The rate both push at, u/s^2, and the windows for it: rac1's scale_ticks(8) (10 ticks at 50 Hz),
 * UYA's 8 at 60 Hz (src/us/levels/func_L01_004ED860.c) and 7 on PAL (L01_004EF3A8.c, `timer < 7`). */
#define G1_DOUBLE_JUMP_PUSH_ACCEL 150.0f
#define G1_DOUBLE_JUMP_PUSH_TICKS 8
#define UYA_DOUBLE_JUMP_PUSH_TICKS 8

/* A jump's entry values. */
typedef struct uya_jump {
    float height;      /* unk430 and jump_height_start */
    float height_held; /* unk48C */
    int ramp;          /* unk498, in this tick's ticks */
    int takeoff;       /* takeoff_frame */
} uya_jump;

/* Returns whether `state` gets UYA's entry values: the jump and the running jump. */
static inline int uya_has_jump(int state) {
    return state == G1_STATE_JUMP || state == G1_STATE_RUN_JUMP;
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

/* rac1's push target: 7 u/s cut past 2.1 / 1.7 above the takeoff; with the pack (`full`) 8.75 cut past
 * 2.7 / 2.1. */
static inline float uya_rac1_push_target(float d, int full, const omni_tick* t) {
    if (full) {
        return uya_push_target(UYA_DOUBLE_JUMP_PUSH, d, 2.7f, 0.47f, 2.1f, 0.7f, t);
    }
    return uya_push_target(G1_DOUBLE_JUMP_PUSH, d, 2.1f, 0.45f, 1.7f, 0.7f, t);
}

/* UYA's: 8.75 u/s cut past 2.8 / 2.2; under a ceiling (`ceiling`) past 2.1 / 1.7. */
static inline float uya_uya_push_target(float d, int ceiling, const omni_tick* t) {
    if (ceiling) {
        return uya_push_target(UYA_DOUBLE_JUMP_PUSH, d, 2.1f, 0.45f, 1.7f, 0.7f, t);
    }
    return uya_push_target(UYA_DOUBLE_JUMP_PUSH, d, 2.8f, 0.47f, 2.2f, 0.7f, t);
}

/* The double jump: given his upward speed `vz` before rac1's push and his height `d` above the
 * takeoff, returns what to add to the speed rac1's push left, so it is UYA's push instead. `full`:
 * rac1 pushes with the pack; `ceiling`: something is over his head (UYA's line test); `late`: past
 * UYA's window, where rac1 still pushes (only at 50 Hz) and UYA no longer. rac1 only raises the speed
 * toward its target, never lowers it, and so does UYA. */
/* The same for any push wanted (1.2.550: Higher jumps and Responsive movement's parts apart): `uya`, UYA's push
 * (Higher jumps), else rac1's own; `ceiling`, something is over his head and the cut comes at UYA's ceiling
 * heights (2.1 / 1.7: rac1's push keeps its strength, only the pack's cut comes lower); `late`, past UYA's window
 * (0.13 s on every disc; rac1's lasts 0.2 s on PAL at 50 Hz): rac1's push taken away. */
static inline float omni_double_jump_change(float vz, float d, int full, int uya, int ceiling, int late,
                                            const omni_tick* t) {
    const float step = G1_DOUBLE_JUMP_PUSH_ACCEL * t->ft2;
    const float rac1 = uya_rac1_push_target(d, full, t);
    const float after_rac1 = vz < rac1 ? uya_approach(vz, rac1, step) : vz;
    float after = vz;

    if (!late) {
        float want = rac1;
        if (uya) {
            want = uya_uya_push_target(d, ceiling, t);
        } else if (ceiling) {
            want = uya_push_target(full ? UYA_DOUBLE_JUMP_PUSH : G1_DOUBLE_JUMP_PUSH, d, 2.1f, 0.45f, 1.7f, 0.7f, t);
        }
        after = vz < want ? uya_approach(vz, want, step) : vz;
    }
    return after - after_rac1;
}
static inline float uya_double_jump_change(float vz, float d, int full, int ceiling, int late,
                                           const omni_tick* t) {
    return omni_double_jump_change(vz, d, full, 1, ceiling, late, t);
}

/* The same without the pack, with nothing overhead, in UYA's window. */
static inline float uya_double_jump_extra(float vz, float d, const omni_tick* t) {
    return uya_double_jump_change(vz, d, 0, 0, 0, t);
}

/* UYA's ceiling test: a line straight up from 1.0 to 2.7 units over his position. */
#define UYA_CEILING_FROM 1.0f
#define UYA_CEILING_TO 2.7f

/* ---- Jumping just after running off an edge ----
 *
 * UYA's walk transitions (rac3-decomp src/us/levels/func_L01_00503B68.c, from line 800; PAL
 * L01_00507AF8.c): once he has been off the ground 7 ticks (60 Hz; 6 PAL) and is more than 1.35
 * units up, he falls; until then X still jumps while he has been off it under 8 ticks (7 PAL), or
 * while he is under 0.5 units up. rac1's run transitions (L00 0x22BC6C-0x22BD28): the fall from
 * scale_ticks(5) ticks, X only up to scale_ticks(4). */
#define UYA_EDGE_FALL_TICKS 7
#define UYA_EDGE_JUMP_TICKS 8
#define UYA_EDGE_FALL_HEIGHT 1.35f
#define UYA_EDGE_JUMP_LOW 0.5f

/* What rac1's run transitions should read as his ticks off the ground (`air`, `height` units up) so
 * they follow UYA's: rac1's last jumping tick while UYA still lets him jump and hasn't made him fall;
 * otherwise `air`. */
static inline int uya_edge_air_ticks(int air, float height, const omni_tick* t) {
    const int rac1_last = omni_g1_ticks(G1_RUN_JUMP_AIR_TICKS, t);
    int falls, jumps;

    if (air <= rac1_last) {
        return air;
    }
    falls = air >= omni_g2_ticks(UYA_EDGE_FALL_TICKS, t) && height > UYA_EDGE_FALL_HEIGHT;
    jumps = air < omni_g2_ticks(UYA_EDGE_JUMP_TICKS, t) || height < UYA_EDGE_JUMP_LOW;
    return (!falls && jumps) ? rac1_last : air;
}

/* ---- The jump out of the water (state 0x12) ----
 *
 * UYA's water moves (rac3-decomp, L01: L01_004F5E98.c cases 0x32-0x36, L01_004FE668.c, func_L01_00507AF8.c) are
 * rac1's number for number: swimming on the surface and under it, diving, the pack's dash, the turning, getting in
 * and coming up. The jump out of the water isn't:
 *   - rac1's rises along a fixed curve in water 1.25 deep or more (hero +0x41C, 35 ticks), and waits 15 ticks before
 *     a jump of 1.95 to 1.98 in shallower water; no double jump and no glide out of it;
 *   - UYA's is a jump of 1.95 to 1.98 in any depth, over 10 ticks, leaving the water after 5 (8 and 4 on PAL), his
 *     upward speed starting from 0; it double jumps and glides as his other jumps do (transitions: US
 *     func_L01_00503B68.c, PAL func_L01_00507AF8.c, the same tick counts on both). */
#define UYA_WATER_JUMP_HEIGHT 1.95f
#define UYA_WATER_JUMP_HEIGHT_HELD 1.98f
#define UYA_WATER_JUMP_RAMP_TICKS 10
#define UYA_WATER_JUMP_TAKEOFF_TICKS 5

static inline uya_jump uya_water_jump_values(const omni_tick* t) {
    uya_jump j;

    j.height = UYA_WATER_JUMP_HEIGHT;
    j.height_held = UYA_WATER_JUMP_HEIGHT_HELD;
    j.ramp = omni_g2_ticks(UYA_WATER_JUMP_RAMP_TICKS, t);
    j.takeoff = omni_g2_ticks(UYA_WATER_JUMP_TAKEOFF_TICKS, t);
    return j;
}

/* In a jump, how many polls back a jump press still asks for the double jump or the glide (both games): since a
 * little after the jump began, 2 to 30. */
static inline int uya_air_press_polls(int timer) {
    const int n = timer - 4;
    return n < 2 ? 2 : (n > 30 ? 30 : n);
}

/* His jump as UYA's double jump and glide tests read it. */
typedef struct uya_air_view {
    int timer;          /* ticks into the jump */
    int landed;         /* landing already */
    int item_busy;      /* his item's animation runs */
    int slip;           /* over slippery ground */
    int double_allowed; /* this jump may double jump */
    int past_apex;
    float ground;       /* his height over the ground */
    float vz;           /* his speed up, units a tick */
    int heli;           /* the Heli-Pack is his, no Hydro-Pack on his back, the pack not turned off */
    int held;           /* the jump button is held */
    int glide_min;      /* the jump's own least ticks before a glide */
} uya_air_view;

#define UYA_DOUBLE_JUMP_FROM_TICKS 14   /* past this many ticks... */
#define UYA_DOUBLE_JUMP_LATE_GROUND 0.7f /* ...and past the top only this high up... */
#define UYA_DOUBLE_JUMP_LATE_SPEED 5.8f  /* ...falling slower than this, u/s */
#define UYA_DOUBLE_JUMP_SLIP_GROUND 0.4f
#define UYA_GLIDE_FROM_TICKS 20
#define UYA_GLIDE_GROUND 0.6f

/* What a jump press asks for in the air in UYA: 0xE the double jump, 0x8 the glide, or -1 nothing. */
static inline int uya_air_move(const uya_air_view* v, const omni_tick* t) {
    const float vz = v->vz < 0.0f ? -v->vz : v->vz;
    const int in_time = !v->past_apex || (v->ground > UYA_DOUBLE_JUMP_LATE_GROUND && vz < UYA_DOUBLE_JUMP_LATE_SPEED * t->ft);

    if (v->landed) {
        return -1;
    }
    if (v->double_allowed && !v->item_busy && !(v->slip && v->ground < UYA_DOUBLE_JUMP_SLIP_GROUND)
        && v->timer > UYA_DOUBLE_JUMP_FROM_TICKS && in_time) {
        return G1_STATE_DOUBLE_JUMP;
    }
    if (v->heli && v->held && v->timer > UYA_GLIDE_FROM_TICKS && v->timer > v->glide_min && v->ground > UYA_GLIDE_GROUND) {
        return G1_STATE_PACK_GLIDE;
    }
    return -1;
}

/* ---- The hyper-strike (the jump attack, state 0x14) ----
 *
 * Its rise and fall are the same in both games (hero_update_state case 0x14 against rac1's
 * hero_update_movement): up toward 7.7 u/s (0.5 of it more than 2.25 units up, 0.7 more than 1.8)
 * at 150 u/s^2 while the state is under 9 ticks old, then held, then from its 15th tick down at
 * 130 u/s^2 to at most 37 u/s. Only the counting of those ticks at 50 Hz differs: rac1 lengthens
 * them with scale_ticks (9 and 14 become 11 and 17), Up Your Arsenal's PAL release shortens them as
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

#endif /* OMNI_RAC1_UYA_H */
