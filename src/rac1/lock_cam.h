// SPDX-License-Identifier: GPL-3.0-or-later
//
// Crosshairs and aiming at the screen's middle, implemented in lock_cam.cpp. In the passive camera (tag
// PassiveCamera) the weapon in hand shows its first-person crosshair, and the guns aim at the middle of
// the screen (owner, 1.2.307: they belong to the passive camera, not to strafing).
#ifndef UYA_MOVEMENT_LOCK_CAM_H
#define UYA_MOVEMENT_LOCK_CAM_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"
#include "rac1/data/addresses.h"
#include "rac1/debug_view.h"

namespace omni_controls::rac1::lock_cam {

// Sets the mod, the trace and this disc's addresses; and, each tick, this level's reticle queue.
void load(openrac::Mod& mod, bool trace, const omni_disc& disc);
void set_reticle_queue(openrac::gaddr reticle_queue);
// The view on the screen when a mod's camera is shown (the strafing camera's held aim), or null:
// the guns aim along its middle instead of the game's own camera's.
void set_view(const openrac_camera* view);

// The game's frame scale (g_frame_scale), each tick: the Devastator's crosshair turns by it.
void set_frame_scale(float frame_scale);

// Says, each hero tick, whether the strafe mode is up (game.cpp's in_strafe_mode: its button held,
// its view on, whatever the button) with the passive camera or the crosshairs: the aiming's mode.
// With the crosshair targeting on (it needs the passive camera) this is the passive camera.
void set_on(bool on);

// Target reticles (setting target_reticles): 0 shown (the game's), 1 hidden (the lock-on stays,
// its green markers go), 2 off (no lock-on: game.cpp takes the target picks; and no markers).
void set_reticles(int mode);

// "Auto-aim on the crosshair's enemy" (setting crosshair_targeting): in the passive camera, the weapons
// marked G1_MARK_CROSSHAIR_TARGET (data/weapons.h: the Blaster, the Devastator) target only the enemy
// the crosshair is on within their reach (the red crosshair's test), never the game's own picks.
void set_crosshair_targeting(bool on);

// Debug "Suck Cannon laser marker" (suck_laser_marker): in the passive camera, with the Suck Cannon in hand, its
// crosshair again for where the invisible laser ends, sized by its distance.
void set_laser_marker(bool on);
// The homing rule (with the crosshair targeting on, reticles not off): a weapon homes only on the enemy
// its green marker was drawn on this tick, else on nothing.
// In the Blaster's target pick (game.cpp's hook): true when the mod picks now, with its pick in
// target (0: none, the shot goes where the crosshair is): the crosshair's enemy in the passive camera with
// the reticles shown; none with them hidden (no marker shows). Else the game's own, which it marks.
bool crosshair_target(openrac::gaddr& target);
// A weapon that homes (the Suck Cannon): the enemy its green marker was drawn on this tick (0: none),
// and where on it weapons aim (its aim height, over its place).
openrac::gaddr crosshair_target_enemy(float& height);
// Where on a moby weapons aim: its aim height over its place (its target record's, else
// G1_TARGET_HEIGHT_DEFAULT).
float aim_height(openrac::gaddr o);
// The pitch from `from` to the crosshair's point (the shared aiming rule, crosshair_point, within range),
// measured as the game measures a pitch to a point: atan2 of the height gap over the whole distance.
// False when there is no camera view.
bool crosshair_pitch(const float from[3], float range, float& pitch);
// The crosshair's point itself (the shared aiming rule, crosshair_point, from `from` within range): where
// the invisible laser from the middle of the screen meets something, else its end. False when there is
// no camera view (the passive camera's view, else OpenRAC's camera).
bool crosshair_aim_point(const float from[3], float range, float out[3]);
// The view the crosshair's line goes through (from its eye along its forward): the passive camera's view, else OpenRAC's
// camera. False when there is none.
bool crosshair_view(openrac_camera& out);
// The crosshair's aim within an item's reach (its line in data/weapons.h, gold or not), from his middle: where the
// line from the middle of the screen first meets something (hit), else its end; and the live enemy it meets there
// (0: none). The same answer as the red crosshair's and the crosshair targeting's "which enemy is the crosshair on":
// a later per-weapon lock-on cone belongs in it. False: no camera view, or the item has no reach.
struct CrosshairAim {
    float point[3] = {0.0f, 0.0f, 0.0f};
    bool hit = false;
    openrac::gaddr enemy = 0;
};
bool crosshair_aim(int item_id, CrosshairAim& out);
// The lock-on cone (the shared rule, owner 1.2.473): the live enemies the item's crosshair locks on to, nearest the
// crosshair's line first, up to `max` into `out` (and, with `off`, each one's angle off the line, radians); returns
// how many. The cone is the item's line in data/weapons.h (g1_cone, degrees from the screen's middle): 0, the line
// alone (the red crosshair's enemy, crosshair_aim); else every live enemy whose bounding sphere comes within the
// cone of the line from the eye, within the item's reach from his middle, with no level face between the eye and
// it (G1_CONE_WALL_SLACK). The same on any screen's shape.
int cone_enemies(int item_id, openrac::gaddr* out, int max, float* off = nullptr);
// "Easier aim on a controller" (controller_aim_cone, owner 1.2.478): on a controller (game::on_controller) each item's
// cone is its line's pad_cone (the Blaster, Devastator and Suck Cannon 5 degrees, the R.Y.N.O. its own 30), else its
// cone. A weapon with a cone has its red crosshair and its crosshair targeting on the cone's first enemy
// (crosshair_enemy).
void set_pad_cone(bool on);
// "Suck Cannon aims like the Blaster" (suck_cannon_facing_aim, owner 1.2.481): outside strafing a weapon whose line
// says G1_OUTSIDE_FACING (the Suck Cannon) gets the Blaster's pick as a rule: its green marker on the nearest enemy
// within 9 degrees of its heading and its reach, in sight, and it homes on it (crosshair_target_enemy).
void set_facing_aim(bool on);
// Debug view "Lock-on cone" (setting lock_on_cone): the cone of the item in his hand as lines (rings along it and its
// sides, green), from just ahead of the eye to as far as it reaches; none when the item has no cone (0).
int cone_lines(debug_view::Line* out, int max);

// Whether the item is its gold version (the disc's weapon_gold flags; not known on this disc: no).
bool item_gold(int id);
// The gun's muzzle: its model's point 0 (Moby_GetJointWorldPos), as the weapons ask it. False if
// it can't be asked.
bool muzzle_point(openrac::gaddr gun, float out[3]);
// The moby in slot `slot` among the level's live ones, or 0.
openrac::gaddr moby_in_slot(int slot);
// A moby's bounding sphere (OMNI_MOBY_BSPHERE, in world units). False when it doesn't read as one round it (radius not
// within 0.01..100, or its centre 10 or more from its place): then its place, radius 0.5.
bool moby_sphere(openrac::gaddr o, float centre[3], float& radius);
// The live mobys weapons may aim at (is_aim_target, not dead) whose bounding sphere meets the sphere
// (centre, radius), up to max into out; returns how many.
int aim_targets_in_sphere(const float centre[3], float radius, openrac::gaddr* out, int max);
// Whether a moby is a live enemy (is_enemy, not dead): the red crosshair's test.
bool live_enemy(openrac::gaddr o);
// A weapon that looks for its own lock-on (G1_LOOKS_FOR_OWN_LOCK) reports its own lock-on this tick (before the crosshair's tick, which uses
// it once): its crosshair is red while it is on.
void note_own_lock(bool on);
// Whether the homing rule is in force: the setting on and strafing (owner 1.2.481: outside strafing the weapons
// target as the original game does). The gold Devastator's missiles then pick no new targets of their own: nothing
// marks them.
bool homing_rule_on();

// After the level's tick, before the picture: with the reticles hidden or off, the green target
// markers (Blaster 0x26, R.Y.N.O. 0x23, Devastator 0x27, placed, 0xFF0FFF0F) leave the reticle
// queue. With them off, the Devastator's missiles (class 0x99) also lose their targets.
void after_level_tick();

// The Hit spheres view: each live enemy's bounding sphere, up to max into out; returns how many.
int enemy_spheres(debug_view::Sphere* out, int max);

// In a level tick that was held (the Quick Select pause): queues the strafing crosshair again, as
// aim_begin would, so it stays on screen.
void crosshair_held();

// Aiming (UYA's aim_bend_to_point: guns fire from their muzzle at the point under the crosshair).
// aim_begin, around the hero's item update, turns his rotation rows (hero +0x640, which rac1's guns
// fire along) to the crosshair's point for the guns that shoot along it, and has crosshair.cpp
// queue the weapon's own first-person crosshair (as its L1 view shows it). aim_end puts his rows
// back.
void aim_begin();

// This tick's aim, for the trace's tick line (empty when not aiming).
const std::string& note();
void aim_end();

// The strafe + Square wrench throw under the passive camera: set_game_camera gives gCameraLvl
// (each camera update); throw_aim_begin, on the throw's tick, points the game's aimed throw at the
// crosshair's point; throw_aim_end, after his update, puts the camera's angles back.
void set_game_camera(openrac::gaddr game_camera);
void throw_aim_begin();
// Stance + Wrench: the aimed throw flies level along his facing (no camera needed).
void throw_aim_facing();
void throw_aim_end();

// Each tick: after a throw, logs how far the wrench flew (trace only).
void throw_track();

// ---- For the debug aim laser (debug_view.cpp) ----
// What the aiming worked out, kept for drawing. Recorded only while set_probe(true).
struct AimRecord {
    std::uint32_t tick = 0;       // aim_ticks() when recorded
    bool valid = false;
    float aim_point[3] = {0, 0, 0};  // where the crosshair's line ends: what it hit, or 80 units out
    const char* hit = "none";     // "level", "moby" (an enemy or object), "none", or "reach" (wrench)
    bool shot = false;            // a shot line was worked out (a crosshair gun, or the wrench)
    bool wrench = false;          // it is the wrench's throw (drawn yellow)
    float from[3] = {0, 0, 0};    // where the shot leaves
    const char* from_kind = "";   // "gun"/"hand", or "feet" when the hand's place looked wrong
    float to[3] = {0, 0, 0};      // where the shot is pointed
    bool capped = false;          // bent the full 80 degrees from his facing
    float cam_up[3] = {0, 0, 1};  // the camera's up, to size the laser's spheres in the world
};
void set_probe(bool on);
std::uint32_t aim_ticks();                // counts hero ticks (set_on is called once a tick)
const AimRecord& last_aim();              // guns or the wrench in hand, or just the aim point


}  // namespace omni_controls::rac1::lock_cam

#endif  // UYA_MOVEMENT_LOCK_CAM_H
