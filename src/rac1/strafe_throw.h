// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the Strafe throw (setting quick_throw, "Strafe wrench throw"; owner, 1.2.317: its
// own file, apart from the Stance throw). Wrench pressed while aiming (the aiming block of modes.h:
// the strafe's button held, or always): the wrench goes at once, at the crosshair (up and down too),
// and his upper body plays the Stance throw's crouch throw while his hips and legs keep what they do,
// standing still too (1.2.350-1.2.353). How it lets go of the wrench is shared with the Stance throw
// (wrench_throw.h).
#ifndef OMNI_RAC1_STRAFE_THROW_H
#define OMNI_RAC1_STRAFE_THROW_H

#include "rac1/modes.h"
#include "rac1/stance_throw.h"
#include "rac1/wrench_throw.h"

namespace omni_controls::rac1::strafe_throw {

// Its name in the log.
constexpr const char* kName = "Strafe + Wrench";

// Its animation: the Stance throw's (the crouch throw on his upper body, its waiting loop and catch at
// the Stance throw's speeds). Standing still too: unlike the Stance throw, the game's crouch throw
// never takes it over (he stays in the strafe and its aim).
inline constexpr const wrench_throw::Animation& kAnimation = stance_throw::kAnimation;

// The settings (extras.cpp's load): on, and when the aiming block is on.
void load(bool on, modes::OnWhen aiming);
// The settings changed while playing (connect.h): as load, without resetting what is under way.
void set(bool on, modes::OnWhen aiming);

// Whether it is on.
bool on();

// A new tick (extras.cpp's count).
void new_tick(int now);

// When it fires: Square newly pressed while aiming, the strafe's button at most kButtonLate ticks
// after Square.
bool asked(const wrench_throw::Presses& p);

// While aiming, Square is the throw's alone: the game doesn't see it.
bool owns_square(bool strafe_held);

// It threw this tick.
void thrown();

// Whether it threw this tick.
bool this_tick();

// Where it goes: at the crosshair, under the passive camera (lock_cam).
void aim();

}  // namespace omni_controls::rac1::strafe_throw

#endif  // OMNI_RAC1_STRAFE_THROW_H
