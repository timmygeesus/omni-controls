/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls' behaviour recorder (the rewrite's safety net). Calls every movement decision with
 * thousands of fixed inputs at both frame rates and prints each result exactly (hex floats), so a
 * rewritten function can be checked against the recording line by line:
 *
 *     golden_gen > now.txt && diff tests/golden/baseline.txt now.txt
 *
 * The inputs come from a fixed pseudo-random sequence, so every run asks the same questions. When a
 * function is rewritten under another name or shape, only its call here changes, never its line.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "rac1/move/air.h"
#include "rac1/move/angles.h"
#include "rac1/move/camera.h"
#include "rac1/move/run.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/move/strafe.h"
#include "rac1/uya.h"
#include "rac1/move/wrench.h"

static uint32_t g_seed = 12345u;

static uint32_t next_u(void) {
    g_seed = g_seed * 1664525u + 1013904223u;
    return g_seed >> 8;
}

/* A float in [lo, hi), and now and then an edge: lo, hi, 0 or the middle. */
static float rf(float lo, float hi) {
    const uint32_t r = next_u();
    switch (r % 16u) {
        case 0: return lo;
        case 1: return hi;
        case 2: return (lo <= 0.0f && hi >= 0.0f) ? 0.0f : lo;
        case 3: return 0.5f * (lo + hi);
        default: return lo + (hi - lo) * (float)(r % 1000003u) / 1000003.0f;
    }
}

static int ri(int lo, int hi) {
    return lo + (int)(next_u() % (uint32_t)(hi - lo + 1));
}

/* A call's arguments are worked out in whatever order the compiler likes (GCC on x86 last to first, on ARM first to
 * last), so two draws never stand in one call: each has its own line, in the order the recording was made with. */

#define N 1500

static void line_f(const char* name, int i, float v) {
    printf("%s %d %a\n", name, i, (double)v);
}

int main(void) {
    const omni_tick ticks[2] = {omni_tick_ntsc(), omni_tick_pal()};

    for (int tk = 0; tk < 2; ++tk) {
        const omni_tick* t = &ticks[tk];
        printf("== tick %d ft %a ft2 %a fs2 %a fs %a\n", tk, (double)t->ft, (double)t->ft2,
               (double)t->fs2, (double)t->fs);

        /* ---- move/angles.h ---- */
        for (int i = 0; i < N; ++i) {
            const float a = rf(-20.0f, 20.0f), b = rf(-20.0f, 20.0f), s = rf(0.0f, 2.0f);
            printf("angle %d %a %a %a %a %a\n", i, (double)omni_wrap_angle(a), (double)omni_angle_sub(a, b),
                   (double)omni_angle_gap(a, b), (double)omni_step_toward(a, b, s), (double)omni_clamp(a, -1.0f, 1.0f));
        }

        /* ---- move/air.h ---- */
        for (int i = 0; i < N; ++i) {
            const int st = ri(0, 0x80);
            printf("air %d %d %a\n", i, omni_jump_state(st),
                   (double)omni_air_speed(st, rf(0.0f, 0.3f), t));
        }

        /* ---- move/run.h ---- */
        for (int i = 0; i < N; ++i) {
            omni_run_view in;
            in.stick = rf(0.0f, 1.0f);
            in.heading_error = rf(-3.2f, 3.2f);
            in.ground_speed = rf(0.0f, 0.2f);
            in.step = ri(0, 5);
            in.wading = ri(0, 1);
            in.turn_held = ri(0, 1);
            in.firing = ri(0, 1);
            in.stick_flick = rf(0.0f, 3.2f);
            in.strafing = ri(0, 1);
            const int memory_a = ri(0, 1);
            const int memory_b = ri(0, 1);
            omni_run_memory f = {memory_a, memory_b};
            omni_run_remember(&f, &in, t);
            const omni_spring tu = omni_run_spring(&in, &f, t);
            const float k = omni_run_share(&in, &f);
            const omni_speed_step sp = omni_run_speed(&in, &f, rf(0.0f, 2.0f), t);
            printf("run %d %d %d %d %a %a %a %a %a %a %a\n", i, f.along, f.turning_round,
                   omni_in_run_band(&in, &f), (double)tu.accel, (double)tu.damp, (double)tu.limit,
                   (double)k, (double)sp.target, (double)sp.up, (double)sp.down);
        }
        for (int i = 0; i < N; ++i) {
            const int st = ri(0, 0x80);
            const int jump_b = ri(0, 1);
            const float jump_a = rf(0.0f, 1.0f);
            const float stop_c = rf(-3.2f, 3.2f);
            const int stop_b = ri(0, 1);
            const float stop_a = rf(0.0f, 1.0f);
            const int factor_b = ri(0, 1);
            const int brake_a = ri(0, 1);
            printf("ground %d %a %d %a %d %a %d\n", i, (double)omni_rac1_run_brake(brake_a, t),
                   omni_braking_state(st), (double)omni_brake_factor(st, factor_b),
                   omni_run_should_stop(stop_a, stop_b, stop_c), (double)omni_stop_speed_cap(t),
                   omni_running_jump(jump_a, jump_b));
        }

        /* ---- move/strafe.h ---- */
        omni_side_timers sides = {0, 0};
        for (int i = 0; i < N; ++i) {
            const float x = rf(-1.0f, 1.0f), y = rf(-1.0f, 1.0f);
            const int sector = omni_stick_sector(x, y);
            const float stick = rf(0.0f, 1.0f);
            const float face = rf(-3.2f, 3.2f), cam = rf(-3.2f, 3.2f);
            const int side_c = ri(0, 1);
            const int side_b = ri(0, 7);
            const float side = omni_side_change_factor(&sides, side_b, side_c);
            (void)ri(0, 0x40); /* (his state, until 1.2.728: the draws after it stay the same) */
            const int gravity_a = ri(0, 3);
            const int hip_c = ri(0, 1);
            const int hip_b = ri(0, 0x40);
            const int flip_b = ri(0, 7);
            const float off_c = rf(-3.2f, 3.2f);
            const float facing_a = rf(-3.2f, 3.2f);
            printf("strafe %d %d %d %d %a %d %d %d %d %d %d %d\n", i, sector,
                   omni_backpedalling(sector, stick), omni_stick_vs_facing(facing_a, face),
                   (double)side, sides.left, sides.right, omni_off_camera(face, cam, off_c),
                   omni_strafe_standing_start(face, cam, stick), omni_flip_wanted(stick, flip_b),
                   omni_hip_twist_on(stick, hip_b, hip_c), omni_gravity_allows_strafe(gravity_a));
            const float twist_a = rf(-3.2f, 3.2f);
            const int drift_c = ri(0, 1);
            const float drift_a = rf(0.0f, 0.2f);
            const int rac1_b = ri(0, 1);
            const float rac1_a = rf(0.0f, 0.2f);
            printf("flip %d %a %a %a %a\n", i, (double)omni_drift_for_rac1(rac1_a, rac1_b, t),
                   (double)omni_flip_drift(drift_a, stick, drift_c, t),
                   (double)omni_flip_drift_start(t), (double)omni_hip_twist(twist_a, face));
            uint32_t pads[6];
            for (int k = 0; k < 6; ++k) {
                pads[k] = next_u() & 0xFFFFu;
            }
            omni_pad_copies p = {pads[0], pads[1], pads[2], pads[3], pads[4], pads[5]};
            const int remap_d = ri(0, 1);
            const uint32_t remap_c = next_u() & 0xFFFFu;
            const uint32_t remap_b = next_u() & 0xFFFFu;
            const omni_pad_copies q = omni_remap_button(p, remap_b, remap_c, remap_d, 0x2u, 0x20u);
            printf("fire %d %x %x %x %x %x %x %x\n", i, omni_button_as(next_u() & 0xFFFFu, 0x2u, 0x20u), q.held,
                   q.pressed, q.released, q.raw_held, q.raw_pressed, q.raw_released);
            const float place_a = rf(0.0f, 1.0f);
            const int place_b = ri(0, 12);
            const int place_c = ri(0, 12);
            omni_anim_place a = {place_a, place_b, place_c};
            const float rates[12] = {0.1f, 0.2f, 0.3f, 0.25f, 0.5f, 0.15f, 0.4f, 0.35f, 0.2f, 0.3f, 0.1f, 0.6f};
            const int back_d = ri(0, 12);
            const float back_b = rf(0.0f, 2.0f);
            const int moved = omni_anim_step_back(&a, back_b, rates, back_d);
            const int passed_d = ri(0, 1);
            const int passed_c = ri(0, 12);
            const int passed_b = ri(0, 12);
            const int passed_a = ri(0, 12);
            printf("anim %d %d %a %d %d %d %d\n", i, moved, (double)a.time, a.frame, a.next,
                   omni_anim_sixteenths(&a), omni_anim_passed_back(passed_a, passed_b, passed_c, passed_d));
            float st3[3], nm[3];
            for (int k = 0; k < 3; ++k) {
                st3[k] = rf(-1.0f, 1.0f);
            }
            for (int k = 0; k < 3; ++k) {
                nm[k] = rf(-1.0f, 1.0f);
            }
            float out[3] = {0.0f, 0.0f, 0.0f};
            const int ok = omni_surface_velocity(st3, nm, rf(0.0f, 0.2f), out);
            printf("surface %d %d %a %a %a\n", i, ok, (double)out[0], (double)out[1], (double)out[2]);
        }

        /* ---- wrench.h ---- */
        for (int r = -1; r < 6; ++r) {
            const omni_swing_frames a1 = omni_rac1_swing_frames(r), a2 = omni_rac2_swing_frames(r);
            printf("attack %d %d %d %d %d %d %d %d %d\n", r, a1.first, a1.open, a1.jump, a1.exit,
                   a2.first, a2.open, a2.jump, a2.exit);
        }
        for (int i = 0; i < N; ++i) {
            omni_swing_view in;
            in.state = ri(0, 1) ? 0x13 : 0x15;
            in.record = ri(0, 3);
            in.frame = rf(0.0f, 40.0f);
            in.blending = ri(0, 1);
            in.anim_done = ri(0, 1);
            in.stick = rf(0.0f, 1.0f);
            in.timer = ri(0, 60);
            in.square_age = ri(0, 20);
            in.cross_age = ri(0, 20);
            in.crouch_held = ri(0, 1);
            in.magnet_ground = ri(0, 1);
            in.slip = ri(0, 1);
            in.wrench_out = ri(0, 1);
            in.open_early = ri(0, 1);
            const omni_swing_plan s = omni_swing_plan_for(&in, t);
            const int window_b = ri(0, 10);
            const int within_b = ri(0, 20);
            const int within_a = ri(0, 20);
            printf("swing %d %d %d %d %d %d %a %d %d %d\n", i, omni_press_within(within_a, within_b),
                   omni_swing_window(in.frame, window_b), omni_rac1_swing_outcome(&in, t), omni_rac2_swing_outcome(&in, t),
                   s.rac2_does, (double)s.frame, s.nudge, s.hide_square, s.hide_cross);
            printf("swing_rac1 %d %d\n", i, s.rac1_does);
        }
        for (int i = 0; i < N; ++i) {
            omni_square_view in;
            in.state = ri(0, 0x40);
            in.control_mode = ri(0, 12);
            in.timer = ri(0, 60);
            in.rail_land = ri(0, 1);
            in.high_jump_late = ri(0, 4);
            in.frame = rf(0.0f, 40.0f);
            in.slip = ri(0, 1);
            const omni_square_windows w = omni_square_windows_for(&in, t);
            const float spring_a = rf(0.0f, 0.1f);
            const float spring_b = rf(0.0f, 1.0f);
            const float spring_c = rf(0.0f, 0.5f);
            omni_spring sin = {spring_a, spring_b, spring_c}, sout = {0, 0, 0};
            const int turned = omni_wrench_lockon_turn(ri(0, 0x40), sin, t, &sout);
            const int slam_c = ri(0, 40);
            const int slam_b = ri(0, 1);
            const float slam_a = rf(0.0f, 5.0f);
            const int buffered_b = ri(0, 20);
            printf("wrench %d %d %d %d %d %d %a %a %a %d %a\n", i, omni_air_takes_square(&in), w.rac1, w.rac2,
                   omni_square_buffered(w, buffered_b), turned, (double)sout.accel, (double)sout.damp,
                   (double)sout.limit, omni_slam_drives(slam_a, slam_b, slam_c, t),
                   (double)omni_slam_drive_speed(t));
        }

        /* ---- move/camera.h ---- */
        for (int o = -1; o < 5; ++o) {
            printf("camspeed %d %a %a %a\n", o, (double)omni_uya_camera_speed(o),
                   (double)omni_rac1_camera_speed(o), (double)omni_rac2_camera_speed(o));
        }
        for (int i = 0; i < N; ++i) {
            const int active_c = ri(0, 7);
            const float active_b = rf(-1.0f, 1.0f);
            const float active_a = rf(-1.0f, 1.0f);
            const int gain_c = ri(-1, 4);
            const float gain_b = rf(0.0f, 0.1f);
            const int gain_a = ri(0, 4);
            printf("camera %d %a %d\n", i, (double)omni_camera_gain(gain_a, gain_b, gain_c),
                   omni_camera_stick_active(active_a, active_b, active_c));
        }

        /* ---- uya.h ---- */
        for (int i = 0; i < N; ++i) {
            float from[3], to[3];
            const float line_6 = rf(0.0f, 3.0f);
            const float line_5 = rf(-5.0f, 5.0f);
            const float line_4 = rf(-1.0f, 1.0f);
            const float line_3 = rf(-1.0f, 1.0f);
            const float line_2 = rf(-50.0f, 50.0f);
            const float line_1 = rf(-50.0f, 50.0f);
            uya_flip_ledge_line(line_1, line_2, line_3, line_4, line_5, line_6, from, to);
            const int has_a = ri(0, 0x40);
            const float speed_b = rf(0.0f, 0.2f);
            const float speed_a = rf(0.0f, 2.0f);
            const float clamp_b = rf(0.0f, 2.0f);
            const float clamp_a = rf(0.0f, 0.2f);
            const int ledge_c = ri(0, 1);
            const float ledge_b = rf(0.0f, 3.0f);
            const int ledge_a = ri(0, 40);
            const uya_jump j = uya_jump_values(t);
            printf("uya %d %d %a %a %a %a %a %a %a %a %d %a %a %d %d\n", i,
                   uya_flip_ledge_test_on(ledge_a, ledge_b, ledge_c, t), (double)from[0],
                   (double)from[1], (double)from[2], (double)to[0], (double)to[1], (double)to[2],
                   (double)uya_run_anim_clamp(clamp_a, clamp_b),
                   (double)uya_run_anim_speed(speed_a, speed_b), uya_has_jump(has_a),
                   (double)j.height, (double)j.height_held, j.ramp, j.takeoff);
            const float extra_c = rf(0, 10);
            const int extra_b = ri(0, 40);
            const float extra_a = rf(-0.5f, 0.5f);
            const int vz_e = ri(0, 20);
            const int vz_d = ri(0, 20);
            const float vz_c = rf(0, 10);
            const int vz_b = ri(0, 40);
            const float vz_a = rf(-0.5f, 0.5f);
            const float double_b = rf(0, 10);
            const float double_a = rf(-0.3f, 0.3f);
            const float push_6 = rf(0, 5);
            const float push_5 = rf(0, 10);
            const float push_4 = rf(0, 5);
            const float push_3 = rf(0, 20);
            const float push_2 = rf(0, 20);
            const float push_1 = rf(0, 10);
            const float near_c = rf(0, 0.2f);
            const float near_b = rf(-1, 1);
            const float near_a = rf(-1, 1);
            printf("uya2 %d %a %a %a %a %a\n", i, (double)uya_approach(near_a, near_b, near_c),
                   (double)uya_push_target(push_1, push_2, push_3, push_4, push_5, push_6, t),
                   (double)uya_double_jump_extra(double_a, double_b, t),
                   (double)uya_slam_vz(vz_a, vz_b, vz_c, vz_d, vz_e, t),
                   (double)uya_slam_extra(extra_a, extra_b, extra_c, t));
        }
    }
    (void)line_f;
    return 0;
}
