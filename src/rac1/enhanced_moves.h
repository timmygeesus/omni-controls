// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: enhanced moves (owner, 1.2.533). The moves Ratchet already has in the original game, made to
// feel better and answer sooner: not new abilities (strafing, its flips and its landing, Stance and its sprint, the
// throws: their own files). Every one, by part, with the setting it belongs to and where its code is:
//
//   Running       Responsive movement     speeding up, turning, stopping at once without a skid, the plain jump, the
//                                        run animation's rate (decisions: move/run.h)
//   Jumping       Responsive movement     taking off at once, the time to jump after running off an edge, the double
//                                        jump's push as long on every disc and cut sooner under a ceiling (numbers:
//                                        uya.h; 1.2.550, from Responsive jumps)
//                 Responsive movement     the jump out of the water: the same height in any depth, sooner, and it can
//                                        double jump and glide (1.2.573; numbers: uya.h, UYA's swimming is the game's)
//   Crouching     Responsive movement     UYA's crouch (1.2.553; its rules are the game's own, UYA kept them): the speed
//                                        he carries in capped, braking (running's), its waits as long on every disc,
//                                        the throw's ways out (jump out once the wrench has gone, run out, throw again;
//                                        Responsive wrench's until 1.2.552); 1.2.554: the throw's start, from standing,
//                                        running or mid-combo with the crouch button held, blending in over 5 frames
//                                        (decisions: move/wrench.h)
//   Stick         Responsive movement     how far a push counts
//                 Modern stick response  gentle pushes walk him (its own file: stick_response.h)
//   Air           Responsive movement     his air speed from a jump's start (move/air.h), steering with the stick let go
//   Jumps         Jump height: UYA        the heights, and the double jump's push (numbers: uya.h; "Responsive jumps"
//                                        until 1.2.549, with the take-off, edge and ceiling parts)
//   Momentum      Jump momentum          speed kept into the double jump, out of a landing and through a hop on the
//                                        landing tick; standing instead of skidding on landing
//   Wrench        Responsive wrench       combo timing and remembered presses, the combo carrying on after a short
//                                        break (1.2.555), the swing's lock-on turn (the throw's too), the
//                                        hyper-strike's drive, rise and fall (decisions: move/wrench.h)
//   While firing  Responsive weapons     turning at the normal rate, double jumping, a standing throw giving way to
//                                        the stick
//
// The game's functions are hooked where they always were (game.cpp, extras.cpp): each hook decides which rule
// handles the tick (strafing's, these, the game's own) and asks these parts at the right moment. A part that steers
// the game's own code for a tick does it through steer.h. Each part asks its own switch (Config), so any one works
// with all the others off.
#ifndef OMNI_RAC1_ENHANCED_MOVES_H
#define OMNI_RAC1_ENHANCED_MOVES_H

#include <cstdint>

#include "openrac/mod.hpp"
#include "rac1/data/rac2_numbers.h"
#include "rac1/move/run.h"

namespace omni_controls::rac1::enhanced_moves {

// Which parts are on (game.cpp's settings pass fills it from the settings).
struct Config {
    // Responsive movement (uya_movement)
    bool running = false;     // speeding up, turning, stopping, the plain jump, the run animation's rate: UYA's
    bool air = false;         // his air speed from a jump's start: UYA's
    bool stick_push = false;  // how far the stick counts as pushed: UYA's
    bool air_steer = false;   // steering in the air with the stick let go: UYA's
    bool takeoff = false;     // the jump and running jump leave the ground at once: UYA's
    bool edge_jump = false;   // ...its part: UYA's time to jump after running off an edge (uya_edge_jump)
    bool jump_ceiling = false;  // ...its part: the double jump's push cut sooner under a ceiling (uya_double_jump_ceiling)
    bool water_jump = false;  // ...its part: UYA's jump out of the water, with its double jump and glide (uya_water_jump)
    float long_jump_steer = 0.0f;  // the packs' long jumps steered by the stick this far to either side of the way he took
                                   // off, radians; 0 not at all (pack_long_jump_steering, long_jump_steer)
    float long_jump_stiff = 0.0f;  // ...the steering stiffens toward its limit, 0..1 (long_jump_stiffness)
    float long_jump_brake_within = 0.7853982f;  // ...with the stick this near straight back, radians (long_jump_brake_within)
    float long_jump_brake = 0.0f;  // ...the stick pulled back slows the jump, 0..1 of the most (long_jump_brake)
    float turn_tight = 1.0f;  // his run's turn spring pulls this many times harder, its top turn as much faster (run_turn_tightness)
    float walk_start = 0.2f;  // his slowest walk, a share of his top speed (move_slowest_walk; 0.2 UYA's own)
    bool push_time = false;   // the double jump's push lasts as long on every disc: UYA's 0.13 s (vanilla PAL at 50 Hz
                              // pushes 0.2 s, NTSC 0.13 s)
    bool crouch_entry = false;  // UYA's crouch: the speed he carries into it capped at UYA's 7 u/s
    bool crouch_waits = false;  // ...its waits (standing up once let go, a pack jump) as long on every disc
    bool throw_exits = false;   // ...the throw's ways out (jump out once the wrench has gone, run out, throw again)
    bool throw_start = false;   // ...the throw's start: from standing, running or mid-combo, UYA's quicker blend in
    // Jump height: UYA (uya_jump_height): the jumps' heights and the double jump's push
    bool jumps = false;
    std::uint32_t item_available = 0;  // the game's unlocked-items bytes (addresses.h): the water jump's glide
    // Jump momentum (keep_momentum)
    bool momentum = false;
    // Responsive wrench (uya_wrench): the combo's timing and remembered presses, the swing's lock-on turn, the hyper-strike's
    // drive, rise and fall
    bool wrench = false;
    bool long_jump_strike = false;  // ...its part: Wrench breaks the packs' long jumps off with the hyper-strike
                                    // (long_jump_hyper_strike)
    bool high_jump_strike = false;  // ...and the packs' high jumps (high_jump_hyper_strike)
    // Responsive weapons (firing_fixes): moving while firing
    bool firing_turn = false;       // he turns at his normal rate while firing (not strafing)
    bool fire_double_jump = false;  // the jump button double jumps while firing
    bool throw_gives_way = false;   // a standing throw (state 0x23) ends for the pushed stick once thrown
    bool trace = false;
};

// The settings, each time they are read (game.cpp's settings pass, before extras::load).
void set(const Config& config);
const Config& config();
// Whether a part working in extras' hook of his movement is on (the stick push, the jumps, the air steering,
// momentum, the hyper-strike's rise and fall).
bool movement_on();

// The start: every piece of state back to nothing (the load test loads the mod several times).
void reset();
// The start, once the hooks are taken: the game's own entry for state changes (a standing throw giving way).
void connect(openrac::Mod& mod);

// His movement (Hero_UpdateMovement, extras' hook), before the game's: `on`, the movement parts on and he is there;
// `first`, the state's first tick; `strafe_landing`, on a jump's landing ticks while strafing (extras).
void before_movement(int st, bool on, bool first, bool strafe_landing, const omni_tick& t);
// ...and after it: the double jump's push and the hyper-strike's rise and fall.
void after_movement(const omni_tick& t);
// Hero_SteerPlanarVelocity: the step the game is given (UYA's with the stick let go in the air).
float air_steer_step(float step, const omni_tick& t);

// The jumps whose landing ticks are smoothed: the jump, the running jump, the double jump and the packs' high jumps.
bool landing_jump(int st);
// Landing while strafing (extras' planar_angle): with momentum kept, at his whole ground speed.
void landing_keeps_speed();
// The landing trace (Trace): from each landing, a line a tick for 30 ticks. Each tick, before his update.
void trace_landing(bool strafe_held, const omni_tick& t);

// Hero_EnterMoveState (extras' hook). Asked for the Heli-Pack's glide while firing where the double jump would do:
// he double jumps instead.
bool double_jump_instead(int32_t asked, const omni_tick& t);
// Asked to skid, landing from a jump with the stick let go: with momentum kept he stands instead...
bool stands_on_landing(int32_t asked);
// ...his slide cut as when he stops running, once the game has him standing.
void cut_landing_slide(const omni_tick& t);

// Around his transitions (extras' fire_jump_hide / fire_jump_restore): a standing throw giving way to the stick, and
// the firing flag and fire button hidden for a double jump while firing; put back before his items update.
void throw_gives_way();
// ...jumping out of the water: UYA's double jump or glide, which the game refuses there (before his state's update).
void water_jump_moves(const omni_tick& t);
// ...the packs' long jumps broken off with the hyper-strike, which the game refuses there.
void long_jump_strike(const omni_tick& t);
void hide_firing_for_double_jump(const omni_tick& t);
void restore_firing();

// ======== From game.cpp's hooks (on_hero_motion's tick: hk.tick; `strafing`: the mod's strafe this tick) ========

// Running. The run's memory and its share of speed this tick (the trace line shows them).
const omni_run_memory& run_memory();
float run_share();
// Each tick, just before his update: the share back to the whole (the run's turn sets it).
void begin_motion();
// Before his update: off the run the run's memory is forgotten; on it (running on), UYA's flags are kept from last
// tick's heading error, and the game's turnaround word follows them.
void run_forget();
void run_remember(const omni_run_view& v, const omni_tick& t);
// His turn (Hero_TurnToHeading) while running: UYA's spring, and the share of speed from the heading error.
omni_spring run_turn(const omni_run_view& v, const omni_tick& t);
// His speed (Hero_ApproachSpeed) while running: UYA's target and steps, scaled as `down` scales the game's brake (as
// another mod may have); strafing, with no heading error and the whole share.
omni_speed_step run_speed(omni_run_view v, bool strafing, float down, const omni_tick& t);
// His velocity (Hero_SetPlanarVelocity) while running: the way UYA moves him (the move yaw, or 99999: his facing).
float run_way();
// Before his transitions, a jump pressed while running: UYA's plain jump where it takes no running jump (strafing too,
// whatever the setting). Returns whether it steered the game.
bool plain_jump(float stick, bool strafing);
// ...no jump pressed: where UYA stops running, at once with no skid; strafing with the stick let go, still turning,
// no skid. `facing_gap`: his facing off the camera's. Returns whether it steered the game.
bool run_stop(float stick, bool strafing, float facing_gap, const omni_tick& t);
// The next tick's first hook (his animation advance): after a stop made above, the leftover speed capped as UYA does;
// the run animation at UYA's rate for his speed.
void after_stop(const omni_tick& t);
void run_animation_rate(bool playing);

// Air. A jump's first tick, before his update: UYA's air speed.
void jump_air_speed(int st, bool new_state, const omni_tick& t);

// Jumps. Before his transitions, running: past rac1's time to jump after leaving the ground, UYA's (he falls a little
// later and can still jump), shown to the game as rac1's last jumping tick.
void edge_jump(int st, const omni_tick& t);

// Momentum. A jump pressed on the very tick he lands, before take-off: his ground speed at least his flat speed.
void hop_keeps_speed();

// Crouching (UYA's crouch). On entering the crouch (extras' state-change hook, after the game's): the speed he carries
// in capped at UYA's.
void enter_crouch(const omni_tick& t);
// ...before his transitions, crouching: the time he has crouched shown to the game as it would count it at 60 a second,
// so its waits (standing up once let go, a pack jump) last as long on every disc.
void crouch_waits(int st, const omni_tick& t);

// ...the throw's start: the state the game asks for (extras' state-change hook, before the game's), UYA's throw where
// the game would swing with the crouch button held; and once in the throw (after the game's), its blend in UYA's.
int32_t throw_instead(int32_t asked);
void throw_started(int32_t asked, const omni_tick& t);

// Wrench. A swing the game is asked for (extras' state-change hook): UYA's combo carries on after a short break (the
// state before this one a swing, this one under 27 frames old). The game's own test (the previous control mode an
// attack's, the swing's frame under its record's limit) is shown that for its entry: `carry_on_before` before the
// game's entry, `carry_on_after` after it.
void carry_on_before(int32_t asked, const omni_tick& t);
void carry_on_after();

// Wrench. Before his transitions: UYA's timing for the combo and its remembered presses (Responsive wrench), and the
// throw's ways out (Responsive movement, UYA's crouch). Returns whether the game takes a Square on foot this tick (then
// a strafe flip mustn't add the crouch button), whatever the setting.
bool guide_wrench(int st, const omni_tick& t);
// His turn swinging, slamming or crouch-swinging: UYA's lock-on spring. Returns whether the turn is the wrench's (`s`,
// the game's spring, made UYA's where UYA turns otherwise).
bool wrench_turn(int st, omni_spring& s, const omni_tick& t);
// His speed in the hyper-strike: UYA keeps driving him forward while high up (the game only toward a target).
// Returns whether it drives, `drive` the speed.
bool slam_drives(int st, bool on_ice, float& drive, const omni_tick& t);

// While firing. His turn while firing, not strafing: the normal running rate, not the game's slowed one. Returns
// whether it changed `s`.
bool firing_turn(omni_spring& s, bool strafing, const omni_tick& t);

}  // namespace omni_controls::rac1::enhanced_moves

#endif  // OMNI_RAC1_ENHANCED_MOVES_H
