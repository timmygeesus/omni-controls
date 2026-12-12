// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls's own parts, on top of the movement game.cpp gives (implemented in extras.cpp):
//   - no crouch: R1 gives the pack's long or high jump instead, and never crouches;
//   - L2 + Square throws the wrench without stopping, on the ground and in the air;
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

namespace omni_controls::rac1::extras {

// The settings of these parts.
struct Config {
    bool no_crouch = true;   // R1: the pack jumps, never the crouch
    bool quick_throw = true; // L2 + Square throws without stopping
    // Keep momentum in jumps: landing while strafing keeps the speed, and the double jump keeps the
    // jump's air speed. Off: Up Your Arsenal's own (a landing cuts the speed, the double jump is
    // slower in the air).
    bool keep_momentum = true;
    bool fire_double_jump = false;  // X double jumps while firing (enter_move_state)
    bool uya_jumps = true;   // Up Your Arsenal's jump heights
    bool uya_jumps_need_heli = false;  // ...only once the Heli-Pack is unlocked
    std::uint32_t item_available = 0;  // the game's unlocked-items bytes (addresses.h)
    bool uya_slam = true;    // Up Your Arsenal's tick counts for the hyper-strike's rise and fall
    // UYA-vs-rac1 changes (each its own setting; HANDOFF.md "UYA changes" lists them):
    bool uya_stick = true;         // uya_stick: UYA's stick push, (biggest axis + length) / 2
    bool uya_air_steer = true;     // uya_air_steer: UYA's air steering with the stick let go
    bool r1_combo = false;         // r1_combo: R1 never crouches; R1 + Square throws, R1 + X pack jumps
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

}  // namespace omni_controls::rac1::extras

#endif  // G1_UYA_MOVEMENT_EXTRAS_H
