/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Tests Up Your Arsenal's jump numbers (src/rac1/uya.h). Expected values are worked out by hand
 * from rac3-decomp's PAL literals (uya.h's comment).
 */
#include "expect.h"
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
