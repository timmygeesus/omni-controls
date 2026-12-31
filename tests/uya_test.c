/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Tests Up Your Arsenal's jump numbers (src/rac1/uya.h), the hyper-strike out of a long jump (move/wrench.h), a view
 * easing into another (move/view_ease.h) and the axes the camera tilts in (move/up_frame.h). Expected values are worked out by hand (uya.h's from rac3-decomp's PAL
 * literals, its comment).
 */
#include "expect.h"
#include "rac1/move/aim_assist.h"
#include "rac1/move/air.h"
#include "rac1/move/camera.h"
#include "rac1/move/up_frame.h"
#include "rac1/move/view_ease.h"
#include "rac1/move/wrench.h"
#include "rac1/uya.h"

int main(void) {
    const omni_tick ntsc = omni_tick_ntsc();
    const omni_tick pal = omni_tick_pal();
    uya_jump j;

    // The jump and the running jump get UYA's numbers; the double jump, the packs' jumps and the
    // flip keep the game's.
    EXPECT_EQ(uya_has_jump(0x7), 1);
    EXPECT_EQ(uya_has_jump(0x9), 1);
    EXPECT_EQ(uya_has_jump(0xE), 0);
    EXPECT_EQ(uya_has_jump(0xB), 0);
    EXPECT_EQ(uya_has_jump(0xD), 0);

    // At PAL the ramp is UYA's own 14 ticks, within rac1's window of scale_ticks(15) = 18.
    j = uya_jump_values(&pal);
    EXPECT_NEAR(j.height, 1.42, 1e-6);
    EXPECT_NEAR(j.height_held, 2.7, 1e-6);
    EXPECT_EQ(j.ramp, 14);
    EXPECT_EQ(j.takeoff, 1);

    // At NTSC 17 ticks would end past rac1's window of 15, so the ramp is 15.
    j = uya_jump_values(&ntsc);
    EXPECT_EQ(j.ramp, 15);
    EXPECT_EQ(j.takeoff, 1);

    // The run animation: rac1's 14 x speed becomes UYA's 13 x, both within 0.6 and 2.2.
    EXPECT_NEAR(uya_run_anim_speed(0.1f * 14.0f, 0.1f), 1.3, 1e-5);
    EXPECT_NEAR(uya_run_anim_speed(0.6f, 0.01f), 0.6, 1e-6);
    EXPECT_NEAR(uya_run_anim_speed(2.2f, 0.2f), 2.2, 1e-6);
    EXPECT_NEAR(uya_run_anim_speed(2.2f, 0.165f), 2.145, 1e-5);
    EXPECT_NEAR(uya_run_anim_speed(0.9f, 0.1f), 0.9, 1e-6);

    // The flip's ledge test runs from UYA's 12th PAL tick (14 at 60 Hz), under 3 units up, under
    // normal gravity.
    EXPECT_EQ(uya_flip_ledge_test_on(12, 1.0f, 1, &pal), 1);
    EXPECT_EQ(uya_flip_ledge_test_on(11, 1.0f, 1, &pal), 0);
    EXPECT_EQ(uya_flip_ledge_test_on(14, 1.0f, 1, &ntsc), 1);
    EXPECT_EQ(uya_flip_ledge_test_on(13, 1.0f, 1, &ntsc), 0);
    EXPECT_EQ(uya_flip_ledge_test_on(20, 3.0f, 1, &ntsc), 0);
    EXPECT_EQ(uya_flip_ledge_test_on(20, 1.0f, 0, &ntsc), 0);

    // Its line: 5.5 along (3, 4) from (1, 2) is (4.3, 6.4), from 2 above ground 10 to 3 below.
    {
        float from[3], to[3];
        uya_flip_ledge_line(1.0f, 2.0f, 3.0f, 4.0f, 10.0f, 5.5f, from, to);
        EXPECT_NEAR(from[0], 4.3, 1e-5);
        EXPECT_NEAR(from[1], 6.4, 1e-5);
        EXPECT_NEAR(to[0], 4.3, 1e-5);
        EXPECT_NEAR(from[2], 12.0, 1e-6);
        EXPECT_NEAR(to[2], 7.0, 1e-6);
        // Not moving, it tests under him.
        uya_flip_ledge_line(1.0f, 2.0f, 0.0f, 0.0f, 10.0f, 5.5f, from, to);
        EXPECT_NEAR(from[0], 1.0, 1e-6);
        EXPECT_NEAR(from[1], 2.0, 1e-6);
    }

    // The double jump at PAL from 0.1 a tick on the ground: rac1 pushes to its 7 u/s (0.14) at
    // 0.06 a tick, UYA toward 8.75 (0.175), reaching 0.16: 0.02 more.
    EXPECT_NEAR(uya_double_jump_extra(0.1f, 0.0f, &pal), 0.02, 1e-6);

    // At NTSC: rac1 to 7/60 = 0.1166667, UYA to 0.1 + 150/3600 = 0.1416667: 0.025 more.
    EXPECT_NEAR(uya_double_jump_extra(0.1f, 0.0f, &ntsc), 0.025, 1e-6);

    // Already faster than both: nothing changes.
    EXPECT_NEAR(uya_double_jump_extra(0.3f, 0.0f, &pal), 0.0, 1e-6);

    // 2.0 units above the takeoff, rac1 cuts its push to 0.7 (past 1.7): 0.098 at PAL; UYA keeps
    // 0.175 (under 2.2). From 0.05: rac1 reaches 0.098, UYA 0.11: 0.012 more.
    EXPECT_NEAR(uya_double_jump_extra(0.05f, 2.0f, &pal), 0.012, 1e-6);

    // 3 units up, rac1 at 0.45 (0.063) and UYA at 0.47 (0.08225). From 0.0: 0.06 and 0.06, nothing.
    EXPECT_NEAR(uya_double_jump_extra(0.0f, 3.0f, &pal), 0.0, 1e-6);

    // Past UYA's window (PAL ticks 7-9) rac1's push is taken away: without the pack from 0.1 it
    // reaches 0.14 (-0.04); with it toward 0.175 by 0.06, 0.16 (-0.06); faster already, nothing.
    EXPECT_NEAR(uya_double_jump_change(0.1f, 0.0f, 0, 0, 1, &pal), -0.04, 1e-6);
    EXPECT_NEAR(uya_double_jump_change(0.1f, 0.0f, 1, 0, 1, &pal), -0.06, 1e-6);
    EXPECT_NEAR(uya_double_jump_change(0.3f, 0.0f, 1, 0, 1, &pal), 0.0, 1e-6);

    // With the pack, 2.5 up: rac1 (past 2.1) and UYA (past 2.2) both cut to 0.7 (0.1225 at PAL):
    // nothing. At 2.15: rac1 0.7 (0.1225), UYA whole (0.175). From 0.1:
    // rac1 reaches 0.1225, UYA 0.16: 0.0375 more.
    EXPECT_NEAR(uya_double_jump_change(0.1f, 2.5f, 1, 0, 0, &pal), 0.0, 1e-6);
    EXPECT_NEAR(uya_double_jump_change(0.1f, 2.15f, 1, 0, 0, &pal), 0.0375, 1e-6);

    // Under a ceiling, 2.0 up, no pack: UYA cuts to 0.7 past 1.7 (0.1225), rac1 to 0.7 (0.098).
    // From 0.05: 0.098 and 0.11: 0.012 more (with nothing overhead UYA's whole 0.175: 0.06 more).
    EXPECT_NEAR(uya_double_jump_change(0.05f, 2.0f, 0, 1, 0, &pal), 0.012, 1e-6);

    // Running off an edge, 60 Hz: rac1 jumps to 4 ticks off the ground, UYA to 6 (falls at 7 when
    // more than 1.35 up); under 0.5 up UYA still jumps at any count.
    EXPECT_EQ(uya_edge_air_ticks(3, 2.0f, &ntsc), 3);
    EXPECT_EQ(uya_edge_air_ticks(5, 2.0f, &ntsc), 4);
    EXPECT_EQ(uya_edge_air_ticks(6, 2.0f, &ntsc), 4);
    EXPECT_EQ(uya_edge_air_ticks(7, 2.0f, &ntsc), 7);
    EXPECT_EQ(uya_edge_air_ticks(7, 1.0f, &ntsc), 4);
    EXPECT_EQ(uya_edge_air_ticks(8, 1.0f, &ntsc), 8);
    EXPECT_EQ(uya_edge_air_ticks(12, 0.3f, &ntsc), 4);
    // PAL: rac1 to 5 (scale_ticks(4)), UYA falls at 6: no change; under 0.5 up still jumps.
    EXPECT_EQ(uya_edge_air_ticks(6, 2.0f, &pal), 6);
    EXPECT_EQ(uya_edge_air_ticks(6, 1.0f, &pal), 5);
    EXPECT_EQ(omni_g2_ticks(UYA_DOUBLE_JUMP_PUSH_TICKS, &pal), 7);
    EXPECT_EQ(omni_g2_ticks(UYA_DOUBLE_JUMP_PUSH_TICKS, &ntsc), 8);

    // The jump out of the water: 1.95 to 1.98, growing over UYA's 8 PAL ticks (10 at 60 Hz), leaving after 4 (5).
    j = uya_water_jump_values(&pal);
    EXPECT_NEAR(j.height, 1.95, 1e-6);
    EXPECT_NEAR(j.height_held, 1.98, 1e-6);
    EXPECT_EQ(j.ramp, 8);
    EXPECT_EQ(j.takeoff, 4);
    j = uya_water_jump_values(&ntsc);
    EXPECT_EQ(j.ramp, 10);
    EXPECT_EQ(j.takeoff, 5);

    // A press in the air counts from 4 ticks into the jump, over 2 to 30 polls.
    EXPECT_EQ(uya_air_press_polls(3), 2);
    EXPECT_EQ(uya_air_press_polls(15), 11);
    EXPECT_EQ(uya_air_press_polls(60), 30);

    // Out of the water: the double jump from the 15th tick; past the top only while slow and 0.7 up.
    {
        uya_air_view v = {15, 0, 0, 0, 1, 0, 2.0f, 0.1f, 0, 1, 0};
        EXPECT_EQ(uya_air_move(&v, &pal), 0xE);
        v.timer = 14;
        EXPECT_EQ(uya_air_move(&v, &pal), -1);
        v.timer = 25;
        v.past_apex = 1;
        v.vz = -0.11f;  // 5.5 u/s at PAL
        EXPECT_EQ(uya_air_move(&v, &pal), 0xE);
        v.vz = -0.12f;  // 6 u/s: too fast
        EXPECT_EQ(uya_air_move(&v, &pal), -1);
        // ...then the glide, with the Heli-Pack and the button held.
        v.heli = 1;
        EXPECT_EQ(uya_air_move(&v, &pal), 0x8);
        v.held = 0;
        EXPECT_EQ(uya_air_move(&v, &pal), -1);
        v.held = 1;
        v.ground = 0.6f;
        EXPECT_EQ(uya_air_move(&v, &pal), -1);
        v.ground = 2.0f;
        v.landed = 1;
        EXPECT_EQ(uya_air_move(&v, &pal), -1);
    }

    // The hyper-strike out of the packs' long jumps: from the game's 13th PAL tick (11th at 60 Hz), the press
    // remembered 12 polls (14), over 0.1 up on the way up, 0.57 past the top, 0.25 in the Thruster-Pack's.
    {
        omni_strike_view v = {0xA, 13, 1, 1, 0, 0, 0, 0, 0.2f};
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 1);
        v.timer = 12;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.timer = 10;
        EXPECT_EQ(omni_long_jump_strikes(&v, &ntsc), 0);
        v.timer = 30;
        EXPECT_EQ(omni_long_jump_strikes(&v, &ntsc), 1);
        v.square_age = 0;  // not pressed
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.square_age = 12;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 1);
        v.square_age = 13;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.square_age = 1;
        v.past_apex = 1;
        v.ground = 0.5f;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.ground = 0.6f;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 1);
        v.state = 0x10;
        v.ground = 0.3f;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 1);
        v.ground = 0.2f;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.ground = 1.0f;
        v.state = 0xD;  // the packs' high jumps: lines of the same rule, marked high
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 1);
        EXPECT_EQ(omni_long_jump_for(0xD)->high, 1);
        v.state = 0xF;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 1);
        v.ground = 0.5f;  // past the top: 0.57 up at least
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        EXPECT_EQ(omni_long_jump_for(0x10)->high, 0);
        v.ground = 1.0f;
        v.state = 0x7;  // an ordinary jump: the game's own
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.state = 0x10;
        v.wrench = 0;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.wrench = 1;
        v.rail = 1;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.rail = 0;
        v.landed = 1;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
        v.landed = 0;
        v.locked = 1;
        EXPECT_EQ(omni_long_jump_strikes(&v, &pal), 0);
    }

    // Steering a pack's long jump (move/air.h): the stick's own way, the side kept when it is pulled back.
    {
        const float limit = 0.78539816f, dts[2] = {1.0f / 50.0f, 1.0f / 60.0f};
        int d;
        omni_long_jump_stick k = {0, 0.0f, 0.0f};
        float cam;
        EXPECT_NEAR(omni_long_jump_asks(&k, 0.0f, 0.3f, 1.0f), 0.3, 1e-6);
        EXPECT_NEAR(omni_long_jump_asks(&k, 0.0f, -1.5f, 1.0f), -1.5, 1e-6);
        EXPECT_NEAR(omni_long_jump_asks(&k, 0.0f, 1.8f, 1.0f), 1.8, 1e-6);  // thrown over: the other side at once
        // Held straight back while the camera comes round behind him: the same side all the way, past straight back.
        k.held = 0;
        for (cam = 0.0f; cam > -2.1f; cam -= 0.05f) {
            const float back = ((int)(-cam * 20.0f + 0.5f) & 1) != 0 ? 3.1f : -3.1f;  // (the stick a little to either side)
            const float asks = omni_long_jump_asks(&k, cam, cam == 0.0f ? -3.1f : back, 1.0f);
            EXPECT_EQ(asks < -2.0f, 1);
        }
        EXPECT_NEAR(omni_long_jump_asks(&k, -2.0f, 0.4f, 1.0f), -1.6, 1e-5);  // ahead again: where it points
        EXPECT_NEAR(omni_long_jump_asks(&k, 0.0f, 1.0f, 0.1f), 0.0, 1e-6);    // no push
        EXPECT_EQ(k.held, 0);
        for (d = 0; d < 2; ++d) {
            const float dt = dts[d];
            float off = 0.0f, rate = 0.0f, most = 0.0f, held;
            int n;
            for (n = 0; n < (int)(1.5f / dt); ++n) {  // full right for a second and a half
                const float was = rate;
                rate = omni_long_jump_turn(rate, off, 1.5707963f, 1.0f, limit, dt);
                EXPECT_EQ(fabsf(rate - was) <= OMNI_LONG_JUMP_TURN / OMNI_LONG_JUMP_TURN_EASE * dt + 1e-4f, 1);  // no jerk
                off += rate * dt;
                most = off > most ? off : most;
                if (n == (int)(0.5f / dt)) {
                    EXPECT_EQ(off > 0.6f, 1);  // most of the way there in half a second
                }
            }
            EXPECT_NEAR(off, limit, 0.01);
            EXPECT_EQ(most <= limit + 1e-5f, 1);
            for (n = 0; n < (int)(0.3f / dt); ++n) {  // let go: he keeps the way he has
                rate = omni_long_jump_turn(rate, off, off, 0.0f, limit, dt);
                off += rate * dt;
            }
            held = off;
            EXPECT_NEAR(rate, 0.0, 1e-6);
            EXPECT_NEAR(held, limit, 0.02);
            for (n = 0; n < (int)(2.0f / dt); ++n) {  // full left: across to the other side, no further
                rate = omni_long_jump_turn(rate, off, -1.5707963f, 1.0f, limit, dt);
                off += rate * dt;
            }
            EXPECT_NEAR(off, -limit, 0.01);
        }
    }

    // The flight that began with the jump out of the water (move/air.h): on through the air moves, over in water, on
    // ground or holding on to something; other jumps never begin one.
    {
        EXPECT_EQ(omni_water_flight(0, G1_STATE_WATER_JUMP, G1_MODE_JUMP, 0), 1);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_DOUBLE_JUMP, G1_MODE_JUMP, 12), 1);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_PACK_GLIDE, G1_MODE_LAND, 40), 1);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_FALL, G1_MODE_FALL, 60), 1);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_WRENCH_SLAM, G1_MODE_ATTACK, 60), 1);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_FALL, G1_MODE_SWIM, 60), 0);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_FALL, G1_MODE_SWIM_UNDER, 60), 0);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_IDLE, G1_MODE_IDLE, 60), 0);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_DOUBLE_JUMP, G1_MODE_JUMP, 0), 0);
        EXPECT_EQ(omni_water_flight(1, G1_STATE_FALL, G1_MODE_LEDGE, 60), 0);
        EXPECT_EQ(omni_water_flight(0, G1_STATE_DOUBLE_JUMP, G1_MODE_JUMP, 12), 0);
    }

    // What a level asks of the follow camera (camera.h): its own place is no lean; Kerwan's ledges (8 back, 4 up) are 8.38
    // from the point 1.5 over him, 17.35 degrees down, where the rest is 4.667 and 6.15; half its stick's 40 degrees of tilt
    // is 0.2 / 0.7 of them, past the dead zone.
    {
        const omni_follow_place rest = {4.64f, 2.0f, 1.5f, 0.0f}, ledge = {8.0f, 4.0f, 1.5f, 0.0f};
        const omni_follow_place tilted = {4.64f, 1.5f, 1.5f, 0.34906585f}, high = {4.64f, 3.0f, 2.5f, 0.0f};
        const omni_follow_place none = {NAN, 4.0f, 1.5f, 0.0f};
        omni_level_lean lean = omni_level_lean_of(&rest);
        EXPECT_NEAR(lean.length, 1.0, 0.0);
        EXPECT_NEAR(lean.down, 0.0, 0.0);
        EXPECT_NEAR(lean.look, 0.0, 0.0);
        lean = omni_level_lean_of(&ledge);
        EXPECT_NEAR(lean.length, 8.38153 / 4.66686, 1e-4);
        EXPECT_NEAR(lean.down, (17.3540 - 6.1504) * 0.0174532925, 1e-4);
        lean = omni_level_lean_of(&tilted);
        EXPECT_NEAR(lean.length, 4.64 / 4.66686, 1e-4);
        EXPECT_NEAR(lean.down, (11.42857 - 6.1504) * 0.0174532925, 1e-4);
        lean = omni_level_lean_of(&high);
        EXPECT_NEAR(lean.length, 1.0, 1e-6);
        EXPECT_NEAR(lean.look, 1.0, 1e-6);
        lean = omni_level_lean_of(&none);
        EXPECT_NEAR(lean.length, 1.0, 0.0);
    }

    // Under a low ceiling (camera.h): a gap under it, half way in a space less than two gaps high, never higher than it was.
    {
        EXPECT_NEAR(omni_under_ceiling(11.5f, 10.0f, 12.3f, 0.95f), 11.35, 1e-5);
        EXPECT_NEAR(omni_under_ceiling(11.5f, 10.0f, 11.8f, 0.95f), 10.9, 1e-5);
        EXPECT_NEAR(omni_under_ceiling(11.5f, 10.0f, 12.45f, 0.95f), 11.5, 1e-5);
        EXPECT_NEAR(omni_under_ceiling(11.5f, -INFINITY, 11.8f, 0.95f), 10.85, 1e-5);
        EXPECT_NEAR(omni_under_ceiling(11.5f, 10.0f, NAN, 0.95f), 11.5, 0.0);
        EXPECT_NEAR(omni_under_ceiling(11.5f, 10.0f, 9.0f, 0.95f), 11.5, 0.0);
    }

    // The way from the camera to him (camera.h), no steeper than asked; straight under it, the way round it had.
    {
        const float eye[3] = {0.0f, 0.0f, 10.0f}, ahead[3] = {0.0f, 4.0f, 6.0f}, deep[3] = {4.0f, 0.0f, -90.0f};
        const float under[3] = {0.1f, 0.0f, 0.0f};
        omni_look look = omni_look_at(eye, ahead, 0.0f, 1.4835f);
        EXPECT_NEAR(look.yaw, 1.5707963, 1e-5);
        EXPECT_NEAR(look.pitch, -0.7853982, 1e-5);
        look = omni_look_at(eye, deep, 1.0f, 1.4835f);
        EXPECT_NEAR(look.yaw, 0.0, 1e-5);
        EXPECT_NEAR(look.pitch, -1.4835, 1e-5);
        look = omni_look_at(eye, under, 1.0f, 1.4835f);
        EXPECT_NEAR(look.yaw, 1.0, 0.0);
    }

    // The camera's axes (up_frame.h).
    {
        omni_up u = omni_up_world();
        const float at[3] = {123.456f, -78.9f, 0.1f}, floor_up[3] = {0.0f, 0.0f, 1.0f}, ahead[3] = {0.0f, 1.0f, 0.0f};
        const float walls[4][3] = {{-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        float in[3], out[3], off[3];
        int i, k, n;

        // The world's own: the very numbers, and nothing to turn.
        omni_up_in(&u, at, in);
        omni_up_out(&u, at, out);
        omni_up_off(&u, floor_up, ahead, off);
        for (i = 0; i < 3; ++i) {
            EXPECT_EQ(in[i] == at[i] && out[i] == at[i], 1);
            EXPECT_NEAR(off[i], 0.0, 0.0);
        }
        // Up a wall across his way (+x), over the ceiling, down the far wall and back to the floor, ten steps to each: what he
        // had ahead goes up the wall with him, the axes stay at right angles, and all the way round they are as they were.
        for (n = 0; n < 4; ++n) {
            for (k = 10; k > 0; --k) {
                omni_up_off(&u, walls[n], ahead, off);
                for (i = 0; i < 3; ++i) {
                    off[i] /= (float)k;
                }
                omni_up_turn(&u, off);
                EXPECT_NEAR(omni_up_dot(u.axis[0], u.axis[2]), 0.0, 1e-12);
                EXPECT_NEAR(omni_up_dot(u.axis[1], u.axis[2]), 0.0, 1e-12);
                EXPECT_NEAR(omni_up_dot(u.axis[1], u.axis[1]), 1.0, 1e-12);
            }
            EXPECT_NEAR(u.axis[2][0], walls[n][0], 1e-6);
            EXPECT_NEAR(u.axis[2][2], walls[n][2], 1e-6);
            EXPECT_NEAR(u.axis[1][1], 1.0, 1e-6);  // (his left never moved)
            if (n == 0) {
                EXPECT_NEAR(u.axis[0][2], 1.0, 1e-6);  // ahead is up the wall
                omni_up_in(&u, at, in);
                EXPECT_NEAR(in[2], -123.456, 1e-4);  // and high is away from it
                omni_up_out(&u, in, out);
                for (i = 0; i < 3; ++i) {
                    EXPECT_NEAR(out[i], at[i], 1e-4);
                }
            }
        }
        EXPECT_NEAR(omni_up_level(&u), 0.0, 1e-6);
        EXPECT_EQ(u.tilted, 0);
        // Off a ceiling, right over: about the way the view looks (along y), so that way stays where it was.
        omni_up_off(&u, walls[1], ahead, off);
        EXPECT_NEAR(fabs(off[1]), 3.1415927, 1e-5);
        EXPECT_NEAR(off[0], 0.0, 1e-5);
        omni_up_turn(&u, off);
        EXPECT_NEAR(u.axis[2][2], -1.0, 1e-6);
        EXPECT_NEAR(u.axis[1][1], 1.0, 1e-6);
        // Over one corner of a room and back by another: a quarter round, which levelling gives back.
        u = omni_up_world();
        omni_up_off(&u, walls[0], ahead, off);
        omni_up_turn(&u, off);
        off[0] = 0.0f, off[1] = 0.0f, off[2] = 1.5707963f;  // from that wall to the one beside it (facing -y)
        omni_up_turn(&u, off);
        EXPECT_NEAR(u.axis[2][1], -1.0, 1e-6);
        omni_up_off(&u, floor_up, ahead, off);
        omni_up_turn(&u, off);
        EXPECT_NEAR(omni_up_heading(&u, 1.0f), 1.0 + 1.5707963, 1e-6);
        EXPECT_NEAR(fabs(omni_up_level(&u)), 1.5707963, 1e-6);
    }

    // A view easing into another (view_ease.h): the rows come back as they went in, always at right angles.
    {
        const omni_view a = {{0.0f, -4.0f, 2.0f}, 1.5707963, -0.2, 0.0};
        const omni_view b = {{0.0f, 1.0f, 1.0f}, 3.0, 0.4, 0.5};
        float f[3], l[3], u[3];
        int i;
        omni_view back;
        omni_view_rows(&b, f, l, u);
        back = omni_view_of(b.eye, f, l);
        EXPECT_NEAR(back.yaw, 3.0, 1e-5);
        EXPECT_NEAR(back.pitch, 0.4, 1e-5);
        EXPECT_NEAR(back.roll, 0.5, 1e-5);
        for (i = 0; i <= 10; ++i) {
            const omni_view v = omni_view_ease(&a, &b, (float)i * 0.1f);
            omni_view_rows(&v, f, l, u);
            EXPECT_NEAR(f[0] * f[0] + f[1] * f[1] + f[2] * f[2], 1.0, 1e-6);
            EXPECT_NEAR(l[0] * l[0] + l[1] * l[1] + l[2] * l[2], 1.0, 1e-6);
            EXPECT_NEAR(f[0] * l[0] + f[1] * l[1] + f[2] * l[2], 0.0, 1e-6);
            EXPECT_NEAR(f[0] * u[0] + f[1] * u[1] + f[2] * u[2], 0.0, 1e-6);
            // Up is forward crossed with left (not mirrored).
            EXPECT_NEAR(f[0] * l[1] - f[1] * l[0], u[2], 1e-6);
        }
        // The angles go the short way round: 170 to -170 degrees by 180.
        EXPECT_NEAR(omni_angle_ease(2.9670597, -2.9670597, 0.5f), 3.1415927, 1e-6);

        // Straight in to a thing ahead: at the start and the end it is each view itself, and all the way the thing stays
        // where it was on the picture (as far aside and above for its distance), only nearer.
        {
            const float at[3] = {0.5f, 1.0f, 1.0f};
            float first[3];
            for (i = 0; i <= 9; ++i) {
                const omni_view v = omni_view_into(&a, at, &b, (float)i * 0.1f);
                omni_view flat = v;
                float d[3], ahead, aside, above;
                int k;
                flat.roll = 0.0;
                omni_view_rows(&flat, f, l, u);
                for (k = 0; k < 3; ++k) {
                    d[k] = at[k] + (b.eye[k] - at[k]) * (float)i * 0.1f - v.eye[k];
                }
                ahead = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
                aside = d[0] * l[0] + d[1] * l[1] + d[2] * l[2];
                above = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
                if (i == 0) {
                    first[0] = ahead, first[1] = aside / ahead, first[2] = above / ahead;
                    for (k = 0; k < 3; ++k) {
                        EXPECT_NEAR(v.eye[k], a.eye[k], 1e-5);
                    }
                }
                EXPECT_NEAR(ahead, first[0] * (1.0f - (float)i * 0.1f), 1e-4);
                EXPECT_NEAR(aside / ahead, first[1], 1e-4);
                EXPECT_NEAR(above / ahead, first[2], 1e-4);
            }
            back = omni_view_into(&a, at, &b, 1.0f);
            for (i = 0; i < 3; ++i) {
                EXPECT_NEAR(back.eye[i], b.eye[i], 1e-6);
            }
            // Looking the same way at both ends: the straight line, no sideways move.
            {
                const omni_view c = {{0.5f, 3.0f, 1.0f}, 1.5707963, -0.2, 0.0};
                back = omni_view_into(&a, at, &c, 0.5f);
                EXPECT_NEAR(back.eye[0], 0.25, 1e-5);
                EXPECT_NEAR(back.eye[1], -0.5, 1e-5);
                EXPECT_NEAR(back.eye[2], 1.5, 1e-5);
            }
        }
        // How near his body: beside his chest, over his head, under his feet.
        {
            const float feet[3] = {0.0f, 0.0f, 0.0f};
            const float beside[3] = {0.6f, 0.8f, 1.0f}, over[3] = {0.0f, 0.0f, 2.0f}, under[3] = {0.0f, 0.3f, -0.4f};
            EXPECT_NEAR(omni_view_near(beside, feet, 1.4f), 1.0, 1e-6);
            EXPECT_NEAR(omni_view_near(over, feet, 1.4f), 0.6, 1e-6);
            EXPECT_NEAR(omni_view_near(under, feet, 1.4f), 0.5, 1e-6);
        }
    }

    // The aim assist (move/aim_assist.h).
    {
        const float to[3] = {10.0f, 0.0f, 0.0f};
        const float left[3] = {0.0f, 0.1f, 0.0f}, up[3] = {0.0f, 0.0f, 0.2f}, away[3] = {0.5f, 0.0f, 0.0f};
        const float high[3] = {3.0f, 0.0f, 4.0f};
        float yaw, pitch;
        // The slowdown: off (share 0) changes nothing; a full share leaves what `most` doesn't take.
        EXPECT_NEAR(omni_aim_assist_scale(0.0f, 0.8f), 1.0, 1e-9);
        EXPECT_NEAR(omni_aim_assist_scale(1.0f, 0.8f), 0.2, 1e-6);
        EXPECT_NEAR(omni_aim_assist_scale(0.5f, 0.8f), 0.6, 1e-6);
        // A thing 10 ahead moving 0.1 to the left turns 0.01 left; 0.2 up, 0.02 up; straight away, not at all.
        omni_aim_assist_turn(to, left, &yaw, &pitch);
        EXPECT_NEAR(yaw, 0.01, 1e-7);
        EXPECT_NEAR(pitch, 0.0, 1e-7);
        omni_aim_assist_turn(to, up, &yaw, &pitch);
        EXPECT_NEAR(yaw, 0.0, 1e-7);
        EXPECT_NEAR(pitch, 0.02, 1e-7);
        omni_aim_assist_turn(to, away, &yaw, &pitch);
        EXPECT_NEAR(yaw, 0.0, 1e-7);
        EXPECT_NEAR(pitch, 0.0, 1e-7);
        // One above the view's line going straight away on the flat sinks toward it: 3 ahead and 4 up, 0.5 out,
        // -4 x 0.5 / 25.
        omni_aim_assist_turn(high, away, &yaw, &pitch);
        EXPECT_NEAR(pitch, -0.08, 1e-6);
        // The pull: its share of the turn, capped either way; off, none.
        EXPECT_NEAR(omni_aim_assist_pull(0.01f, 0.4f, 0.02f), 0.004, 1e-7);
        EXPECT_NEAR(omni_aim_assist_pull(0.1f, 1.0f, 0.02f), 0.02, 1e-7);
        EXPECT_NEAR(omni_aim_assist_pull(-0.1f, 1.0f, 0.02f), -0.02, 1e-7);
        EXPECT_NEAR(omni_aim_assist_pull(0.1f, 0.0f, 0.02f), 0.0, 1e-9);
    }

    // The hyper-strike: nothing changes at 60 Hz, where both count 9 and 14.
    EXPECT_NEAR(uya_slam_extra(0.1f, 8, 0.0f, &ntsc), 0.0, 1e-9);
    EXPECT_NEAR(uya_slam_extra(0.1f, 13, 0.0f, &ntsc), 0.0, 1e-9);

    // At PAL on its 8th tick rac1 still rises (to 7.7 / 50 = 0.154), UYA holds (0.1): -0.054.
    EXPECT_NEAR(uya_slam_extra(0.1f, 8, 0.0f, &pal), -0.054, 1e-6);

    // On its 13th, rac1 holds and UYA falls by 130 / 2500 = 0.052.
    EXPECT_NEAR(uya_slam_extra(0.1f, 13, 0.0f, &pal), -0.052, 1e-6);

    // Early on both rise alike, and late both fall alike.
    EXPECT_NEAR(uya_slam_extra(0.0f, 2, 0.0f, &pal), 0.0, 1e-9);
    EXPECT_NEAR(uya_slam_extra(0.0f, 20, 0.0f, &pal), 0.0, 1e-9);

    return expect_summary("uya");
}
