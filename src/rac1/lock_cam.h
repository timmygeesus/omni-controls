// SPDX-License-Identifier: GPL-3.0-or-later
//
// Crosshairs while strafing, implemented in lock_cam.cpp. While L2 strafes, the game's own camera
// is the strafe camera as it always was; the weapon in hand shows its first-person crosshair, and
// the guns aim at the middle of the screen.
#ifndef UYA_MOVEMENT_LOCK_CAM_H
#define UYA_MOVEMENT_LOCK_CAM_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::lock_cam {

// Sets the mod, the trace and this disc's hero; and, each tick, this level's reticle queue.
void load(openrac::Mod& mod, bool trace, openrac::gaddr hero, const char* moby_point_fn);
void set_reticle_queue(openrac::gaddr reticle_queue);
// The view on the screen when a mod's camera is shown (the strafing camera's held aim), or null:
// the guns aim along its middle instead of the game's own camera's.
void set_view(const openrac_camera* view);

// The game's frame scale (g_frame_scale), each tick: the Devastator's crosshair turns by it.
void set_frame_scale(float frame_scale);

// Says, each hero tick, whether L2 strafes now with the crosshairs on (the aiming's mode).
void set_on(bool on);
bool on();

// Whether the crosshair is drawn (setting lock_camera). Aiming does not depend on it.
void set_draw(bool draw);

// Target reticles (setting target_reticles): 0 shown (the game's), 1 hidden (the lock-on stays,
// its green markers go), 2 off (no lock-on: game.cpp takes the target picks; and no markers).
void set_reticles(int mode);

// After the level's tick, before the picture: with the reticles hidden or off, the green target
// markers (Blaster 0x26, R.Y.N.O. 0x23, Devastator 0x27, placed, 0xFF0FFF0F) leave the reticle
// queue. With them off, the Devastator's missiles (class 0x99) also lose their targets.
void after_level_tick();

// Aiming (UYA's aim_bend_to_point: guns fire from their muzzle at the point under the crosshair).
// aim_begin, around the hero's item update, turns his rotation rows (hero +0x640, which rac1's guns
// fire along) to the crosshair's point for the guns that shoot along it, and queues the weapon's
// own first-person crosshair (as its L1 view shows it). aim_end puts his rows back.
void aim_begin();

// This tick's aim, for the trace's tick line (empty when not aiming).
const std::string& note();
void aim_end();

// The L2 + Square wrench throw under the lock-strafe camera: set_game_camera gives gCameraLvl
// (each camera update); throw_aim_begin, on the throw's tick, points the game's aimed throw at the
// crosshair's point; throw_aim_end, after his update, puts the camera's angles back.
void set_game_camera(openrac::gaddr game_camera);
void throw_aim_begin();
// R1 + Square: the aimed throw flies level along his facing (no camera needed).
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
    bool along_camera = false;    // too close or behind: fired along the camera instead
    bool capped = false;          // bent the full 80 degrees from his facing
    float cam_up[3] = {0, 0, 1};  // the camera's up, to size the laser's spheres in the world
};
void set_probe(bool on);
std::uint32_t aim_ticks();                // counts hero ticks (set_on is called once a tick)
const AimRecord& last_aim();              // guns or the wrench in hand, or just the aim point


}  // namespace omni_controls::rac1::lock_cam

#endif  // UYA_MOVEMENT_LOCK_CAM_H
