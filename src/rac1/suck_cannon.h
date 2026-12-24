// SPDX-License-Identifier: GPL-3.0-or-later
//
// "Modified Suck Cannon" (modified_suck_cannon; a setting again since 1.2.193, always on 1.2.159-1.2.192): an enemy fired
// from the Suck Cannon rides on a projectile of the mod's own (projectile.h). It flies straight where
// the gun points (the crosshair in the passive camera), or at the crosshair's enemy with crosshair targeting,
// with the game's reach, never homing on a target of the game's choosing, and keeps the turn it left
// the gun with (or, with suck_cannon_face_camera, faces the camera's way). A module of its own, so it can become a mod of its own later.
#ifndef OMNI_RAC1_SUCK_CANNON_H
#define OMNI_RAC1_SUCK_CANNON_H

#include "openrac/mod.hpp"
#include "rac1/data/addresses.h"
#include "rac1/debug_view.h"

#include <string>

namespace omni_controls::rac1::suck_cannon {

// Takes the Suck Cannon's update hook. False when this disc's moby update list isn't known (the
// setting then does nothing) or the hook is refused; `why` says which. `blast_on`: setting "Suck Cannon
// blast" (suck_cannon_blast): where a shot ends, the mod's blast (G1_SUCK_BLAST_NORMAL, gold
// G1_SUCK_BLAST_GOLD) hits what is around it, and the game's own gold blast is taken back. face_camera_on:
// setting "Modified Suck Cannon: fired enemies face the camera's way" (suck_cannon_face_camera): a fired
// enemy flies upright, its front the way the camera looked at the fire, never turning.
// shot.arc: "Modified Suck Cannon: fires in an arc" (suck_cannon_arc): it keeps its speed, falls, and is aimed
// up to land on the crosshair's enemy or point, or ahead of Ratchet; off, it flies straight along the gun's aim.
// shot.speed: "Modified Suck Cannon: shot speed (%)" (suck_cannon_speed), against the game's (1 = the game's).
// shot.range_burst: "Modified Suck Cannon: bursts at its range" (suck_cannon_range_burst): bursts in the air
// once over G1_SUCK_SHOT_REACH from Ratchet, as the game's own; off, only on what it hits.
// shot.direct_hit: "Modified Suck Cannon: direct hits hurt" (suck_cannon_direct_hit): what a shot hits is sent
// the game's own hit (G1_SUCK_SHOT_DAMAGE); off, only the blast hurts (owner 1.2.284).
// arc_line_on: Debug "Arc lines (Slash)" (arc_lines): the arc a shot fired now would fly (arc_lines; arc on only).
// infinite_on: Debug "Infinite Suck Cannon ammo (End)" (suck_infinite_ammo): while the End key has it on, a fired
// enemy goes back into the gun where its shot ends instead of bursting (recycle).
// pull_aim_on: setting "Suck Cannon pulls where the camera looks" (suck_cannon_pull_aim): in third person
// the pull aims up and down at the crosshair's point in the passive camera.
// shot.fired_pose: "Modified Suck Cannon: fired enemies leave in their flying pose" (suck_cannon_fired_pose): at the
// fire the game's 20-tick blend from the in-gun pose into the enemy's fired animation is ended at once.
// shot.spin: "Suck Cannon: fired enemies turn (turns a second)" (suck_cannon_spin_speed): how fast it turns in
// flight; shot.spin_way: "Suck Cannon: fired enemies turn" (suck_cannon_spin_way): what it turns round (SpinWay).
// How a fired enemy turns in flight: a line each in suck_cannon.cpp's k_spin_ways (the setting's value, its axis).
enum class SpinWay {
    kClockwise,    // "clockwise": round the camera's way, clockwise as the player sees it (owner, 1.2.625)
    kRollForward,  // "roll_forward": head over heels round its own left (owner, 1.2.292)
};
// The way a suck_cannon_spin_way value names (one not known: the default's, clockwise).
SpinWay spin_way_of(const std::string& value);

struct ShotSettings {
    bool arc = false;
    float speed = 1.0f;
    bool range_burst = false;
    bool direct_hit = true;
    bool fired_pose = false;
    float spin = 0.0f;  // suck_cannon_spin_speed: turns a second (0: none)
    SpinWay spin_way = SpinWay::kClockwise;  // suck_cannon_spin_way
};
// `on`: the setting. Its hook is taken at the start whatever it is (connect.h); called again when a setting changes
// while playing (the blast stays as the start had it: its hit watch is start-only). Returns whether it is on.
bool load(openrac::Mod& mod, bool on, bool trace, bool blast_on, bool face_camera_on,
          const ShotSettings& shot, bool arc_line_on, bool infinite_on, bool pull_aim_on, std::string& why);
// A shot in flight or bursting (a setting change waits for none: game.cpp's quiet moment).
bool busy();

// The pitch the pull was aimed at this tick by suck_cannon_pull_aim (false: the game's own; the
// Suck Cannon pull cone draws it).
bool pull_pitch(float& pitch);

// After the level's tick, before the picture: each shot in flight flies a tick and its enemy is put
// on it; a shot that ends is handed back to the game to burst.
void after_level_tick();

// Debug "Suck Cannon shot ball" (suck_shot_ball): a blue ball on each shot in flight (the projectile's
// point, where its enemy's body is centred), up to max into out; returns how many.
int shot_balls(debug_view::Sphere* out, int max);

// Debug "Suck Cannon arc line" (suck_arc_line): the arc a shot fired this tick would fly, as white lines
// at half opacity, up to max into out; returns how many (0 when the Suck Cannon isn't in his hand).
int arc_lines(debug_view::Line* out, int max);

}  // namespace omni_controls::rac1::suck_cannon

#endif  // OMNI_RAC1_SUCK_CANNON_H
