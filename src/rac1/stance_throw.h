// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the Ready throw (setting r1_button [Crouch] "Ready", "Ready + Wrench"; owner, 1.2.317: its
// own file, apart from the Strafe throw). Wrench pressed with Stance held: the wrench goes at once,
// straight ahead where he faces (no up or down), and he plays the game's own crouch throw
// (sequence 0x1A): standing still, the game itself plays it (shown the crouch the tick after, so its
// crouch throw, state 0x15, starts; its own release and throw sound skipped, the wrench having gone),
// moving, on his upper body over his run (throw_swing.cpp). How it lets go of the wrench is shared
// with the Strafe throw (wrench_throw.h).
#ifndef OMNI_RAC1_STANCE_THROW_H
#define OMNI_RAC1_STANCE_THROW_H

#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/wrench_throw.h"

namespace omni_controls::rac1::stance_throw {

// Its name in the log.
constexpr const char* kName = "Ready + Wrench";

// Its speeds, the same standing (the game's crouch throw) and moving (on his upper body); its waiting
// loop always plays at its own.
constexpr float kWindupSpeed = 1.5f;  // the wind-up and throw: this many times as fast
constexpr float kCatchSpeed = 1.5f;   // the catch, by default (the manifest's slider: 150)

// Its animation unless standing still: the crouch throw on his upper body, its root turned in the model,
// its waiting loop while the wrench flies and its catch (throw_swing.cpp). Standing, the game plays it.
constexpr wrench_throw::Animation kAnimation{G1_THROW_SEQ, "crouch throw 0x1A", "moving-throw"};

// How he threw: standing still (the game's crouch throw plays it), or any other way, moving, in the air
// (the pack jumps too, 1.2.352), cutting a swing short (on his upper body, throw_swing.cpp). `none`: it
// didn't throw this tick.
enum class Pose { none, standing, upper_body };

// The settings (extras.cpp's load): on, its catch's speed (r1_throw_catch_speed), the trace.
void load(bool on, float catch_speed, bool trace);
// The settings changed while playing (connect.h): as load, without resetting what is under way.
void set(bool on, float catch_speed, bool trace);

// Whether it is on.
bool on();

// A new tick (extras.cpp's count).
void new_tick(int now);

// When it fires: Square newly pressed with Stance held, Stance at most kButtonLate ticks after Square.
bool asked(const wrench_throw::Presses& p);

// While Stance is held, Square is the throw's alone: the game doesn't see it.
bool owns_square(bool stance_held);

// Whether a throw now is a rethrow: still, in the last crouch throw's end (the game starts it afresh).
bool rethrow(int st, float frame_time);

// It threw this tick: how, for its animation.
void thrown(bool rethrow, float frame_time);

// Where it goes: straight ahead, where he faces (lock_cam).
void aim();

// The tick after a standing throw: the game is shown him crouching with Square just pressed, so its
// crouch throw plays it. True when handed over (nothing else this tick).
bool hand_over(int st, int mode, bool magnet);

// The game's crouch throw with the stick pushed: shown standing for this tick, so he runs off at once.
void gives_way(int st, bool magnet);

// Around his movement (hero_update_movement): the crouch throw's own release skipped (the wrench is out).
void before_movement(int st);
void after_movement();

// Around his animation advance: the crouch throw's own throw sound kept quiet, its start blended
// quickly, its wind-up and catch at their speeds. `any`: extras' parts are on; `tick`: its time units.
void anim_before(bool any, const omni_tick& tick);
void anim_after();

// Whether he stands still enough for a standing throw (control mode standing, stick let go, not moving).
bool standing_for_swing(float frame_time);

// How it threw this tick (none if it didn't).
Pose this_tick();

}  // namespace omni_controls::rac1::stance_throw

#endif  // OMNI_RAC1_STANCE_THROW_H
