// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: tapping Jump fast never starts a pack glide (1.2.654; only for fast taps since 1.2.655).
// The game starts a glide (state 8) on any tick Jump is down: at once in a fall over 0.6 up, and in a jump once its
// short wait is over (the decomp's hero_items_and_hud.c). A tap keeps the button down a few ticks, so fast tapping
// glides, and a glide then lasts half a second at least.
// The rule: a Jump press that follows the press before it closely (within glide_mash_gap) is a fast tap, and may
// start a glide only once it has been held for glide_hold_time; the game asks again every tick, so holding on glides
// then. A press on its own glides as vanilla, at once (owner, 1.2.655: holding every press back felt delayed).
// Nothing else of the glide or the jumps is touched.
#ifndef OMNI_RAC1_GLIDE_HOLD_H
#define OMNI_RAC1_GLIDE_HOLD_H

namespace omni_controls::rac1::glide_hold {

// The settings, seconds: how long a fast tap must be held before a glide may start (0: as vanilla), and how soon
// after the press before it a press counts as a fast tap. At each settings pass.
void set(float hold, float mash_gap);

// Right after the game reads the first pad, so before his update: follows Jump's presses. `dt`: the tick's length,
// seconds.
void after_pad_poll(float dt);

// The one rule for "may a glide start now?": true to refuse the state change the game asked for (`asked`).
bool refuse(int asked);

}  // namespace omni_controls::rac1::glide_hold

#endif  // OMNI_RAC1_GLIDE_HOLD_H
