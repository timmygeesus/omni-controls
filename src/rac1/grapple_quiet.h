// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Grapple lets him move until the pull" (setting grapple_keep_momentum; 1.2.452). Firing the
// Swingshot at a grapple target, the game puts him in G1_STATE_GRAPPLE_FIRED: its movement zeroes his velocity each
// tick, turns him to the target and plays the grapple's fire animation, while the Swingshot item (class 208) flies
// the hook out. The item starts the rope when it sees him in that state; once the rope has tightened it puts him
// in G1_STATE_GRAPPLE_PULL itself, from whatever state he is in (docs-archive/SWINGSHOT.md, "How the original
// grapple works"). So that state is refused, and shown to the item alone for the one item update that starts the
// rope: he keeps doing what he was doing (running, jumping, his momentum, his animations) and the rope just comes
// out of the Swingshot on his wrist.
#ifndef OMNI_RAC1_GRAPPLE_QUIET_H
#define OMNI_RAC1_GRAPPLE_QUIET_H

#include "rac1/data/rac1_numbers.h"
#include "rac1/wrench_throw.h"

namespace omni_controls::rac1::grapple_quiet {

void set_on(bool on, bool trace);

// The game asks to enter G1_STATE_GRAPPLE_FIRED (extras' enter_move_state): true = refused, the rope started at the
// next item update instead. False with the setting off or the Swingshot not ready to fire (the game's own).
bool refuse();

// Around Hero_UpdateEquippedItems (game.cpp): the refused state shown to the item, then his own put back.
void before_items();
void after_items();

// How many ropes it has started (since load): a new one = he fired (throw_swing's upper body pose).
int ropes_started();

// The Swingshot's rope is out: flying, arrived or tightening (G1_ROPE_*), before the pull.
bool rope_out();

// "Grapple: his upper body fires the Swingshot" (grapple_fire_pose, 1.2.455): the fire animation the refused state
// would have played, on his upper body over his own legs (throw_swing.cpp), whole. As the game does in that state,
// its loop keys (the arm up) loop while the rope is out (1.2.456, owner: keep the arm up until the tug); the pull
// takes over from there; with no pull it plays on to its end.
inline constexpr wrench_throw::Animation kFireAnimation{G1_GRAPPLE_FIRE_SEQ, "grapple fire 0x2F", "grapple-fire", false,
                                                        G1_GRAPPLE_FIRE_LOOP_FIRST, G1_GRAPPLE_FIRE_LOOP_LAST, &rope_out};

}  // namespace omni_controls::rac1::grapple_quiet

#endif  // OMNI_RAC1_GRAPPLE_QUIET_H
