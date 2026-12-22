/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the newer games' movement numbers, plus the helpers that turn them into this tick's
 * units. They are Up Your Arsenal's (rac3-decomp; its NTSC copy in src/us/levels has these 60 Hz
 * values literally). Going Commando (rac2-decomp) shares most; where it differs, its value is noted
 * on the line ("GC ..."). Checked against both on 2026-12-20 (docs-archive/MOVEMENT-AUDIT.md).
 *
 * Units: 60 Hz ticks: speeds per tick, accelerations per tick squared, turn limits in radians a tick.
 * Turn springs (accel/damp) are bare coefficients. A few (run speed, camera, attack records) are
 * level data.
 *
 * Names start G2_ ("game 2": the newer games; first written from Going Commando's code).
 */
#ifndef OMNI_RAC2_NUMBERS_H
#define OMNI_RAC2_NUMBERS_H

/* ======== Running ======== */

#define G2_RUN_SPEED 6.17f                  /* top speed, units a second */
#define G2_WADING_SCALE 0.8f                /* top speed in water... */
#define G2_WADING_MIN 0.041666668f          /* ...but never under this */
#define G2_STICK_RELEASE 0.2f               /* stick under this asks for no speed */
#define G2_RUN_ACCEL 0.010277778f           /* speeding up (GC 0.005) */
#define G2_RUN_BRAKE 0.008333334f           /* slowing down (GC 0.0055556) */
#define G2_TURNAROUND_BRAKE 0.004722222f    /* slowing down while turning round */

/* The speed factor k: it eases off when the stick is light or he points away from it. */
#define G2_K_STICK 0.9f
#define G2_K_ANGLE 0.78539824f
#define G2_SLOW_STICK 0.75f
#define G2_SLOW_ANGLE 0.6108653f
#define G2_SLOW_FACTOR 0.4f

/* Turning round and moving "along the stick". */
#define G2_TURNAROUND_CAP 0.10283334f       /* GC 0.0991667 */
#define G2_TURNAROUND_CAP_SLOPE 0.029178405f
#define G2_TURNAROUND_SCALE_BASE 2.617994f
#define G2_ALONG_SPEED 0.028333336f
#define G2_TURNAROUND_SLOW_ANGLE 2.0943954f
#define G2_TURNAROUND_FLICK_ANGLE 1.9198624f
#define G2_TURNAROUND_FLICK_ERROR 1.2217306f
#define G2_ALONG_CLEAR 0.087266475f
#define G2_TURNAROUND_CLEAR 0.06981318f

/* Turn springs: the run band (GC 0.02 / 0.17 / 0.1658), walking (scaled by the stick), turning round. */
#define G2_RUNBAND_TURN_ACCEL 0.037f
#define G2_RUNBAND_TURN_DAMP 0.13f
#define G2_RUNBAND_TURN_LIMIT 0.2036218f
#define G2_WALK_TURN_ACCEL_MAX 0.022f
#define G2_WALK_TURN_ACCEL_PER_STICK 0.02f
#define G2_WALK_TURN_ACCEL_MIN 0.01f
#define G2_WALK_TURN_LIMIT_MAX 0.09308424592018127f
#define G2_WALK_TURN_LIMIT_PER_STICK 0.06399541348218918f
#define G2_WALK_TURN_LIMIT_MIN 0.03199770674109459f
#define G2_WALK_TURN_DAMP 0.27f
#define G2_TURNAROUND_TURN_ACCEL 0.035f
#define G2_TURNAROUND_TURN_LIMIT 0.19489513337612152f

/* Turning while a hold-to-fire weapon fires. */
#define G2_FIRING_FULL_STICK 0.95f
#define G2_FIRING_ACCEL 0.017f
#define G2_FIRING_DAMP 0.18f
#define G2_FIRING_LIMIT 0.1454441249370575f
#define G2_FIRING_ACCEL_PER_STICK 0.009f
#define G2_FIRING_DAMP_SLOW 0.15f
#define G2_FIRING_LIMIT_PER_STICK 0.07853982597589493f

/* Braking to a stand. */
#define G2_IDLE_BRAKE 0.004916667f
#define G2_STOP_BRAKE 0.0075000003f
#define G2_CROUCH_BRAKE 0.0075000003f
/* The speed he carries into the crouch, u/s: UYA caps it at 0.1166667 a 60 Hz frame on entering (rac3-decomp
 * src/us/levels/func_L01_004FC518.c, case 4); rac1 doesn't. */
#define G2_CROUCH_SPEED_CAP 7.0f

/* Leaving the run. */
#define G2_EXIT_STICK 0.17f
#define G2_EXIT_TURNED 0.03490659f
#define G2_EXIT_CLAMP 0.025000002f
#define G2_RUN_JUMP_STICK 0.85f

/* ======== In the air ======== */

#define G2_AIR_STICK_SPEED 0.10283334f      /* GC 0.0991667 */
#define G2_DOUBLE_JUMP_AIR_SPEED 0.079166673123836517f

/* ======== Strafing ======== */

#define G2_STRAFE_TURN_ACCEL 0.042f            /* GC 0.037 / 0.25 / 0.2036 */
#define G2_STRAFE_TURN_DAMP 0.25f
#define G2_STRAFE_TURN_LIMIT 0.31997706f
#define G2_STRAFE_REVERSE 0.0f                 /* GC -0.25 */
#define G2_STRAFE_SECTOR 0.7853982448577881f   /* the stick's 8 sectors are 45 degrees each */
#define G2_STRAFE_BACKPEDAL_STICK 0.15f
#define G2_STRAFE_START_ANGLE 0.17453295f
#define G2_STRAFE_START_STICK 0.22f
#define G2_STRAFE_SIDE_TICKS 3                  /* a pause when changing sides (GC 5, its ramp in 4) */

/* Strafe flips: the stick needed, and the sideways drift. */
#define G2_FLIP_STICK 0.9f
#define G2_FLIP_DRIFT_START 0.083333335816860199f
#define G2_FLIP_DRIFT_PER_STICK 0.09166667f
#define G2_FLIP_DRIFT_MIN 0.03333333507180214f
#define G2_FLIP_DRIFT_STEP 0.013055556f        /* GC 0.010278 */

/* The hip twist: when it starts, and the hips' and body's springs. */
#define G2_TWIST_STICK 0.15f
#define G2_TWIST_HIP_ACCEL 0.037f
#define G2_TWIST_HIP_DAMP 0.27f
#define G2_TWIST_BODY_ACCEL 0.025f
#define G2_TWIST_BODY_DAMP 0.27f

/* ======== The wrench ======== */

#define G2_WRENCH_TURN_ACCEL 0.05f
#define G2_WRENCH_TURN_DAMP 0.2f
#define G2_WRENCH_TURN_LIMIT 0.2821616f
#define G2_THROW_TURN_ACCEL 0.057f
#define G2_THROW_RUN_FRAME 34.0f
#define G2_THROW_RUN_STICK 0.9f
#define G2_RUN_OUT_STICK 0.8f
#define G2_EXIT_IDLE_FRAMES 5
#define G2_WRENCH_WINDOW 10            /* Square remembered (polls) */
#define G2_WRENCH_AIR_WINDOW 14
#define G2_WRENCH_AIR_LATE_WINDOW 18
#define G2_CHAIN_WINDOW 15
#define G2_THROW_AGAIN_TICKS 31
/* UYA's throw blend in, 60ths of a second (rac3-decomp src/us/levels/func_L01_004FC518.c, case 0x15): 5, 3 from
 * another throw, 17 from the look state. Its Square on the ground with the crouch button held is the throw from
 * standing, running or mid-combo (func_L01_00501678.c), not only from the crouch. */
/* UYA's combo carries on after a short break: a swing asked for while the state before this one was a swing and
 * this one has lasted under this many frames is the next swing (func_L01_004FC518.c, case 0x13: i[0x977] == 0x13,
 * i[0x6e] + i[0x976] < 27). The first game continues only straight from a swing. */
#define G2_COMBO_RETURN_TICKS 27
#define G2_THROW_BLEND 5
#define G2_THROW_BLEND_AGAIN 3
#define G2_THROW_BLEND_LOOK 17
#define G2_THROW_JUMP_WINDOW 8
#define G2_SLAM_DRIVE 0.075f           /* the hyper-strike's push down */
#define G2_SLAM_DRIVE_HEIGHT 4.0f
#define G2_SLAM_DRIVE_TICKS 0x46

/* The attack records' key frames, as in rac1_numbers.h (records 0-2 the combo, 3 the throw). */
#define G2_REC0_FIRST 19
#define G2_REC0_OPEN 25
#define G2_REC0_JUMP 24
#define G2_REC0_EXIT 26
#define G2_REC1_FIRST 7
#define G2_REC1_OPEN 12
#define G2_REC1_JUMP 13
#define G2_REC1_EXIT 15
#define G2_REC2_FIRST 16
#define G2_REC2_OPEN 23
#define G2_REC2_JUMP 19
#define G2_REC2_EXIT 21
#define G2_REC3_FIRST 83
#define G2_REC3_OPEN 88
#define G2_REC3_JUMP 35
#define G2_REC3_EXIT 91

/* ======== The Active Camera (Vanilla) ======== */

#define G2_CAMERA_SPEED_SLOW 0.017453294f
#define G2_CAMERA_SPEED_MEDIUM 0.022689281f
#define G2_CAMERA_SPEED_FAST 0.03839725f
#define G2_CAMERA_PITCH_TRACKING 0.02f
#define G2_CAMERA_PITCH_RETURN 0.01f
#define G2_CAMERA_PITCH_STEP 0.030543264f
#define G2_CAMERA_YAW_SPRING_ACCEL 0.015f
#define G2_CAMERA_YAW_SPRING_DAMP 0.2f
#define G2_CAMERA_PITCH_SPRING_ACCEL 0.015f
#define G2_CAMERA_PITCH_SPRING_DAMP 0.2f

/* ======== This tick's units ======== */

/* The running game's frame timing, read each tick. */
typedef struct omni_tick {
    float ft;   /* seconds a tick (1/60 NTSC, 1/50 PAL) */
    float ft2;  /* ft squared */
    float fs2;  /* frame scale squared: turn springs are multiplied by it */
    float fs;   /* frame scale: 1 NTSC, 1.2 PAL */
} omni_tick;

/* A rac2 speed (per 60 Hz tick) in this tick's units. */
static inline float g2_speed(float per_tick, const omni_tick* t) {
    return per_tick * 60.0f * t->ft;
}

/* A rac2 acceleration (per 60 Hz tick squared) in this tick's units. */
static inline float g2_accel(float per_tick2, const omni_tick* t) {
    return per_tick2 * 3600.0f * t->ft2;
}

/* A rac2 turn limit (radians a 60 Hz tick) in this tick's units. */
static inline float g2_turn_limit(float per_tick, const omni_tick* t) {
    return per_tick * 60.0f * t->ft;
}

/* A turn spring's coefficient, as rac1 scales its own. */
static inline float g2_spring(float coefficient, const omni_tick* t) {
    return coefficient * t->fs2;
}

/* A count of rac1 ticks, stretched on PAL the way the game's scale_ticks does (rounded). */
static inline int omni_g1_ticks(int n, const omni_tick* t) {
    return (int)(0.5f + (float)n * t->fs);
}

/* A count of rac2 ticks (60 Hz) in this game's ticks, rounded the way rac2's PAL release counts. */
static inline int omni_g2_ticks(int n, const omni_tick* t) {
    const double ticks = (double)n / (60.0 * (double)t->ft);
    return (int)(ticks + 1.0 / 3.0 + 1e-4);
}

/* The two timings, for the tests. */
static inline omni_tick omni_tick_ntsc(void) {
    omni_tick t = {1.0f / 60.0f, 1.0f / 3600.0f, 1.0f, 1.0f};
    return t;
}

static inline omni_tick omni_tick_pal(void) {
    omni_tick t = {1.0f / 50.0f, 1.0f / 2500.0f, 1.44f, 1.2f};
    return t;
}

#endif /* OMNI_RAC2_NUMBERS_H */
