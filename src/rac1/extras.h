// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls's own parts, on top of the movement game.cpp gives (implemented in extras.cpp):
//   - no crouch: R1 gives the pack's long or high jump instead, and never crouches;
//   - strafe + Square throws the wrench without stopping, on the ground and in the air;
//   - keeping momentum in jumps (the strafe landing and the double jump), and full speed from most
//     of a push;
//   - Up Your Arsenal's jump heights (uya.h).
// game.cpp calls the functions below from the hook points it shares (the pad, Ratchet's update and
// his velocity); extras takes the others (his whole update, his state changes and his movement)
// itself.
#ifndef G1_UYA_MOVEMENT_EXTRAS_H
#define G1_UYA_MOVEMENT_EXTRAS_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"
#include "rac1/bindings.h"

namespace omni_controls::rac1::extras {

// The R1 + Square throw's speeds, the same standing (the game's crouch throw, extras.cpp) and
// moving (the throw on his upper body, throw_swing.cpp); the waiting loop always plays at its own.
constexpr float THROW_WINDUP_SPEED = 1.5f;  // the wind-up and throw: this many times as fast
constexpr float THROW_CATCH_SPEED = 1.5f;   // the catch, by default (the manifest's slider: 150)

// The settings of these parts.
struct Config {
    bool no_crouch = true;   // R1: the pack jumps, never the crouch
    bool quick_throw = true; // strafe + Square throws without stopping (the strafe's button + Square)
    Bindings buttons;  // the mod's actions' buttons (game.cpp's opt.buttons, bindings.h)
    // Keep momentum in jumps: landing while strafing keeps the speed, and the double jump keeps the
    // jump's air speed. Off: Up Your Arsenal's own (a landing cuts the speed, the double jump is
    // slower in the air).
    bool keep_momentum = true;
    bool fire_double_jump = false;  // X double jumps while firing (enter_move_state)
    bool double_jump_throw = false; // the Bomb Glove throws in the double jump (fire_jump_hide)
    bool throw_gives_way = false;   // a standing throw (state 0x23) ends for the pushed stick once thrown
    bool uya_jumps = true;   // Up Your Arsenal's jump heights
    bool uya_jumps_need_heli = false;  // ...only once the Heli-Pack is unlocked
    std::uint32_t item_available = 0;  // the game's unlocked-items bytes (addresses.h)
    bool uya_slam = true;    // Up Your Arsenal's tick counts for the hyper-strike's rise and fall
    // UYA-vs-rac1 changes (each its own setting; HANDOFF.md "UYA changes" lists them):
    bool uya_stick = true;         // uya_stick: UYA's stick push, (biggest axis + length) / 2
    bool uya_air_steer = true;     // uya_air_steer: UYA's air steering with the stick let go
    bool r1_combo = false;         // r1_combo: R1 never crouches; R1 + Square throws, R1 + X pack jumps
    // quick_select_time_freeze: with the quick select open he keeps the stick he had as Triangle
    // went down (off: the mod leaves the Quick Select as the game has it).
    bool qs_keep_moving = true;
    // r1_throw_catch_speed: the R1 + Square throw's catch plays this many times as fast (1 = its own)
    float catch_speed = THROW_CATCH_SPEED;
    bool trace = false;
};

// Reads the disc and the settings, and takes the hook points of its own. Returns whether any part
// is on, so game.cpp takes the shared hook points for it. Throws openrac::Error to refuse.
bool load(openrac::Mod& mod, const Config& config);

// Whether any part is on (after load).
bool any();

// The first pad's poll (rac1.pad.process_report): before the game's, everything changed goes
// back; after it (and after the strafe's own changes), the player's R1 and R2 are read.
void pad_before();
void pad_after();

// The Quick Select ring is up (its update masks his input, or it is still closing). Other files ask
// the tag InQuickSelect (tags.h), which this answers.
bool quick_select_busy();

// After Ratchet's motion update (rac1.player.update_motion_input), before the game picks his next
// state: R1 and R2 hidden, the throw and the pack jump set up.
void after_motion_input();
// Double jump while firing: hides the firing flag for his transitions alone, and puts it back.
void fire_jump_hide();
void fire_jump_restore();


// Ratchet's velocity (rac1.player.set_planar_velocity): returns the angle to move along, the one
// given or, landing while strafing, the stick's as in Up Your Arsenal (and with momentum kept, at
// his whole speed).
float planar_angle(float angle);

// A line for the mod's log: which parts are on.
std::string describe();

// Whether the player holds R1 on the first pad right now (read from the raw report, before the mod
// hides R1 from the game). For R1's throws; R1's movement asks r1_moves().
bool r1_held();

// Whether R1's movement is on: R1 held, and not backpedalling in the strafe. The one test for every R1
// movement (sprint, crouch stance / forward lean, pack jump): backpedalling, he moves and jumps
// as without R1. The backpedal is the tag Backpedalling (game.cpp). Other files ask the tag R1Moves,
// which this answers.
bool r1_moves();

// Around Ratchet's animation advance (rac1.player.advance_animation): while the game's crouch
// throw plays a standing R1 + Square, its own throw sound is kept quiet (the wrench already went).
void anim_before();
void anim_after();

// Whether a stationary swing can continue and whether its R1 + Square throw was requested.
bool standing_for_wrench_swing();
enum class R1Throw { none, standing, moving };
R1Throw r1_throw_this_tick();

}  // namespace omni_controls::rac1::extras

#endif  // G1_UYA_MOVEMENT_EXTRAS_H
