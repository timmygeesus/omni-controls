// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls's own parts, on top of the movement game.cpp gives (implemented in extras.cpp):
//   - pack jump: Stance gives the pack's long or high jump instead, and never crouches;
//   - when a Wrench press is a throw (the Strafe throw, strafe_throw.h; the Stance throw,
//     stance_throw.h; what they share, wrench_throw.h): he throws without stopping, on the ground and
//     in the air;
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
#include "rac1/modes.h"
#include "rac1/stance_throw.h"

namespace omni_controls::rac1::extras {

// The settings of these parts.
struct Config {
    bool stance_pack_jump = true;   // Stance: the pack jumps, never the crouch
    bool quick_throw = true; // strafe + Square throws without stopping (the strafe's button + Square)
    Bindings buttons;  // the mod's actions' buttons (game.cpp's opt.buttons, bindings.h)
    // When each block is on (game.cpp's opt.modes, modes.h): the strafe throw is the aiming block's, the
    // strafe landing the movement block's
    modes::ModeRules modes = modes::k_strafe_held;
    // Keep momentum in jumps: landing while strafing keeps the speed, and the double jump keeps the
    // jump's air speed. Off: Up Your Arsenal's own (a landing cuts the speed, the double jump is
    // slower in the air).
    bool keep_momentum = true;
    bool fire_double_jump = false;  // X double jumps while firing (enter_move_state)
    bool double_jump_throw = false; // the Bomb Glove throws in the double jump (fire_jump_hide)
    bool throw_gives_way = false;   // a standing throw (state 0x23) ends for the pushed stick once thrown
    bool grapple_quiet = false;     // the grapple's fire state refused, the rope still starts (grapple_quiet.h)
    bool uya_jumps = true;   // Up Your Arsenal's jump heights
    bool uya_jumps_need_heli = false;  // ...only once the Heli-Pack is unlocked
    std::uint32_t item_available = 0;  // the game's unlocked-items bytes (addresses.h)
    bool uya_slam = true;    // Up Your Arsenal's tick counts for the hyper-strike's rise and fall
    // UYA-vs-rac1 changes (each its own setting; HANDOFF.md "UYA changes" lists them):
    bool uya_stick = true;         // uya_stick: UYA's stick push, (biggest axis + length) / 2
    bool uya_air_steer = true;     // uya_air_steer: UYA's air steering with the stick let go
    bool stance_combo = false;         // Stance never crouches; Stance + Wrench throws, Stance + Jump pack jumps
    // quick_select_time_freeze: with the quick select open he keeps the stick he had as Triangle
    // went down (off: the mod leaves the Quick Select as the game has it).
    bool qs_keep_moving = true;
    // r1_throw_catch_speed: the Stance + Wrench throw's catch plays this many times as fast (1 = its own)
    float catch_speed = stance_throw::kCatchSpeed;
    bool trace = false;
};

// Reads the disc and the settings, and takes the hook points of its own. Returns whether any part
// is on, so game.cpp takes the shared hook points for it. Throws openrac::Error to refuse.
bool load(openrac::Mod& mod, const Config& config);

// Whether any part is on (after load).
bool any();

// The first pad's poll (rac1.pad.process_report): before the game's, everything changed goes
// back; after it (and after the strafe's own changes), the player's Stance and crouch buttons are read.
void pad_before();
void pad_after();

// The Quick Select ring is up (its update masks his input, or it is still closing). Other files ask
// the tag InQuickSelect (tags.h), which this answers.
bool quick_select_busy();

// After Ratchet's motion update (rac1.player.update_motion_input), before the game picks his next
// state: the crouch buttons hidden, the throw and the pack jump set up.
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

// Whether the player holds Stance on the first pad right now (read from the raw report, before the mod
// hides it from the game). For Stance's throws; Stance's movement asks stance_moves().
bool stance_held();

// Whether Stance's movement is on: Stance held, and not backpedalling in the strafe. The one test for every Stance
// movement (sprint, crouch stance / forward lean, pack jump): backpedalling, he moves and jumps
// as without Stance. The backpedal is the tag Backpedalling (game.cpp). Other files ask the tag StanceMoves,
// which this answers.
bool stance_moves();

// Around Ratchet's animation advance (rac1.player.advance_animation): while the game's crouch
// throw plays a standing Stance throw, its own throw sound is kept quiet (the wrench already went).
// The Stance throw's own (stance_throw.h), given this file's time units.
void anim_before();
void anim_after();

}  // namespace omni_controls::rac1::extras

#endif  // G1_UYA_MOVEMENT_EXTRAS_H
