// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: what the two wrench throws share (owner, 1.2.317). The Strafe throw (strafe_throw.h)
// and the Stance throw (stance_throw.h) are separate things, each with its own file: when it fires,
// where it aims, how it looks. Both let go of the wrench the same way, the game's own: Ratchet is
// shown in the look state (L1's first person) for one tick, and the game's item code throws the
// wrench as it does there (launch_hero_wrench), which starts no state of its own, so he keeps
// running, strafing or jumping. That trick, and putting everything back after, live here.
//
// extras.cpp runs it: it reads the pad, decides which throw a Square press is (Strafe first), and
// calls the throws' files at their moments.
#ifndef OMNI_RAC1_WRENCH_THROW_H
#define OMNI_RAC1_WRENCH_THROW_H

#include "rac1/data/rac1_numbers.h"
#include <cstdint>

namespace omni_controls::rac1::wrench_throw {

// The raw pad's presses, in extras.cpp's ticks: what each throw's "when it fires" reads.
struct Presses {
    int now = 0;             // this tick
    int square_down = -1000; // the tick Square last went down
    bool strafe_held = false;
    int strafe_down = -1000; // the tick the strafe's button last went down
    bool stance_held = false;
    int stance_down = -1000; // the tick Stance last went down
};

// Ticks a throw's own button may come after Square and still throw.
constexpr int kButtonLate = 6;

// The animation a throw plays on his upper body (throw_swing.cpp plays it: the upper body's root
// takes the clip's turn in the model, its waiting keys loop while the wrench flies, it catches the
// wrench when it comes back; its wind-up and catch at the Stance throw's speeds). Each throw names its
// own line (strafe_throw.h, stance_throw.h).
struct Animation {
    int seq;            // the clip (his class's sequence)
    const char* label;  // for the trace: "throw seen: swing starts (label, ...)"
    const char* path;   // for the trace: the pose path's name
    // The wrench's line: its waiting keys loop while the wrench flies and it jumps to its catch when the wrench
    // comes back (G1_THROW_*). Off: played once, whole, at its own speed, fading out over its last keys (the
    // grapple's fire, grapple_quiet.h).
    bool waits_for_catch = true;
    // Its waiting keys (the game's loop keys for it): looped while `holds` says so (the wrench's: while it flies,
    // ended by the catch; with no `holds`, always). Out of the loop it plays on to its last key.
    int loop_first = G1_THROW_LOOP_FIRST;
    int loop_last = G1_THROW_LOOP_LAST;
    bool (*holds)() = nullptr;
};

// Forgets everything (the mod's load).
void reset();

// The wrench in his hand: still coming out (a gun was in hand), or out and flying back.
bool coming();
bool flying();

// Shows the game Ratchet in `state` (and control mode `mode`, state timer `timer`; -1 = left as it is)
// for this tick. His real ones come back with put_back(), unless the game has moved him on.
void show(int state, int mode, int timer);

// Shows `bits` pressed in the newest poll of the press history, taken out again by take_press().
void press_newest(std::uint32_t bits);

// Lets go of the wrench now: the look state shown (or, in a swing, the look state's release, the
// look buttons hidden, so the game sends him to idle after the throw and the swing ends), `standing`:
// shown on his feet too (in a jump, a swing, a rethrow), the only place its item code takes the throw.
void launch(bool standing, bool swing);

// Puts back what was shown (the throws' aim too), the press added, and the look buttons hidden.
void put_back();
void take_press();
std::uint32_t take_hidden_look();  // the look buttons hidden (0 if none); extras puts them back

}  // namespace omni_controls::rac1::wrench_throw

#endif  // OMNI_RAC1_WRENCH_THROW_H
