// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls's own parts, on top of the movement game.cpp gives (implemented in extras.cpp):
//   - pack jump: Stance gives the pack's long or high jump instead, and never crouches;
//   - when a Wrench press is a throw (the Strafe throw, strafe_throw.h; the Stance throw,
//     stance_throw.h; what they share, wrench_throw.h): he throws without stopping, on the ground and
//     in the air;
//   - the hooks of his movement and state changes, where the enhanced moves (enhanced_moves.h) do their parts.
// game.cpp calls the functions below from the hook points it shares (the pad, Ratchet's update and
// his velocity); extras takes the others (his whole update, his state changes and his movement)
// itself.
#ifndef OMNI_RAC1_EXTRAS_H
#define OMNI_RAC1_EXTRAS_H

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
    // (Momentum, the jumps, the stick push, the air steering, the hyper-strike's rise and fall, double jumping and a
    // standing throw giving way while firing: enhanced_moves.h's Config since 1.2.533.)
    bool double_jump_throw = false; // the Bomb Glove throws in the double jump (fire_jump_hide)
    bool grapple_quiet = false;     // the grapple's fire state refused, the rope still starts (grapple_quiet.h)
    bool pack_no_wait = false;       // the Thruster-Pack's long jump has no wait (Responsive movement's part, 1.2.666)
    bool pack_landing_jump = false;  // landing with Ready held and Jump just pressed is the pack's jump (the same)
    bool landing_flip = false;       // strafing, Jump on a landing tick flips again at once, as UYA (1.2.673)
    bool flip_landing = false;       // a flip's landing moves along the strafe's heading, as the jumps' (1.2.673)
    bool stance_combo = false;         // Stance never crouches; Stance + Wrench throws, Stance + Jump pack jumps
    // The Stance + Wrench throw's catch plays this many times as fast (1 = its own; built in since 1.2.527)
    float catch_speed = stance_throw::kCatchSpeed;
    bool trace = false;
};

// Reads the disc and the settings, and takes the hook points of its own. Returns whether any part
// is on, so game.cpp takes the shared hook points for it. Throws openrac::Error to refuse.
// Called again whenever a setting changes while playing (connect.h): its hooks were all taken at the start, each
// asking its part; a second call takes the new settings without resetting what is under way.
bool load(openrac::Mod& mod, const Config& config);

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

// Whether Stance's movement is on: Stance held, and not backpedalling in the strafe. The one test for every Stance
// movement (sprint, crouch stance / forward lean, pack jump): backpedalling, he moves and jumps
// as without Stance. The backpedal is the tag Backpedalling (game.cpp). Other files ask the tag StanceMoves,
// which this answers.
bool stance_moves();

// Whether a flip was chained on a landing since last asked (game.cpp gives it the strafe flip's drift and take-off).
bool took_landing_flip();

// Around Ratchet's animation advance (rac1.player.advance_animation): while the game's crouch
// throw plays a standing Stance throw, its own throw sound is kept quiet (the wrench already went).
// The Stance throw's own (stance_throw.h), given this file's time units.
void anim_before();
void anim_after();

}  // namespace omni_controls::rac1::extras

#endif  // OMNI_RAC1_EXTRAS_H
