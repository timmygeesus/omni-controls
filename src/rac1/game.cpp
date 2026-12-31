// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls, first game: the hook layer. The movement decisions themselves are plain functions
// in move/ (run, air, strafe, camera, wrench) with no game memory; this file reads the game into
// them and writes back what they decide. Addresses: data/addresses.h; hero/pad offsets: data/memory.h.
//
// One tick, in hook order:
//   pad report        undo last tick's pad and camera edits; hide the strafe and shoot buttons from the hero code while the
//                     strafe owns them; Shoot
//   animation         undo last tick's hero edits; cap the speed after a mod-made stop; UYA's run
//                     rate; the backwards walk/run
//   hero update       before: the tick's numbers, the flip's drift, the jump's air speed, the run's
//                     memory. Inside: the turn, the speed and the velocity hooks give UYA's numbers.
//                     After: the hip twist, then one-tick edits that make the game's own transitions
//                     pick UYA's outcome (stops, jumps, flips, wrench timing)
//   Active Camera (Vanilla)     the strafe's camera requests and the stick's turn speed
#ifdef _WIN32
// Only this one Windows call: windows.h's macros (near, far, small...) would clash with names here.
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*,
                                                                               unsigned long);
#endif
#include "rac1/game.h"
#include "rac1/aim_assist.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

#include "openrac/games/rac1.hpp"
#include "rac1/move/air.h"
#include "rac1/move/camera.h"
#include "rac1/data/addresses.h"
#include "rac1/bindings.h"
#include "rac1/debug_view.h"
#include "rac1/enhanced_moves.h"
#include "rac1/steer.h"
#include "rac1/extras.h"
#include "rac1/game_access.h"
#include "rac1/other_cameras.h"
#include "rac1/gold_switch.h"
#include "rac1/move/pad.h"
#include "rac1/move/run.h"
#include "rac1/data/memory.h"
#include "rac1/data/weapons.h"
#include "rac1/crosshair.h"
#include "rac1/camera_tuning.h"
#include "rac1/connect.h"
#include "rac1/key_bindings.h"
#include "rac1/recorder_link.h"
#include "rac1/stick_response.h"
#include "rac1/mouse_aim.h"
#include "rac1/prompt_text.h"
#include "rac1/shoot.h"
#include "rac1/overlay.h"
#include "rac1/keeps_target.h"
#include "rac1/ryno.h"
#include "rac1/thruster_flames.h"
#include "rac1/water_jump_fish.h"
#include "rac1/world_markers.h"
#include "rac1/settings_menu.h"
#include "rac1/lock_cam.h"
#include "rac1/skeleton.h"
#include "rac1/suck_cannon.h"
#include "rac1/bomb_glove.h"
#include "rac1/gloves.h"
#include "rac1/lob.h"
#include "rac1/suck_cone.h"
#include "rac1/glide_hold.h"
#include "rac1/triggers.h"
#include "rac1/trigger_tuning.h"
#include "rac1/grapple_quiet.h"
#include "rac1/camera_style.h"
#include "rac1/modes.h"
#include "rac1/strafe_input.h"
#include "rac1/tags.h"
#include "rac1/demo_idle.h"
#include "rac1/move/strafe.h"
#include "rac1/move/up_frame.h"
#include "rac1/move/view_ease.h"
#include "rac1/throw_swing.h"
#include "rac1/uya.h"
#include "rac1/move/wrench.h"
#include "rac1/developer_link.h"
#include "rac1/move/angles.h"
#include "settings_table.h"  // made by tools/make_settings_table.py: the developer settings' values

namespace omni_controls::rac1 {

namespace {

using openrac::gaddr;
namespace hp = openrac::rac1;

// What the settings switched on, read by each settings pass (configure; see "Setting groups" in read_options).
struct Options {
    // Movement
    // (Responsive movement, Jump momentum, Responsive wrench: enhanced_moves.h's Config since 1.2.533.)
    bool free_fire = false;     // firing doesn't lock the camera or slow the turn
    // Strafe
    bool strafe_on = false;     // the strafe is on (uya_strafe)
    Bindings buttons;           // the mod's actions' buttons (bindings.h): the one place a keybind would set them
    // When each block is on (modes.h): the one place a setting would choose another way to play
    modes::ModeRules modes = modes::k_strafe_held;
    bool strafe_toggle = false;  // Strafe is pressed on and off, not held (strafe_input.cpp)
    bool flips = true;
    // Strafe flips' parts as UYA's (1.2.673), each needing Strafe flips:
    bool flip_chain = false;      // Jump just before or on landing while strafing flips again at once
    bool flip_landing = false;    // a flip's landing moves him along the strafe's heading, as the jumps'
    bool flip_air = false;        // ...chained while he has been off the ground a little longer, as UYA (1.2.679)
    bool crouch_flip_takeoff = false;  // Classic crouch: the crouch's flip leaves the ground on its first frame, as UYA (1.2.690)
    bool jump_crouch_window = false;   // Classic crouch: Jump, then the crouch, is the pack's long jump only in UYA's time (1.2.690)
    bool wrench_free = false;           // the wrench in hand isn't in the strafing mode (launcher, 1.2.693)
    bool strafe_swing_forward = false;  // strafing, a wrench swing keeps facing the view (1.2.691)
    bool flip_drift_any = false;  // a flip begun any way while strafing (the crouch's) drifts as the strafe flip
    // passive camera and aiming (lock_cam.cpp)
    bool mods_camera = false;      // UYA's passive camera
    bool aim_camera = true;     // "Aim camera" (1.2.375): aiming (crosshair, over the shoulder) while strafing
    bool passive_look = false;  // Camera "Passive" (1.2.375): not aiming, the stick turns it as aiming does, no helpers
    bool one_camera = false;    // ...written into the game's own camera (off if its hook is missing)
    bool lock_camera = false;   // crosshairs drawn in the strafe mode
    bool crosshair_grow = false;  // ...growing in when they appear
    int fallback_crosshair = G1_FALLBACK_OFF;  // ...the weapons the game gives none: the item whose crosshair they show
    bool crosshair_enemy_colour = false;  // ...white, red on an enemy
    bool crosshair_browser = false;       // Debug: , and . show each of the game's crosshairs
    bool hit_spheres = false;             // Debug: each enemy's lock-on sphere drawn (with lock_cone)
    bool shot_ball = false;               // Debug: a blue ball on each Suck Cannon shot
    bool suck_cone = false;               // Debug: the Suck Cannon's pull cone drawn
    bool lock_cone = false;               // Debug: the lock-on cone of the item in hand drawn
    bool suck_laser_marker = false;       // Experimental: the Suck Cannon's distance crosshair, where the laser ends (passive camera)
    bool arc_line = false;                // Debug: the lobbing weapons' arcs drawn (Slash)
    bool suck_infinite = false;           // Debug: infinite Suck Cannon ammo on the End key
    lock_cam::Reticles reticles = lock_cam::Reticles::Shown;  // target reticles (lock_cam.h)
    bool crosshair_targeting = false;  // any weapon's auto-aim on the crosshair's enemy only (the three below)
    bool blaster_crosshair_aim = false;     // ...the Blaster's (Modified Blaster)
    bool devastator_crosshair_aim = false;  // ...the Devastator's (Modified Devastator)
    bool suck_crosshair_aim = false;        // ...the Suck Cannon's (Modified Suck Cannon)
    bool target_objects = false;       // Target crates and buttons (lock_cam's live_target)
    float crosshair_size = 1.0f;       // "Crosshair size (%)", 1 = vanilla (world_markers::set_crosshair_size)
    float crosshair_opacity = 1.0f;    // "Crosshair opacity (%)", 0..1 (world_markers::set_opacity)
    float reticle_opacity = 1.0f;      // "Reticle opacity (%)", 0..1
    float faint_opacity = 1.0f;        // "Out-of-ammo crosshair (%)", 0..1 of the crosshair opacity (crosshair.cpp; 1 off)
    float mouse_cone = 0.0f;           // Mouse lock-on cone, degrees (lock_cam set_cones)
    float pad_cone = 0.0f;             // Controller lock-on cone, degrees
    bool suck_straight = false;  // the Suck Cannon's fired enemies fly straight, no target, no tumble
    bool suck_facing = false;    // ...and outside strafing it aims as the game's Blaster (lock_cam facing rule)
    bool suck_blast = false;     // ...and its shots' burst blasts what is around it (gold: twice as strong)
    bool suck_face_camera = false;  // ...and its fired enemies face the camera's way
    suck_cannon::ShotSettings suck_shot;  // ...and its shot's arc, speed, and burst at its range
    bool suck_pull_aim = false;  // ...and its pull aims up and down where the camera looks
    bool bomb_glove = false;     // Modified Bomb Glove (bomb_glove.cpp)
    bool ryno_front = false;     // R.Y.N.O. fires only at what you see (ryno.cpp)
    bool ryno_marks = false;     // R.Y.N.O. marks every target (ryno.cpp)
    bool ryno_hold = false;      // R.Y.N.O. locks on when you fire (ryno.cpp)
    bool ryno_beep = false;      // R.Y.N.O. marker beep (ryno.cpp, menu_sound.cpp)
    bool ryno_sight = false;     // R.Y.N.O. only at enemies you can see (ryno.cpp)
    bool markers_on_enemies = false;  // Green markers stay on their enemies (world_markers.cpp)
    bool keeps_target = false;   // Devastator keeps its target (keeps_target.cpp)
    bool bomb_glove_crosshair = false;  // ...its aim: Crosshair, else Floor (bomb_glove_aim)
    bool glove_at_once = false;  // Gloves throw instantly (gloves.cpp)
    bool glove_passive_camera = false;  // Gloves aim with the passive camera (gloves.cpp)
    bool glove_no_classic_lock = false;  // Gloves: no lock-on in the Active Camera (Vanilla) (gloves.cpp)
    bool gloves = false;         // gloves.cpp runs
    bool gold_switch = false;    // Debug: the , key turns the weapon in hand gold or back (gold_switch.cpp)
    // Buttons and wrench
    bool shoot = false;         // Shoot is Fire, when it isn't a strafe button
    bool key_bindings = false;  // the keyboard and mouse keys from the bindings file (key_bindings.cpp)
    bool mouse_aim = false;     // the mouse turns the passive camera (mouse_aim.cpp)
    int mouse_camera_speed = 0; // "Mouse camera speed (%)": percent of OpenRAC's own mouse camera (its sensitivity), not aiming
    int mouse_aim_speed = 0;    // "Mouse aim speed (%)": ...aiming
    float look_speed = 1.0f;    // "Camera speed (%)": the stick turns the passive camera this much faster when not aiming
    float aim_speed = 1.0f;     // "Aim speed (%)": ...and while aiming
    bool side_view = false;     // "Aiming view" Left/Right: Ratchet beside the crosshair while aiming (side_step)
    bool aim_close = false;     // "Aiming distance" Close: the passive camera closer while aiming (close_step)
    bool aim_normal = true;     // "Aiming distance" Normal: aiming sits where it sits not aiming (explore_wanted)
    bool pitch_distance = false; // "Camera distance follows its angle": closer looking up, further looking down (pitch_distance_step)
    bool settle = false;        // "Camera angle settles back": the pitch eases back to slightly down while he moves (settle_help_next)
    bool follow_on = false;     // "Camera follows his running (%)" above 0 (follow_rate_next)
    bool stretch = false;       // "Camera distance stretches with his running" (stretch_step)
    bool explore_framing = false;  // "Camera sits closer when not aiming" (explore_step)
    bool floor_follow = false;     // "Camera follows the ground under him" (floor_under, 1.2.380)
    bool glide_look = false;       // "Camera looks down while gliding" (glide_look_pitch, 1.2.385)
    bool wall_jump_follow = false; // "Camera follows wall jumps" (k_camera_moves' to_landing, 1.2.600)
    bool ledge_follow = false;     // "Camera follows ledge climbs" (k_camera_moves' ledge line, 1.2.669)
    bool move_helpers = false;     // "Camera helpers by his move" (k_camera_moves, 1.2.602)
    bool fixed_views = false;      // "Camera stays on in fixed-direction views" (k_replaced_cameras' 14, 1.2.603)
    // "Camera closest distance" (camera_least_distance, 1.2.606): a wall never brings the mod's camera closer to the
    // point it looks from than this. The owner's 1.2.605 log: with the camera squeezed to 0.3-0.6 of him by a wall he
    // was thrown about (34 ticks moved 0.3-0.9 with no speed to match, every one closer than 0.65; none in 600 ticks
    // at 0.65 and more). What throws him is not found: the game's hero code never reads the camera's place.
    float least_distance = 0.3f;
    bool exact_copy = false;       // "The game's camera is a copy of the mod's" (camera_exact_copy, 1.2.607)
    // "Wall pull-in time" and "Wall look-ahead" (camera_wall_in_time, camera_wall_look_ahead; seconds; 1.2.608):
    // soft_wall_step, wall_room_ahead. 0: in at once / no look ahead, as before.
    float wall_in = 0.0f, wall_ahead = 0.0f;
    bool fixed_way = false;        // "Camera turns to the game's fixed views" (k_replaced_cameras' `way`, 1.2.609)
    // "Aim assist slowdown (%)" and "Aim assist pull (%)" (aim_assist_slowdown, aim_assist_pull; 0..1, 0 off; 1.2.647):
    // aim_assist.h.
    float assist_slowdown = 0.0f, assist_pull = 0.0f;
    // "Glide hold time" (glide_hold_time, hundredths of a second; 0 vanilla; 1.2.654): glide_hold.h.
    float glide_hold = 0.0f, glide_mash_gap = 0.0f;  // (glide_mash_gap: 1.2.655)
    // A DualSense's triggers (dualsense, off by default, and its parts; 1.2.730): triggers.h.
    triggers::Config triggers;
    bool wall_from_him = false;    // "Wall test from Ratchet" (camera_wall_from_him, 1.2.610: wall_from)
    bool smooth_height = false;    // "Camera height moves smoothly" (look_z_step, 1.2.387)
    bool soft_walls = false;       // "Camera eases round walls" (soft_wall_room / soft_wall_step, 1.2.389)
    bool grapple_momentum = false; // "Grapple lets him move until the pull" (grapple_quiet.h, 1.2.452)
    bool grapple_fire_pose = false; // "Grapple: his upper body fires the Swingshot" (throw_swing.cpp, 1.2.455)
    bool every_move = false;       // "Camera stays on in every move" (camera_may_work, 1.2.399; Swingshot-only 1.2.395-1.2.398)
    bool shot_glide = false;       // "Smooth missile camera" (shot_camera_tick, 1.2.575)
    bool away_back = false;        // "Camera back after the vendor or a pause" (away_watch, 1.2.592; picture_held, 1.2.723)
    bool game_back = false;        // "Smooth return from the game's cameras" (k_ways_in, 1.2.601)
    bool level_views = false;      // "Landing views" (level_view_step, 1.2.724)
    bool shake = false;            // "Camera shake" (show_view, 1.2.724)
    // "Level camera hints" (level_hints_step, 1.2.725): on every planet or the picked ones only, and its parts.
    bool level_everywhere = false;
    bool level_framing = false;    // the distance, the height, the tilt
    bool level_turn = false;       // the way it turns the camera
    bool level_locks = false;      // the camera stick locked
    bool warp_cut = false;         // "Camera faces his way after a warp" (warp_seen, 1.2.726)
    bool low_ceilings = false;     // "Camera lowers under low ceilings" (ceiling_step, 1.2.726)
    bool platform_turn = false;    // "Camera turns with turning platforms" (platform_rate_next, 1.2.726)
    bool fall_watch = false;       // "Camera watches him fall" (fatal_fall_step, 1.2.726)
    bool magnet_walls = false;     // "Camera tilts on Magneboots walls" (gravity_allows_camera, up_step, 1.2.729)
    // How the picture changes hands between the game's cameras and the mod's (k_ways_in, mods_cam_off; 1.2.727):
    bool cuts = false;             // "Camera cuts where the game cuts"
    bool picture_in = false;       // "Camera starts from the picture shown"
    bool picture_out = false;      // "The game's cameras start from the picture shown" (games_camera_gets)
    bool glide_along = false;      // "Camera glides along with him" (games_pace_step)
    bool shot_along = false;       // "Visibomb fires where the camera looks" (lock_cam set_shot_along_view, 1.2.579)
    bool camera_tuning = false; // Debug "Live camera tuning (camera.txt)": the camera's numbers from a file, live (camera_tuning.cpp)
    bool recorder_log = false;  // Debug "Recorder: game log": a line a tick while the recorder records (recorder_link.cpp)
    bool controller_replay = false;  // Debug "Recorder: controller replay": a recorded controller played into the game
    bool stick_response = false;  // "Movement stick: modern response": a straight line after a small dead zone (stick_response.h)
    float follow = 0.0f;        // ...its amount, 1 = 100%
    bool sprint = false;        // Stance held while running: faster (Stance not the crouch)
    bool sprint_shows = false;  // ...and shows the Sprint animation: with the speed, or alone (the slider at 0)
    float sprint_speed = 1.10f; // ...by this much (1.10 = 10% faster)
    // The game's camera handling: OMNI_CAMERA_UYA (Camera type Responsive Classic, and under the mod's cameras) or
    // OMNI_CAMERA_RAC1 (Classic) (move/camera.h)
    int camera = OMNI_CAMERA_UYA;
    bool water_jump_fish = false;  // Rilgar's fish and the water jump (water_jump_fish.cpp)
    bool thruster_flames = false;  // the Thruster-Pack's flames in a late double jump (thruster_flames.cpp, 1.2.665)
    // Debug
    bool trace = false;
    bool trace_frames = false;  // a line every tick, not only events and marks
    bool aim_laser = false;     // on-screen aim laser (debug_view.cpp)
    bool info_panel = false;    // on-screen info panel (debug_view.cpp)
    demo_idle::Settings demo_idles;  // each weapon demo idle's setting (demo_idle.cpp)
    bool demo_idle = false;     // any of them on
    // Which shared hook points the movement needs (extras.cpp may use them as well)
    bool hook_update = false;
    bool hook_velocity = false;
};

// One word changed for a single tick (a hero value the transitions read, or a camera value), with
// what to put back. `always`: put back even after a state change.
struct TickEdit {
    gaddr address = 0;
    std::uint32_t old_bits = 0;
    std::uint32_t wrote_bits = 0;
    bool always = false;
};

// One poll of the pad ring changed for a single tick.
struct RingEdit {
    int slot = 0;
    std::uint32_t added = 0;
    std::uint32_t removed = 0;
};

// Everything the hooks remember between calls. load() resets it (the tests load the mod repeatedly).
struct Hooks {
    // ---- This tick ----
    omni_tick tick{};
    bool in_update = false;  // inside the hero's update, where the inner hooks act
    bool active = false;     // Ratchet's tick, in play, on foot
    bool strafing = false;
    bool backpedal = false;  // strafing with the stick in his back half (tag Backpedalling)
    bool movement_view = false;  // the strafing mode may be on this tick: on, asked for and able to work (a long jump or a hit included)
    bool camera_view = false;    // the passive camera, the same
    bool blocks_view = false;    // the blocks may work this tick (modes_can_work): on foot, the game's follow camera
    int sector = OMNI_STICK_FORWARD;
    int held_sector = OMNI_STICK_FORWARD;  // the stick's side last pushed while strafing (kept while it is centred)
    int last_state = -1;
    std::string decided;     // what the mod did this tick (trace)
    // ---- Pad ----
    bool strafe_held = false;  // the strafe's button is down (read before it's hidden from the game)
    std::uint32_t pad_crouch = 0;  // the crouch button a flip added to the held buttons
    RingEdit ring_edits[64];
    int ring_edit_count = 0;

    // ---- Hero words edited for the transitions ----
    TickEdit hero_edits[4];
    int hero_edit_count = 0;
    int edited_state = -1;

    // ---- Running and strafing ----
    omni_side_timers sides{};
    float strafe_rate = 0.0f;  // the strafe turn's yaw rate
    float strafe_yaw = 0.0f;   // the stick's direction while strafing
    // The strafe just ended while running: he turns back to the stick, moving along it, not along his facing
    // (on_planar_velocity; owner, 1.2.339: he ran a half circle back round).
    bool turning_back = false;
    bool flip_steered = false;
    bool flipping = false;     // mid-way through a flip the mod set up
    bool flip_ledge = false;   // UYA's ledge check stopped the drift this tick
    int untwist_ticks = 0;
    float untwist_share = 0.0f;

    // ---- Active Camera (Vanilla) ----
    TickEdit cam_edits[12];
    int cam_edit_count = 0;
    int cam_edit_level = -1;

    // ---- passive camera ----
    bool mods_cam_on = false;    // the mod's camera is on, this camera update (aiming or not)
    bool mods_view_shown = false;   // the mod's view is the one shown
    float view_yaw = 0.0f, view_pitch = 0.0f;  // (in the camera's axes: `up`)
    omni_up up = omni_up_world();  // the axes it works in, z his up: the world's, but on the Magneboots' metal (up_step)
    float up_v[3] = {0, 0, 0};     // ...how fast they turn, radians a second about each of the world's axes
    bool up_leans = false;         // ...the trace's: his up isn't the world's
    float view_yaw_rate = 0.0f, view_pitch_rate = 0.0f;
    float pitch_now = 0.0f;  // how much of the distance-by-angle curve is used, 0..1 (pitch_distance_step)
    float stretch = 0.0f;    // the distance his running adds (+ away, - toward), units (stretch_step)
    float free_distance = 0.0f;  // the passive camera's distance before walls last update (distance by angle)
    float cam_idle = 0.0f;     // seconds since the camera stick or mouse last turned the passive camera
    float moving_for = 0.0f;   // seconds he has been moving (hero_moving), for the settle (1.2.378)
    float glide_blend = 0.0f;  // how far the glide's look-down has come, 0..1 (glide_blend_next, 1.2.510)
    float glide_prev_z = NAN;  // ...his height last tick in the glide (none yet: NAN)
    float glide_below_for = 0.0f;  // ...seconds of the glide below the height he took off from (1.2.511)
    float glide_frame = 0.0f;  // ...how far the look point has come down to centre him, 0..1 (glide_drop_step, 1.2.512)
    float glide_drop = 0.0f;   // ...and how much it lowers the point it looks from
    bool glide_stopped = false;  // ...the camera was touched in this glide: no more looking down
    bool cam_mouse = false;    // ...the mouse was the last to turn it (no helpers for mouse players)
    float settle_help = 0.0f;  // the angle-settles-back helper's level, 0..1
    float players_turn = 0.0f;  // how far the stick and the mouse turned the view this tick, + = left (steer.h)
    float follow_rate = 0.0f;  // the follow's turn, radians a second (+ = left; follow_rate_next)
    int mods_cam_release = 0;    // frames of easing back after the mod's camera goes off
    gaddr follow_cam = 0;
    std::uint32_t follow_cam_frame = 0;
    int turn_flags = 0;      // the camera's turn flags before the mod's
    bool turn_flags_set = false;
    float games_eye[3] = {0, 0, 0};
    openrac_camera mods_view{};  // the view shown, for next tick's hero logic
    bool games_eye_dirty = false;  // the game's eye was written: give it back next update
    openrac_camera pending_view{};
    bool pending_view_on = false;
    int blend_ticks = 0;
    float blend_w = 0.0f;
    float look_z = 0.0f, look_vz = 0.0f;
    // The view of a shot he steers (the Visibomb Gun's missile, "Smooth missile camera", shot_camera_tick, 1.2.575).
    bool shot_in = false;           // the mod's view is gliding into the shot's
    float shot_for = 0.0f;          // ...seconds of it
    omni_view shot_from{};          // ...the view it started from
    float shot_at[3] = {};          // ...where the shot was then (on the view's line, when it is slid there)
    float shot_time = 0.0f;         // ...seconds it takes
    float shot_off[3] = {};         // ...how far off the view's line the shot began: slid onto it as the view goes in
    float shot_slid = 0.0f;         // ...the share of that done, 0..1
    bool shot_hides_him = false;    // ...he isn't drawn: it is going through where he stands (OMNI_HERO_HIDDEN)
    omni_view shot_shown{};         // the view shown last while he steers it
    int shot_ticks = 0;             // ...ticks since it left (Trace)
    bool shot_from_mods = false;    // he fired from the mod's camera, which comes back as he left it
    std::uint32_t shot_frame = 0;   // the last tick he steered it (0: none)
    // A view of the game's own that only interrupts play (a vendor: k_interrupting_views, away_watch, 1.2.592).
    const struct InterruptingView* away = nullptr;  // the one that took the picture from the mod's camera (null: none)
    std::uint32_t away_frame = 0;   // ...the last tick it was up
    bool ours_seen = false;         // the mod's camera has been his (ours_frame counts)
    std::uint32_t ours_frame = 0;   // ...the last tick it was
    std::uint32_t ours_here = 0;    // ...how many ticks it has been, since he came into this level
    // A view the level holds the game's camera at (k_level_held_views, level_view_step, 1.2.724).
    bool level_view = false;        // it has the picture now
    bool level_view_over = false;   // it ended this tick: the mod's camera comes on from it
    gaddr level_view_by = 0;        // the level's camera that holds it, shown or not (0: none)
    bool level_view_strafe = false; // Strafe as it was last tick
    float level_view_mouse = 0.0f;  // the mouse's turns since it began (radians)
    std::string level_asks;         // Trace: what the level asked of the camera when last written, and when
    std::uint32_t level_asks_frame = 0;
    // What the mod's camera takes of it (level_hints_step, 1.2.725), eased: its length as a share of its own, how much
    // higher the point it looks from is, how much further down it looks (radians), each with its speed; how much of the
    // first two shows (none aiming), and what that lowers the point by.
    float level_length = 1.0f, level_length_v = 0.0f;
    float level_look = 0.0f, level_look_v = 0.0f;
    float level_tilt = 0.0f, level_tilt_v = 0.0f;
    float level_now = 0.0f;
    float level_drop = 0.0f;
    bool level_snap = false;        // the mod's camera has just come on: there at once
    float level_turn = 0.0f;        // the turn the level asks for this tick, radians a second
    bool level_way = false;         // the level has a way of its own to look here
    int level_locks = 0;            // the camera stick locked: 1 its turn, 2 its tilt
    std::string level_taken;        // Trace: what was taken when last written, and when
    std::uint32_t level_taken_frame = 0;
    // A warp (warp_seen, 1.2.726): the record the mod wrote when the last tick ended (the camera it is, the way it
    // looked), where he was at the camera's last step, and whether the camera cuts to his new place this tick.
    gaddr record_cam = 0;           // 0: none written
    float record_fwd[3] = {0, 0, 0};
    float warp_from[3] = {NAN, NAN, NAN};
    bool cut_now = false;
    // Under a low ceiling (ceiling_step): how far the point looked from is lowered, its speed; there at once.
    float ceiling_drop = 0.0f, ceiling_v = 0.0f;
    bool ceiling_snap = false;
    // On something that turns (platform_rate_next): its turn this tick, and the camera's with it, eased (radians a tick).
    float platform_carry = 0.0f, platform_rate = 0.0f;
    // The fatal fall (fatal_fall_step): the camera's place, its last speed (a tick's), the angles it began with, how long.
    bool fall_on = false;
    float fall_eye[3] = {0, 0, 0}, fall_v[3] = {0, 0, 0};
    float fall_yaw = 0.0f, fall_pitch = 0.0f, fall_for = 0.0f;
    // The one glide into the mod's camera's view (glide_begin, glide_step, 1.2.727; the shot's and the vendor's own flags
    // before): from another picture, the mod's camera at work under it all the while.
    struct Glide {
        bool on = false;
        bool into = false;        // from a shot he steered: the way in, backward (omni_view_into), or a cut from too far
        omni_view from{};         // the picture it starts from...
        float along = 0.0f;       // ...which goes with him over the ground by this share of his way (0 stands still)
        float him[2] = {0, 0};    // ...from where he was
        omni_view shown{};        // the view shown last
        float time = 0.0f;        // seconds it takes, and since it began
        float done = 0.0f;
        const char* to = "";      // to what, for the trace
    } glide;
    // Since play was last interrupted (a scene, a menu, a load) no picture of his play has been shown: nothing to ease from.
    bool no_picture = true;
    // How far the game's own camera goes with him over the ground, 0..1 (games_pace_step), and what it goes by.
    float games_along = 0.0f;
    std::uint32_t pace_frame = 0;
    float pace_eye[2] = {0, 0}, pace_him[2] = {0, 0};
    std::uint32_t him_shown_frame = 0;  // where he was in the last picture (note_game_camera)
    float him_shown[2] = {0, 0};
    const char* move_name = nullptr; // his move's line in k_camera_moves last tick, for the trace
    std::uint32_t game_cam_tick = 0; // the last tick, in play, a camera of the game's the mod doesn't replace was shown
    bool game_cam_seen = false;
    bool kept_glide = false;         // a glide was under way when the mod's view was last let go
    // The handover check (Trace): the game's camera was his last tick; the picture the mod's camera must start from.
    bool check_game_was = false;
    bool check_in = false;
    float check_last_eye[3] = {0, 0, 0};
    float check_last_fwd[3] = {0, 0, 0};
    float took_off_at = NAN;      // a take-off height the game doesn't know, till it next sees him on the ground (took_off_z)
    int took_off_mode = -1;       // ...his control mode last tick (took_off_step)
    int pack_rise_state = 0;      // the pack's high jump the camera's height rises in (air_height_step, 1.2.515)
    float pack_rise_for = 0.0f;   // ...seconds since it began
    float pack_rise_from = 0.0f;  // ...the floor he took off from
    float air_follow = 0.0f;      // how far the height in the air has gone over to following him, 0..1
    float move_follow = 0.0f;     // ...in a move the height follows him through (move_follow_step), 0..1; 0 not in one
    bool move_following = false;  // ...he did such a move and hasn't landed since
    float wall_distance = 6.0f, wall_distance_v = 0.0f;
    float wall_room = 0.0f;  // this tick's room before the wall's line hit (the recorder's log, 1.2.388)
    bool wall_hit = false;   // ...and whether it hit
    float wall_hold = 0.0f;  // "Camera eases round walls": seconds it stays in before easing out (1.2.389)
    float wall_pivot[3] = {0, 0, 0};    // the point looked from last tick, and that tick (wall_room_ahead)
    std::uint32_t wall_pivot_frame = 0;
    float wall_from_last[3] = {0, 0, 0};  // ...the point on him the lines start at, last tick (wall_from)
    float wall_ahead_last = 0.0f;         // ...and the room the look-ahead found last tick
    // Over the shoulder ("Aiming view" Left/Right, side_step): how far the point the view looks from is to
    // his right now (eased; less than 0 = to his left), the same after a wall's cut (what the view used),
    // the side asked (1: the point to his right, so he is left of the crosshair), Swap side last report.
    float side_now = 0.0f;
    float side_used = 0.0f;
    float side_sign = 1.0f;
    bool swap_held = false;
    // Close ("Aiming distance" Close, close_step): how far in it is (0 normal .. 1 close, eased), how much
    // lower the point it looks from is for it, and the view's length used (after walls).
    float close_now = 0.0f;
    float close_drop = 0.0f;
    float explore_now = 0.0f;   // how much of the exploring framing is used, 0..1 (explore_step)
    float explore_drop = 0.0f;  // ...and how much it lowers the point it looks from
    float view_len = 6.0f;
    // The game camera's own distance setting (orbit +0x2C = vars +0x15C) from before the strafe: one camera
    // rewrites it every tick while held, and it is put back on letting go.
    float saved_distance = 0.0f;
    bool distance_saved = false;
    // ...and its orbit (+0x130, the way from its follow point to its eye: its height, angle down and length),
    // which one camera keeps while it is the mod's view, turned to its way (write_games_record).
    float saved_orbit[3] = {0, 0, 0};
    // The water's blue picture by the view shown (water_by_the_view, 1.2.573): the game's flag is the mod's now,
    // and the view is under water.
    bool water_ours = false;
    // The game's picture as the mod wrote it when the level's tick ended (copy_to_games_picture), for the copy check.
    bool copy_on = false, copy_checked = false, copy_bad = false;
    float copy_eye[3] = {0, 0, 0}, copy_fwd[3] = {0, 0, 0};
    bool water_view = false;

    // ---- Info panel ----
    std::string last_action;     // the last thing the mod did (hk.decided), for the panel
    std::uint32_t last_action_frame = 0;

    // ---- Trace ----
    std::uint32_t frame = 0;  // hero ticks since load
    int trace_state = -1;
    int last_item = -1;
    int last_level = -2;
    bool mark_held = false;
    int marks = 0;
    int after_mark = 0;
    std::string recent[120];  // the last two seconds of tick lines, for a mark
    int recent_next = 0;
    std::string cam_note;
    std::string camera_note;
    std::string end_note;
    // Camera jolt finder
    bool cw_have = false;
    float cw_eye[3] = {0, 0, 0}, cw_vel[3] = {0, 0, 0};
    float active_cam_logged[3] = {-1.0f, -1.0f, -1.0f};  // its distance, default and height last written
    int run_cam_ticks = 0;  // ticks of a full-push run so far (the Active Camera (Vanilla)'s running trace)
    float run_base[4] = {0, 0, 0, 0};  // at the last running line: his x, y, running way, the camera's yaw
    float cw_yaw = 0, cw_pitch = 0, cw_yaw_v = 0, cw_pitch_v = 0;
    int cw_cooldown = 0;
    int jolts = 0;
    int far_cooldown = 0;  // the "camera far" auto-mark
    // The camera handover log (handover_log_tick, 1.2.398): which camera the game ran this tick, and the last written.
    bool follow_ran = false;        // the Active Camera (Vanilla)'s update ran this tick
    std::string cam_watch_last;     // the situation last written
    int handover_cooldown = 0;      // ticks before the next CAMERA HANDOVER mark
    int handovers = 0;
    float swing_back = 0.0f;        // on a swing point, how far into the further distance (0..1; swing_back_step, 1.2.405)
    float swing_rope = 0.0f;        // the Swingshot rope's length, last read on the line (swing_rope_cap, 1.2.440)
    float swing_cap = 0.0f;         // the distance cap from it, out only slowly (swing_rope_cap, 1.2.441)
};

// Set by load: the host, this disc's addresses (data/addresses.h), the options and the hooks' state.
openrac::Mod* g_mod = nullptr;
const omni_disc* g_disc = nullptr;
Options opt;
Hooks hk;

// Game functions found at load: the orbit camera's clamp, the slide start, the side spring and the
// sound player (data/addresses.h).
using ClampCall = void (*)(int32_t);
using NoArgCall = void (*)();
using TwoFloatCall = void (*)(float, float);
using SoundCall = int32_t (*)(int32_t, int32_t, std::uint32_t);
ClampCall g_orbit_clamp = nullptr;
NoArgCall g_start_slide = nullptr;
TwoFloatCall g_lateral_spring = nullptr;
SoundCall g_play_sound = nullptr;

// ======== Reading and writing the game: the shared helpers (game_access.h) ========

using game::peek;
using game::poke;
using game::valid;
using game::hero_at;
using game::pad_at;
using game::level_at;
using game::game_float;
using game::read_tick;

// This tick's length in seconds (a PAL tick is 1.2 sixtieths).
float tick_seconds() {
    return read_tick().fs / 60.0f;
}
using game::state;
using game::control_mode;
using game::on_foot_mode;
using game::ring_slot;
using game::ring_buttons;
using game::key_word;

// The yaw the stick is read against: the passive camera's held aim if there is one, else the game camera's.
float camera_yaw() {
    return hk.mods_cam_on ? omni_up_heading(&hk.up, hk.view_yaw) : peek<float>(level_at(g_disc->camera_yaw));
}

// Ratchet is under the player's control on foot: a level with his moby, no cutscene, no vehicle.
bool playing() {
    if (!game::hero_in_level()) {
        return false;
    }
    const bool cutscene = game::in_scene();
    const bool vehicle = peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) != 0;
    return !cutscene && !vehicle;
}

// ======== The three blocks: how he moves, which camera, how he aims (owner, 1.2.306, 1.2.309) ========
// Separate questions, each its own tag; every feature asks the one it needs, never a button and never
// another block (docs-archive/MODES.md):
//   Movement: the strafing mode (tag StrafingMode): he always faces the camera's way
//             (camera_yaw()) and the stick moves him relative to it. Off: the game's own movement.
//   Camera:   the passive camera (tag PassiveCamera; once the lock-strafe camera). Off: the game's Active Camera (Vanilla).
//   Aiming:   the crosshair and the guns aiming at the screen's middle (tag Aiming). Needs the passive camera.
// Each block is on when three things agree:
//   1. its feature is on (its setting: opt.strafe_on, opt.mods_camera);
//   2. the way to play asks for it now (opt.modes, modes.h: never / while Strafe is held / always;
//      the one place a setting would choose another way to play);
//   3. it may work now (modes_can_work: on foot, the Active Camera (Vanilla), gravity allowing), worked out once
//      a tick in the hero's update (hk.movement_view, hk.camera_view; a long jump or a hit, where the
//      game moves him, keeps the view).
//   Input: the actions held (the strafe's button: opt.buttons.strafe; read in the pad hook).
bool strafe_held() { return hk.strafe_held; }

// 2. What the way to play asks for now.
// The wrench in hand may be left out of the strafing mode (launcher, Free movement with wrench; owner, 1.2.693): he
// runs, crouches and swings any way the stick points, as without the strafe, while the camera and aiming stay as
// asked. Guns, gloves and gadgets keep facing the view. Asked here, so everything that follows the strafing mode
// (his facing, the flips, the moves that face the view) follows it with no test of its own.
bool wrench_moves_freely() {
    return opt.wrench_free && peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)) == G1_ITEM_WRENCH;
}
bool wants_strafing_mode() { return modes::asked(opt.modes.movement, strafe_held()) && !wrench_moves_freely(); }
bool wants_passive_camera() { return opt.mods_camera && modes::asked(opt.modes.camera, strafe_held()); }
bool wants_aiming() { return modes::asked(opt.modes.aiming, strafe_held()); }
// The mod's camera has work to do: its setting is on, or its view is still shown or easing back to the game's. So
// a camera setting turned off while the view is shown still hands the picture back (1.2.573: until then nothing did,
// and the last view given to OpenRAC stood still while he ran on).
bool mods_camera_in_use() { return opt.mods_camera || hk.mods_cam_on || hk.mods_view_shown || hk.mods_cam_release > 0; }

bool in_strafing_mode() { return hk.movement_view && wants_strafing_mode(); }
// (hk's views are worked out in the hero's update, below: strafing_mode_active, passive_camera_active.)
bool in_passive_camera() { return hk.camera_view && wants_passive_camera(); }
// Aiming only where the blocks may work (on foot, the game's follow camera): not where only the camera stays on
// ("Camera stays on in every move": swimming, a ledge, the Swingshot...).
bool in_aiming() { return opt.aim_camera && in_passive_camera() && wants_aiming() && hk.blocks_view; }


// Playing on foot (or being knocked back by a hit), not in the game's own strafe-like state 0x81 (tag
// OnFoot). A hit doesn't let go of the strafe button: in UYA he is still strafing once the knockback ends.
bool on_foot_now() {
    if (!playing()) {
        return false;
    }
    const int mode = control_mode();
    return (on_foot_mode(mode) || mode == G1_MODE_HURT) && state() != G1_STATE_OWN_STRAFE;
}

// The strafe owns its button right now: the option is on, and on foot (above).
bool strafe_owns_buttons() { return opt.strafe_on && on_foot_now(); }

// With the strafe button held, the game still moves him here: the packs' long jumps (UYA lets go of the
// strafe and the jump carries on as the game does it) and a hit's knockback. The strafe view stays on;
// only the movement is the game's. The Heli-Pack's (0xA, 1.2.403, owner: with the strafe held it went far too
// fast: its take-off frame is never reached as the jumps' are, so the strafe's pre-take-off step, raising his
// ground speed to his flat speed, ran every tick of the dive and built on itself).
bool strafe_lets_game_move() {
    const int st = state();
    return st == G1_STATE_PACK_LONG_JUMP || st == G1_STATE_PACK_JUMP || control_mode() == G1_MODE_HURT;
}

// The game's camera now (the follow camera's kind), or -1 with none.
int game_camera_kind() {
    const gaddr cam = peek<std::uint32_t>(level_at(g_disc->follow_cam));
    return valid(cam) ? peek<int16_t>(cam + OMNI_CAMERA_KIND) : -1;
}

// 3. The blocks may work now, whatever asks for them: under the player's control on foot (or being
// knocked back by a hit), not in the game's own strafe-like state 0x81, the Active Camera (Vanilla) in use, and
// the gravity allowing it.
bool modes_can_work() {
    if (!on_foot_now()) {
        return false;
    }
    if (game_camera_kind() != 0) {  // (-1: no follow camera)
        return false;
    }
    return omni_gravity_allows_strafe(peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)));
}

// "Camera stays on in every move" (1.2.399, owner; replaces 1.2.395-1.2.398's Swingshot-only setting): the mod's
// camera stands in for the game's follow camera wherever the game runs it, whatever he does; wherever the game
// runs a camera of its own (fixed angles, the elevator, the hoverboard, cutscenes, any not met yet) it is left
// alone. The exceptions: the game's own cameras the mod replaces anyway, one line each (the owner's 1.2.398 log:
// the follow camera's kind; 0 = the follow camera). In those the game skips the follow camera's update, so the
// mod's camera takes its step itself (replaced_camera_tick).
// Each line also says how the mod's camera behaves there (1.2.400): whether the distance stretches with his
// speed (stretch_step), and whether the height follows him straight (on the ground's smooth spring) instead of
// being held as in a jump (look_z_held).
struct ReplacedCamera {
    int kind;
    const char* name;
    bool stretch;        // the distance stretches with his speed
    bool height_follows; // the height follows him (not held at the take-off height)
    // The hero states that swing him (-1 = none): there the camera sits further back and its height has its own
    // timing (CameraStyle swing_*; on_swing_point, 1.2.401-1.2.408).
    int swing_states[2];
    // The hero states where the mod's camera is its usual one, none of the above (owner, 1.2.450: the grapple's
    // fire and pull keep the camera he was using).
    int plain_states[2];
    // ...and in every state (the mod's camera goes by his move alone, k_camera_moves).
    bool plain;
    // Its own switch beside "Camera stays on in every move" (null: none).
    bool Options::*on;
    // The mod's camera turns to this camera's own way while it is the game's ("Camera turns to the game's fixed
    // views", 1.2.609: games_way_turn). The level's makers put such a camera where one behind him doesn't fit.
    bool way;
};
constexpr ReplacedCamera k_replaced_cameras[] = {
    // On the line, and the fall after letting go (owner, 1.2.395). 1.2.400 (owner: far away, him flying about
    // the screen, lost at the top of the arc): no stretch (at swing speed it about doubled the distance and
    // pumped in and out), the height follows him. Swinging on a swing point: on the line and between two
    // (not the grapple's pull, 0x24).
    {7, "the Swingshot's", false, true, {G1_STATE_SWINGSHOT_LINE, G1_STATE_ITEM_RELEASE_FALL},
     {G1_STATE_GRAPPLE_FIRED, G1_STATE_GRAPPLE_PULL}, false, nullptr, false},
    // A level box's fixed-direction camera (the game's camera 14, follows his place from one side; Kerwan's wall
    // jump shaft: the owner's 1.2.602 log, kind 14 from the first kick, the mod's camera off, the view 86 degrees
    // round, for a second and more: "the camera goes off to the side"). The mod's camera stays, by his move.
    // (1.2.609, the owner's 1.2.608 log, three marks: in that shaft, 2.7 wide, the camera behind him was squeezed
    // onto his back, 0.9, for as long as he was in it. The game's camera there looks along the shaft from its open
    // end, yaw 180, 17 degrees down (the 1.2.602 log): the mod's camera turns that way.)
    {14, "a level box's fixed-direction view", true, false, {-1, -1}, {-1, -1}, true, &Options::fixed_views, true},
};

// The line of a camera of the game's the mod replaces now: "Camera stays on in every move" and the line's own switch on.
const ReplacedCamera* replaced_camera(int kind) {
    if (!opt.every_move) {
        return nullptr;
    }
    for (const ReplacedCamera& r : k_replaced_cameras) {
        if (r.kind == kind && (r.on == nullptr || opt.*(r.on))) {
            return &r;
        }
    }
    return nullptr;
}

// The game's camera the mod's stands in for right now, with its line's ways, or null (its own follow camera, the
// setting off, or one of the line's plain states: there the mod's camera behaves as usual).
const ReplacedCamera* replaced_now() {
    const ReplacedCamera* r = replaced_camera(game_camera_kind());
    if (r != nullptr) {
        const int st = state();
        if (r->plain || st == r->plain_states[0] || st == r->plain_states[1]) {
            return nullptr;
        }
    }
    return r;
}

// ======== What the mod's camera does in each of his moves: one table (1.2.602, owner) ========
// The camera's helpers were written for running and ordinary jumps, and each asked its own question about his move
// (on foot? in the air? swimming? a pack's high jump?), on unless a case switched it off: in a move nobody had thought
// of they carried on as if he ran (the wall jump: the stick held at the wall turned the camera, as running that way
// would). Now every helper asks this table, one line a move, and a move with no line gets the plain camera
// (k_plain_move): no helper, its height on him. A new move is a new line, never an `if` in a helper.
// The columns:
//   turn     the camera turns the way he goes across the view ("Camera follows running"): by the stick (he goes where
//            it points), by the way he flies (the packs' long jumps: he turns slower than the stick), or not at all
//            (the stick doesn't steer him across the view: a wall jump, a ledge, a rope, a hit's knockback);
//   height   in the air the camera's height is held at the height he took off from as in a jump (look_z_held), follows
//            him, or rises as vanilla's in a pack's high jump (`rise` over the take-off floor in `rise_time`, then
//            follows him; with "Glide look-down");
//   to_landing  ...and from this move on it follows him till he lands ("Camera follows wall jumps");
//   stretch  the distance stretches with his speed ("Camera stretch when running");
//   settle   the angle settles back while he moves ("Camera settles back").
// A line is for a state (mode kAnyMove), or for every state of a control mode (state kAnyMove); a state's line wins.
// A camera of the game's the mod replaces (k_replaced_cameras, the Swingshot's) keeps its own line's ways.
enum class MoveTurn { None, Stick, Flight };
enum class MoveHeight { Follow, Hold, Rise };
struct CameraMove {
    int mode;
    int state;
    const char* name;
    MoveTurn turn;
    MoveHeight height;
    bool to_landing;
    bool stretch;
    bool settle;
    float CameraStyle::*rise;
    float CameraStyle::*rise_time;
    bool Options::*on = nullptr;  // the line's own setting (off: the next line for the move counts); null: always
};
constexpr int kAnyMove = -1;
constexpr CameraMove k_camera_moves[] = {
    // ---- by state ----
    {kAnyMove, G1_STATE_HELI_HIGH_JUMP, "the Heli-Pack's high jump", MoveTurn::Stick, MoveHeight::Rise, false, true, true,
     &CameraStyle::heli_rise, &CameraStyle::heli_rise_time},
    {kAnyMove, G1_STATE_THRUSTER_HIGH_JUMP, "the Thruster-Pack's high jump", MoveTurn::Stick, MoveHeight::Rise, false, true,
     true, &CameraStyle::thruster_rise, &CameraStyle::thruster_rise_time},
    {kAnyMove, G1_STATE_PACK_JUMP, "the Heli-Pack's long jump", MoveTurn::Flight, MoveHeight::Hold, false, true, true,
     nullptr, nullptr},
    {kAnyMove, G1_STATE_PACK_LONG_JUMP, "the Thruster-Pack's long jump", MoveTurn::Flight, MoveHeight::Hold, false, true,
     true, nullptr, nullptr},
    // Kicking from wall to wall: the stick is held at the walls, not the way he goes, and he goes up, not along; vanilla's
    // camera lets go of the take-off height at the first kick (L00 0x2E65B0).
    {kAnyMove, G1_STATE_WALL_JUMP, "the wall jump", MoveTurn::None, MoveHeight::Hold, true, false, false, nullptr,
     nullptr},
    // ---- by control mode ----
    {G1_MODE_IDLE, kAnyMove, "standing", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    {G1_MODE_RUN, kAnyMove, "running", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    {G1_MODE_FALL, kAnyMove, "falling", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    {G1_MODE_JUMP, kAnyMove, "a jump", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    {G1_MODE_LAND, kAnyMove, "the pack's glide", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    {G1_MODE_ATTACK, kAnyMove, "a wrench swing", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    {G1_MODE_ITEM_RELEASE_WAIT, kAnyMove, "an item's wait", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr,
     nullptr},
    {G1_MODE_CROUCH, kAnyMove, "crouching", MoveTurn::Stick, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    // A hit's knockback: the game throws him, the stick doesn't steer him.
    {G1_MODE_HURT, kAnyMove, "a hit's knockback", MoveTurn::None, MoveHeight::Hold, false, true, true, nullptr, nullptr},
    // Swimming: he swims where the stick points, as running; no floor to hold a height over (1.2.574).
    {G1_MODE_SWIM, kAnyMove, "swimming", MoveTurn::Stick, MoveHeight::Follow, false, true, true, nullptr, nullptr},
    {G1_MODE_SWIM_UNDER, kAnyMove, "swimming under water", MoveTurn::Stick, MoveHeight::Follow, false, true, true, nullptr,
     nullptr},
    // Hanging on a ledge: the stick shimmies him along it. Vanilla's camera stops holding the take-off height the tick
    // his mode is neither a jump nor a fall (rac1-decomp CamAttach_UpdateMode: modes 1 and 2 go to 0, "follows it"), so
    // it comes up to him as he hangs; the jump up off the ledge then holds from there, not from the floor below
    // (1.2.669, owner: the camera stayed behind): here the height follows him from the grab till he lands.
    {G1_MODE_LEDGE, kAnyMove, "a ledge", MoveTurn::None, MoveHeight::Follow, true, true, true, nullptr, nullptr,
     &Options::ledge_follow},
    // ...with "Camera follows ledge climbs" off, as until 1.2.668.
    {G1_MODE_LEDGE, kAnyMove, "a ledge (height held)", MoveTurn::None, MoveHeight::Hold, false, true, true, nullptr,
     nullptr},
    // The Swingshot: the stick swings him on the rope.
    {G1_MODE_GRAPPLE, kAnyMove, "the Swingshot's pull", MoveTurn::None, MoveHeight::Hold, false, true, true, nullptr,
     nullptr},
    {G1_MODE_SWING, kAnyMove, "the Swingshot's swing", MoveTurn::None, MoveHeight::Hold, false, true, true, nullptr,
     nullptr},
    {G1_MODE_DEATH, kAnyMove, "dying", MoveTurn::None, MoveHeight::Hold, false, true, true, nullptr, nullptr},
};
// A move with no line: the plain camera.
constexpr CameraMove k_plain_move = {kAnyMove, kAnyMove, "a move with no line (the plain camera)", MoveTurn::None,
                                     MoveHeight::Follow, false, false, false, nullptr, nullptr};
// ...and what such a move got until 1.2.601 ("Camera helpers by his move" off): every helper but the turn.
constexpr CameraMove k_move_as_before = {kAnyMove, kAnyMove, "a move with no line (as a jump)", MoveTurn::None,
                                         MoveHeight::Hold, false, true, true, nullptr, nullptr};

bool camera_move_on(const CameraMove& line) { return line.on == nullptr || opt.*(line.on); }
const CameraMove& camera_move_for(int mode, int st) {
    for (const CameraMove& line : k_camera_moves) {
        if (line.mode == kAnyMove && line.state == st && camera_move_on(line)) {
            return line;
        }
    }
    for (const CameraMove& line : k_camera_moves) {
        if (line.state == kAnyMove && line.mode == mode && camera_move_on(line)) {
            return line;
        }
    }
    return k_plain_move;
}
// His move's line now. With "Camera helpers by his move" off, as until 1.2.601: a state has a line of its own only for
// what it had one for then (a pack's rise, a long jump's turn); every other move goes by its control mode's line.
const CameraMove& camera_move() {
    const int mode = control_mode(), st = state();
    const CameraMove& line = camera_move_for(mode, st);
    if (opt.move_helpers || line.height == MoveHeight::Rise || line.turn == MoveTurn::Flight) {
        return line;
    }
    const CameraMove& by_mode = camera_move_for(mode, kAnyMove);
    return &by_mode == &k_plain_move ? k_move_as_before : by_mode;
}

// The gravity the mod's camera may work under: the world's own, and, all the time ones (Camera type Modern, Passive), the
// Magneboots' metal, tilting with him there ("Camera tilts on Magneboots walls", 1.2.729: up_step). A camera that is only
// there while he strafes or aims stays off on the metal, as strafing and aiming do.
bool gravity_allows_camera() {
    const int gravity = peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE));
    return omni_gravity_allows_strafe(gravity)
           || (gravity == G1_GRAVITY_METAL && opt.magnet_walls && opt.modes.camera == modes::OnWhen::Always);
}

// The mod's camera may work now: where the blocks may (above); with "Camera stays on in every move" also
// wherever the game runs its follow camera or a camera the mod replaces, in play (no cutscene, no vehicle), the
// gravity allowing it. Only the camera: the strafing mode and aiming stay where the blocks may (in_aiming).
// Not while the level shows a view of its own through the follow camera (level_view_step, 1.2.724).
bool camera_may_work() {
    if (hk.level_view) {
        return false;
    }
    if (modes_can_work()) {
        return true;
    }
    if (!opt.every_move || !playing()) {
        return false;
    }
    const int kind = game_camera_kind();
    if (kind != 0 && replaced_camera(kind) == nullptr) {
        return false;
    }
    return gravity_allows_camera();
}

// The strafing mode / the passive camera: on, asked for and able to work (all three above).
bool strafing_mode_active() { return opt.strafe_on && wants_strafing_mode() && modes_can_work(); }
bool passive_camera_active() { return wants_passive_camera() && camera_may_work(); }

// The moves that keep facing the view while he strafes, where the game would turn him to the stick: one list
// (1.2.691; the items' were an `if` in the turn hook). 0x20: a held item's attack, like the Walloper's punch; the
// standing glove throw: the Bomb Glove's and other recoveries; the wrench's swings and slam (developer setting Strafe
// swings face forward). Not the crouch or the wrench throw from it: tried in 1.2.692, turned down by the owner.
bool strafe_faces_view(int st) {
    switch (st) {
        case 0x20:
        case G1_STATE_STANDING_GLOVE_THROW: return true;
        case G1_STATE_WRENCH_COMBO:
        case G1_STATE_WRENCH_SLAM: return opt.strafe_swing_forward;
        default: return false;
    }
}

// This tick strafes (moves and turns as the strafe): not where the game moves him (above).
bool strafing_this_tick() {
    return strafing_mode_active() && !strafe_lets_game_move();
}

using game::running_state;

// ======== The pad's history ========
// The game keeps the last OMNI_PAD_HIST_LEN polls in a ring: buttons pressed and the stick's angle.
// `back` = 1 is the newest poll.


// How many polls the ring holds, up to `wanted`.
int ring_depth(int wanted) {
    const int held = peek<int32_t>(pad_at(OMNI_PAD_HIST_COUNT));
    return held < wanted ? held : wanted;
}


// Polls since `mask` was last pressed (0 = the newest poll) within the last `polls`, or -1. `slot`
// gets that poll's ring slot.
int polls_since_press(std::uint32_t mask, int polls, int* slot) {
    const int depth = ring_depth(polls);
    for (int back = 1; back <= depth; ++back) {
        const int at = ring_slot(back);
        if ((peek<std::uint32_t>(ring_buttons(at)) & mask) == 0) {
            continue;
        }
        if (slot) {
            *slot = at;
        }
        return back - 1;
    }
    return -1;
}

// Same, counted from 1, and 0 for "not in the ring": the form decisions take.
int press_age(std::uint32_t mask) { return 1 + polls_since_press(mask, OMNI_PAD_HIST_LEN, nullptr); }

float ring_stick_angle(int back) { return peek<float>(pad_at(OMNI_PAD_HIST_ANG + 4 * ring_slot(back))); }

// Holding a fire-while-held weapon (Blaster 15, Pyrocitor 16, Morph-o-Ray 21) with its animation
// playing: the game slows his turn then.
bool firing() {
    const bool item_busy = peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)) == G1_ITEM_READY
                           && peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM)) != 0;
    if (!item_busy) {
        return false;
    }
    switch (peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID))) {
        case G1_ITEM_BLASTER:
        case G1_ITEM_PYROCITOR:
        case G1_ITEM_MORPH_O_RAY:
            return true;
        default:
            return false;
    }
}

omni_run_view read_run_view() {
    omni_run_view v{};
    v.stick = peek<float>(hero_at(OMNI_HERO_STICK));
    v.heading_error = peek<float>(hero_at(OMNI_HERO_YAW_ERROR));
    v.ground_speed = peek<float>(hero_at(OMNI_HERO_FLAT_SPEED));
    v.step = peek<int32_t>(hero_at(OMNI_HERO_STEP));
    v.wading = state() == G1_STATE_RUN_WADING;
    v.strafing = hk.strafing;
    v.stick_flick = omni_angle_gap(ring_stick_angle(1), ring_stick_angle(7));
    // Responsive weapons' firing turn (enhanced_moves.h): firing doesn't hold the turn or slow it (unless strafing).
    const bool firing_counts = !enhanced_moves::config().firing_turn || hk.strafing;
    v.turn_held = firing_counts && peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_FLAG)) != 0;
    v.firing = firing_counts && firing();
    return v;
}

// ======== Temporary edits, undone next tick ========
// To make the game's own code choose UYA's way, the mod changes a few hero words and pad presses
// just before the game decides, and puts them back at the start of the next tick.

// Edit a hero word for this tick. `always`: undo it even if the state has changed since (the
// animation frame and blend flag, which the animation code recomputes from its own copy anyway).
template <class T>
void tick_edit(gaddr at, T value, bool always = false) {
    static_assert(sizeof(T) == 4, "only whole words are steered");
    const int room = static_cast<int>(sizeof hk.hero_edits / sizeof hk.hero_edits[0]);
    if (hk.hero_edit_count == room) {
        return;
    }
    TickEdit entry;
    entry.address = at;
    entry.old_bits = peek<std::uint32_t>(at);
    entry.always = always;
    poke<T>(at, value);
    entry.wrote_bits = peek<std::uint32_t>(at);
    hk.hero_edits[hk.hero_edit_count] = entry;
    hk.hero_edit_count += 1;
}

// Put the hero words back - unless the game changed state (and the edit isn't `always`), or
// overwrote the word itself, in which case its value is the game's now. Latest edit first, so a
// word edited twice ends at its original value.
void undo_hero_edits() {
    const bool state_kept = state() == hk.edited_state;
    while (hk.hero_edit_count > 0) {
        const TickEdit& e = hk.hero_edits[--hk.hero_edit_count];
        const bool untouched = peek<std::uint32_t>(e.address) == e.wrote_bits;
        if (untouched && (state_kept || e.always)) {
            poke<std::uint32_t>(e.address, e.old_bits);
        }
    }
}

std::uint32_t without(std::uint32_t word, std::uint32_t bits) { return word & ~bits; }

// Put the pad back before the next poll: the crouch button a flip added to the held buttons, then the ring
// edits, latest first.
void undo_pad_edits() {
    if (hk.pad_crouch) {
        const gaddr held = pad_at(OMNI_PAD_HELD);
        const gaddr prev = pad_at(OMNI_PAD_PREV_HELD);
        poke<std::uint32_t>(held, without(peek<std::uint32_t>(held), hk.pad_crouch));
        poke<std::uint32_t>(prev, without(peek<std::uint32_t>(prev), hk.pad_crouch));
        hk.pad_crouch = 0;
    }
    while (hk.ring_edit_count > 0) {
        const RingEdit& e = hk.ring_edits[--hk.ring_edit_count];
        const gaddr at = ring_buttons(e.slot);
        poke<std::uint32_t>(at, without(peek<std::uint32_t>(at), e.added) | e.removed);
    }
}

bool ring_edit_room() {
    return hk.ring_edit_count < static_cast<int>(sizeof hk.ring_edits / sizeof hk.ring_edits[0]);
}

void note_ring_edit(int slot, std::uint32_t added, std::uint32_t removed) {
    RingEdit& e = hk.ring_edits[hk.ring_edit_count++];
    e.slot = slot;
    e.added = added;
    e.removed = removed;
}

// Add presses to one poll of the ring.
void ring_press(int slot, std::uint32_t bits) {
    const gaddr at = ring_buttons(slot);
    const std::uint32_t before = peek<std::uint32_t>(at);
    const std::uint32_t fresh = without(bits, before);
    if (fresh == 0 || !ring_edit_room()) {
        return;
    }
    poke<std::uint32_t>(at, before | fresh);
    note_ring_edit(slot, fresh, 0);
}

// Hide presses of `mask` from the newest `polls` polls of the ring.
void ring_hide(std::uint32_t mask, int polls) {
    const int depth = ring_depth(polls);
    for (int back = 1; back <= depth && ring_edit_room(); ++back) {
        const int slot = ring_slot(back);
        const gaddr at = ring_buttons(slot);
        const std::uint32_t before = peek<std::uint32_t>(at);
        const std::uint32_t gone = before & mask;
        if (gone) {
            poke<std::uint32_t>(at, without(before, gone));
            note_ring_edit(slot, 0, gone);
        }
    }
}

}  // namespace

// Steering the game's own code for one tick (steer.h): the edits above, for the files that steer his movement.
namespace steer {
void edit_float(openrac::gaddr at, float value, bool always) { tick_edit<float>(at, value, always); }
void edit_int(openrac::gaddr at, std::int32_t value, bool always) { tick_edit<int32_t>(at, value, always); }
void edit_short(openrac::gaddr at, std::int16_t value, bool always) {
    const openrac::gaddr word = at & ~static_cast<openrac::gaddr>(3);
    const int shift = static_cast<int>(at - word) * 8;
    const std::uint32_t bits = peek<std::uint32_t>(word);
    const std::uint32_t half = static_cast<std::uint32_t>(static_cast<std::uint16_t>(value)) << shift;
    tick_edit<std::uint32_t>(word, (bits & ~(0xFFFFu << shift)) | half, always);
}
void add_press(int slot, std::uint32_t bits) { ring_press(slot, bits); }
void hide_presses(std::uint32_t mask, int polls) { ring_hide(mask, polls); }
int press_age(std::uint32_t mask) { return rac1::press_age(mask); }
void note(const std::string& what) { hk.decided += what; }
}  // namespace steer

namespace {

// ======== Strafe flips: UYA's ledge test ========

// UYA's ledge test in the flip (hero_update_state, uya.h): late in the flip and low over the
// ground, with no floor 0.57 or 5.5 units ahead along his motion at the height he took off from,
// he stops drifting. Without the game's line test (an older OpenRAC) it never stops him.
bool flip_over_ledge() {
    const bool normal_gravity = peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) == 0;
    if (!uya_flip_ledge_test_on(
            peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)),
            peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE)),
            normal_gravity ? 1 : 0,
            &hk.tick
        )
        || !g_mod->has_collision_line()) {
        return false;
    }

    const float x = peek<float>(hero_at(OMNI_HERO_POS));
    const float y = peek<float>(hero_at(OMNI_HERO_POS + 4));
    const float dx = peek<float>(hero_at(OMNI_HERO_DISPLACEMENT));
    const float dy = peek<float>(hero_at(OMNI_HERO_DISPLACEMENT + 4));
    const float ground_z = peek<float>(hero_at(OMNI_HERO_LAST_GROUND_Z));
    const int self = g_mod->moby_slot_of(peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)));

    // Floor at either distance means he is not over a ledge.
    for (const float ahead : {UYA_FLIP_LEDGE_NEAR, UYA_FLIP_LEDGE_FAR}) {
        float from[3];
        float to[3];
        openrac_line_hit hit{};
        uya_flip_ledge_line(x, y, dx, dy, ground_z, ahead, from, to);
        if (!g_mod->collision_line(from, to, hit, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, self)
            || hit.hit != 0) {
            return false;
        }
    }

    return true;
}

// ======== Jumps, flips and stopping: making the game's transitions follow UYA's ========

// A strafe flip: the game's crouch high jump, which it does for jump + crouch + a stick flick. Returns
// whether it was set up.
bool try_strafe_flip(int st, float stick, int cross_slot) {
    const bool allowed_now = st == G1_STATE_IDLE
                                 ? peek<int16_t>(hero_at(OMNI_HERO_UNK308)) != 1
                                 : peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES))
                                       <= omni_g1_ticks(G1_RUN_JUMP_AIR_TICKS, &hk.tick);
    if (!allowed_now || !omni_flip_wanted(stick, hk.sector)) {
        return false;
    }
    // Add the crouch button only if the player isn't already holding it (so only the mod's is taken back).
    const gaddr held_at = pad_at(OMNI_PAD_HELD);
    const std::uint32_t held = peek<std::uint32_t>(held_at);
    if ((held & G1_BUTTON_CROUCH) == 0) {
        poke<std::uint32_t>(held_at, held | G1_BUTTON_CROUCH);
        hk.pad_crouch = G1_BUTTON_CROUCH;
    }
    ring_press(cross_slot, OMNI_PAD_FLICK);
    hk.flip_steered = true;
    hk.decided += " flip";
    return true;
}

// A flip chained on a landing (extras.cpp landing_flip): the game takes the landing's Jump only while he has been off
// the ground under 4 of its ticks (a bump, a slope, an edge under his feet); UYA under 8 frames. Between the two, with
// the flip wanted, his transitions are shown the game's last allowed count (put back next tick).
void flip_landing_air(int st) {
    if (!opt.flip_air || peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) == 0
        || !(enhanced_moves::landing_jump(st) || st == G1_STATE_HIGH_JUMP) || !tags::has(tags::Tag::FlipOnLanding)) {
        return;
    }
    const int air = peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES));
    const int games = omni_g1_ticks(G1_LAND_JUMP_AIR_TICKS, &hk.tick);
    if (air >= games && air < omni_g2_ticks(UYA_LAND_JUMP_AIR_TICKS, &hk.tick)) {
        steer::edit_short(hero_at(OMNI_HERO_AIR_FRAMES), static_cast<std::int16_t>(games - 1), true);
        steer::note(" flip-landing-air");
    }
}

// Jump, then the crouch's button: the pack's long jump. The game takes it while the jump is under 7 of its ticks old,
// UYA under 3 frames (U func_L01_00503B68.c:1873; both want the button within 2 polls and 0.9 u/s forward). Past
// UYA's time the button's fresh press is hidden from this tick's transitions, so the jump stays a jump.
void jump_crouch_window() {
    if (!opt.jump_crouch_window || peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)) != G1_MODE_JUMP) {
        return;
    }
    const int timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
    if (timer >= omni_g2_ticks(UYA_JUMP_CROUCH_TICKS, &hk.tick) && timer < omni_g1_ticks(G1_JUMP_CROUCH_TICKS, &hk.tick)
        && omni_press_within(press_age(G1_BUTTONS_CROUCH), G1_JUMP_CROUCH_POLLS)) {
        steer::hide_presses(G1_BUTTONS_CROUCH, G1_JUMP_CROUCH_POLLS);
        steer::note(" jump-crouch-late");
    }
}

// Run after the hero update, before the game's transitions. `square_taken`: the wrench takes a
// Square this tick (it wins over a flip).
void guide_transitions(int st, bool square_taken) {
    hk.edited_state = st;
    enhanced_moves::edge_jump(st, hk.tick);  // UYA's time to jump after running off an edge
    flip_landing_air(st);                    // ...and to chain a flip on a landing
    jump_crouch_window();                    // ...and for the crouch's button after Jump
    enhanced_moves::crouch_waits(st, hk.tick);  // UYA's crouch: its waits as long on every disc

    const float stick = peek<float>(hero_at(OMNI_HERO_STICK));
    const float facing = peek<float>(hero_at(OMNI_HERO_FACING));
    const bool running = st == G1_STATE_RUN;

    const int jump_window = omni_g1_ticks(running_state(st) ? G1_RUN_JUMP_WINDOW : G1_IDLE_JUMP_WINDOW, &hk.tick);
    int cross_slot = -1;
    const bool cross = polls_since_press(G1_BUTTON_JUMP, jump_window, &cross_slot) >= 0;

    if (cross) {
        const bool flip_state = st == G1_STATE_IDLE || running;
        if (opt.flips && hk.strafing && !square_taken && flip_state && try_strafe_flip(st, stick, cross_slot)) {
            return;
        }
        // UYA's plain jump (enhanced_moves.h, Running; strafing too).
        if (running && enhanced_moves::plain_jump(stick, hk.strafing)) {
            return;
        }
    } else if (running && enhanced_moves::run_stop(stick, hk.strafing, omni_angle_gap(facing, camera_yaw()), hk.tick)) {
        return;  // UYA's stop, at once with no skid (enhanced_moves.h, Running)
    }

    // Standing, strafing, turned away from the camera: a stick just past the walk threshold makes
    // the game start the walk that turns him.
    if (hk.strafing && st == G1_STATE_IDLE && omni_strafe_standing_start(facing, camera_yaw(), stick)) {
        tick_edit<float>(hero_at(OMNI_HERO_STICK), G2_STRAFE_START_STICK + 0.01f);
        hk.decided += " strafe-start";
    }
}

// ======== The hip twist while strafing ========
// UYA turns the hips toward where he's going and the upper body back toward the camera. The first
// game has the same per-bone yaw springs (pose records): the hips are record OMNI_POSE_HIPS, the
// upper body OMNI_POSE_BODY.

gaddr pose_record(int which) {
    return level_at(g_disc->pose_table) + which * OMNI_POSE_RECORD;
}

void aim_pose(int which, float yaw, float accel, float damp) {
    const gaddr rec = pose_record(which);
    poke<float>(rec + OMNI_POSE_TARGET_YAW, yaw);
    poke<float>(rec + OMNI_POSE_ACCEL, accel);
    poke<float>(rec + OMNI_POSE_DAMP, damp);
}

// Each tick of the strafe, before the game eases the bones.
void twist() {
    float hips = omni_hip_twist(hk.strafe_yaw, peek<float>(hero_at(OMNI_HERO_FACING)));
    // Walking backwards, his back points where he goes (UYA keeps the hips straight there), and
    // the legs never turn past a quarter turn, where they'd spin round oddly.
    if (omni_backpedalling(hk.sector, peek<float>(hero_at(OMNI_HERO_STICK)))) {
        hips = omni_angle_sub(hips, OMNI_PI);
    }
    hips = std::fmax(-OMNI_HALF_PI, std::fmin(OMNI_HALF_PI, hips));
    aim_pose(OMNI_POSE_HIPS, hips, G2_TWIST_HIP_ACCEL, G2_TWIST_HIP_DAMP);
    aim_pose(OMNI_POSE_BODY, -hips, G2_TWIST_BODY_ACCEL, G2_TWIST_BODY_DAMP);
}

// Ticks the upper body takes to follow the hips back after the strafe (the hips need about 18).
constexpr int OMNI_TWIST_UNDO_TICKS = 30;

// After the strafe the game springs the hips straight quickly but lets the upper body drift back
// very slowly (~2% a tick), so the torso would swing the other way and hang there. Instead the
// upper body is kept at the same fraction of the hips' turn as when the strafe ended, and both
// straighten together. `first` measures that fraction.
void untwist(bool first) {
    const gaddr hips = pose_record(OMNI_POSE_HIPS);
    const gaddr body = pose_record(OMNI_POSE_BODY);
    const float hip_yaw = peek<float>(hips + OMNI_POSE_ROT_YAW);
    if (first) {
        float share = 0.0f;
        if (std::fabs(hip_yaw) > 0.01f) {
            share = std::fmax(0.0f, std::fmin(2.0f, -peek<float>(body + OMNI_POSE_ROT_YAW) / hip_yaw));
        }
        hk.untwist_share = share;
    }
    poke<float>(hips + OMNI_POSE_TARGET_YAW, 0.0f);
    poke<float>(body + OMNI_POSE_TARGET_YAW, 0.0f);
    poke<float>(body + OMNI_POSE_ROT_YAW, -hip_yaw * hk.untwist_share);
    poke<float>(body + OMNI_POSE_ROT_VEL_YAW, 0.0f);
}

// ======== Active Camera (Vanilla) edits ========
// Camera words the mod changes for one camera update. They live in the level's program, so they're
// only put back while that same level is loaded.

void cam_edit(gaddr at, float value) {
    // Room for every word one update may change (UYA's seven values, the drag and the gain), plus spare.
    const int room = static_cast<int>(sizeof hk.cam_edits / sizeof hk.cam_edits[0]);
    if (hk.cam_edit_count == room) {
        return;
    }
    TickEdit entry;
    entry.address = at;
    entry.old_bits = peek<std::uint32_t>(at);
    poke<float>(at, value);
    entry.wrote_bits = peek<std::uint32_t>(at);
    hk.cam_edits[hk.cam_edit_count] = entry;
    hk.cam_edit_count += 1;
    hk.cam_edit_level = g_mod->loaded_level();
}

// Latest first; a word the game has rewritten since (it resets the gain itself) stays the game's.
void undo_cam_edits() {
    const bool same_level = g_mod->loaded_level() == hk.cam_edit_level;
    int i = hk.cam_edit_count;
    hk.cam_edit_count = 0;
    if (!same_level) {
        return;
    }
    while (i-- > 0) {
        const TickEdit& e = hk.cam_edits[i];
        if (peek<std::uint32_t>(e.address) == e.wrote_bits) {
            poke<std::uint32_t>(e.address, e.old_bits);
        }
    }
}

// The mod's camera's numbers in use (camera_style.h; the passive camera's section below says more), the stick's turn
// speed for every camera among them.
const CameraStyle* g_cam = &k_passive_camera;
CameraStyle g_tuned_cam = k_passive_camera;  // Live camera tuning (Debug): the line g_cam points at, changed by camera.txt

// In play (on foot or not - Clank's camera turns the same way), set how fast the stick turns the
// Active Camera (Vanilla) for the rest of this update. `cam` is the camera's moby.
void set_camera_turn_speed(gaddr cam) {
    const bool in_play = game::hero_in_level() && !game::in_scene();
    if (!in_play) {
        return;
    }

    const gaddr gain_word = level_at(g_disc->cam_gain);
    const float game_gain = peek<float>(gain_word);
    const int speed_option = peek<int32_t>(g_mod->relocate(g_disc->cam_option));
    // "Camera speed" (owner 1.2.531): its sideways turn at full stick is the Modern camera's (g_cam->look_turn_top, a
    // second's made a tick's: the game doesn't stretch its gain on PAL), whatever the game's own camera speed option
    // and "UYA camera" (until 1.2.530: the option's gain, or UYA's for it, omni_camera_gain). Its tilt stays the game's.
    // A gain that isn't a turn (none, or not a number: the game stopping it) is left as it is.
    const bool turns = std::isfinite(game_gain) && game_gain > 0.0f;
    const float gain = turns ? g_cam->look_turn_top * opt.look_speed * read_tick().fs / 60.0f : game_gain;
    if (gain != game_gain) {
        cam_edit(gain_word, gain);
    }

    // How fast it really turned last tick (degrees a second; the trace line below), to check the gain gives the speed.
    static float last_yaw = 0.0f;
    const float yaw = peek<float>(level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_YAW);
    const float turned = std::remainder(yaw - last_yaw, OMNI_TURN) * 60.0f / std::fmax(read_tick().fs, 0.1f) * OMNI_DEG_PER_RAD;
    last_yaw = yaw;
    if (!(opt.trace && opt.trace_frames)) {
        return;
    }
    const float sx = peek<float>(pad_at(OMNI_PAD_ANALOG));
    const float sy = peek<float>(pad_at(OMNI_PAD_ANALOG + 4));
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    // No variables: treat it as a camera the stick doesn't move (flags 3).
    const int turn_flags = valid(vars) ? peek<int32_t>(vars + OMNI_CAMERA_TURN_FLAGS) : 3;
    if (omni_camera_stick_active(sx, sy, turn_flags)) {
        char line[200];
        std::snprintf(line, sizeof line, "camera option %d gain %.5f -> %.5f stick %.2f %.2f flags %d, turned %.0f deg/s",
                      speed_option, game_gain, gain, sx, sy, turn_flags, turned);
        g_mod->info(line);
    }
}

// ---- The hooks ----

// Writes the trace line for one of Ratchet's ticks, with every input the decisions used.
void trace_event(const std::string& what);  // (below)
void trace_line(int st) {
    if (!opt.trace) {
        return;
    }

    // Built piece by piece; the field names and formats are what the play-test log reader expects.
    std::string line;
    char part[96];
    auto add = [&](const char* fmt, auto... values) {
        std::snprintf(part, sizeof part, fmt, values...);
        line += part;
    };
    auto hero_f = [](std::uint32_t field) { return static_cast<double>(peek<float>(hero_at(field))); };
    auto hero_i = [](std::uint32_t field) { return peek<int32_t>(hero_at(field)); };

    add("state %#x step %d", st, hero_i(OMNI_HERO_STEP));
    add(" stick %.3f (%.2f, %.2f)", hero_f(OMNI_HERO_STICK), hero_f(OMNI_HERO_STICK_X), hero_f(OMNI_HERO_STICK_Y));
    add(" sector %d strafe %d", hk.sector, hk.strafing ? 1 : 0);
    add(" along %d turnaround %d", enhanced_moves::run_memory().along, enhanced_moves::run_memory().turning_round);
    add(" err %.3f flat %.4f", hero_f(OMNI_HERO_YAW_ERROR), hero_f(OMNI_HERO_FLAT_SPEED));
    add(" target %.4f ground %.4f", hero_f(OMNI_HERO_TARGET_SPEED), hero_f(OMNI_HERO_GROUND_SPEED));
    add(" facing %.3f camera %.3f", hero_f(OMNI_HERO_FACING), static_cast<double>(camera_yaw()));
    add(" k %.1f flip %d", static_cast<double>(enhanced_moves::run_share()), hk.flipping ? 1 : 0);
    add(" anim %.2f rec %d", hero_f(OMNI_HERO_ANIM_FRAME), hero_i(OMNI_HERO_ATTACK_RECORD));
    add(" square %d cross %d", press_age(G1_BUTTON_WRENCH), press_age(G1_BUTTON_JUMP));
    line += hk.decided;
    // What his model plays (sequence, keys, blend) and how the throw pose was last set.
    if (const gaddr moby = peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)); moby != 0) {
        add(" | seq %#x (was %#x) key %d>%d %.2f", peek<std::uint8_t>(moby + OMNI_MOBY_SEQ), peek<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ),
            peek<std::uint8_t>(moby + OMNI_MOBY_FRAME), peek<std::uint8_t>(moby + OMNI_MOBY_NEXT),
            static_cast<double>(peek<float>(moby + OMNI_MOBY_ANIM_TIME)));
        line += throw_swing::trace_note();
        line += demo_idle::trace_note();
    }
    if (line.size() > 511) {
        line.resize(511);  // the old fixed buffer's limit
    }

    // How he moved this tick (1.2.347, the strafe's stop): his place's step from last tick's line along the
    // camera's way (fwd) and across it (left), his velocity (+0xE0) and momentum (+0x150) the same way, and
    // the move yaw (+0x180) and the strafe's way.
    {
        static float last[3] = {0, 0, 0};
        float pos[3];
        for (int n = 0; n < 3; ++n) {
            pos[n] = peek<float>(hero_at(OMNI_HERO_POS + 4 * n));
        }
        const float cam = camera_yaw();
        const float c = std::cos(cam), s = std::sin(cam);
        auto fwd = [&](float x, float y) { return static_cast<double>(x * c + y * s); };
        auto left = [&](float x, float y) { return static_cast<double>(-x * s + y * c); };
        const float dx = pos[0] - last[0], dy = pos[1] - last[1];
        const float vx = peek<float>(hero_at(OMNI_HERO_VELOCITY)), vy = peek<float>(hero_at(OMNI_HERO_VELOCITY + 4));
        const float mx = peek<float>(hero_at(OMNI_HERO_MOMENTUM)), my = peek<float>(hero_at(OMNI_HERO_MOMENTUM + 4));
        add(" | moved fwd %.4f left %.4f", fwd(dx, dy), left(dx, dy));
        {
            // The shove check (1.2.606): he moved further this tick than his speed takes him (the owner's 1.2.605 log:
            // thrown about with the camera squeezed against a wall). One line each, for a log search.
            const float went = std::hypot(dx, dy), speed = std::hypot(vx, vy);
            if (went - speed > 0.15f && went < 5.0f && (last[0] != 0.0f || last[1] != 0.0f)) {
                char text[200];
                std::snprintf(text, sizeof text,
                              "shove check: he moved %.2f with a speed of %.2f (fwd %+.2f left %+.2f; state 0x%X; the mod's camera %s, %.2f from its look point)",
                              went, speed, fwd(dx, dy), left(dx, dy), state(), hk.mods_view_shown ? "on" : "off", hk.wall_distance);
                trace_event(text);
            }
        }
        add(" vel fwd %.4f left %.4f", fwd(vx, vy), left(vx, vy));
        add(" mom fwd %.4f left %.4f", fwd(mx, my), left(mx, my));
        add(" move yaw %.3f strafe way %.3f pos %.2f %.2f %.2f", hero_f(OMNI_HERO_MOVE_YAW), static_cast<double>(hk.strafe_yaw),
            static_cast<double>(pos[0]), static_cast<double>(pos[1]), static_cast<double>(pos[2]));
        for (int n = 0; n < 3; ++n) {
            last[n] = pos[n];
        }
    }

    std::string text = "[f " + std::to_string(hk.frame) + "] ";
    text += line;
    text += hk.cam_note;
    text += hk.end_note;
    text += lock_cam::note();

    const bool write_now = opt.trace_frames || hk.after_mark > 0;
    if (!write_now) {
        // Kept for a mark, which writes the last two seconds.
        hk.recent[hk.recent_next] = text;
        hk.recent_next = (hk.recent_next + 1) % 120;
        return;
    }
    g_mod->info(text);
    if (hk.after_mark > 0) {
        hk.after_mark -= 1;
    }
}

// ---- The trace's events and the mark ----

// One event line, with the tick it happened on.
void trace_event(const std::string& what) {
    g_mod->info("[f " + std::to_string(hk.frame) + "] " + what);
}

// The class of the item in his hand, or -1 with none.
int item_in_hand() {
    const std::uint32_t item = game::ready_item();
    if (item == 0) {
        return -1;
    }
    return peek<std::int16_t>(item + OMNI_MOBY_OCLASS);
}

// Each tick with the trace on: his state, the item in hand and the level, written when they change;
// and the mark: ] on the keyboard writes "MARK n", a snapshot, the last two seconds' tick
// lines, and every tick for two seconds after, so a moment the player saw can be found at once.
void trace_dump(const char* why);

void trace_events(int st) {
    ++hk.frame;
    if (!opt.trace) {
        return;
    }
    char line[400];
    const int level = g_mod->loaded_level();
    if (level != hk.last_level) {
        trace_event("level " + std::to_string(level));
        hk.last_level = level;
    }
    if (st != hk.trace_state) {
        std::snprintf(line, sizeof line, "state %#x -> %#x%s", hk.trace_state, st, hk.decided.c_str());
        trace_event(line);
        hk.trace_state = st;
    }
    static int s_trace_mode = -1;  // the control mode too (1.2.397: which modes the Swingshot and ledges use)
    const int mode = control_mode();
    if (mode != s_trace_mode) {
        std::snprintf(line, sizeof line, "control mode %#x -> %#x", s_trace_mode, mode);
        trace_event(line);
        s_trace_mode = mode;
    }
    const int item = item_in_hand();
    if (item != hk.last_item) {
        std::snprintf(line, sizeof line, "item in hand %#x", item);
        trace_event(item < 0 ? std::string("item in hand: none") : std::string(line));
        hk.last_item = item;
    }

    // The mark key: ] on the keyboard (1.2.366; was F8, which OpenRAC now uses with F7, as F2-F4 and
    // F9-F11; the recorder starts and stops on [). A host with no keyboard for mods (the test
    // simulator) marks with the pad bits OMNI_PAD_MARK instead.
    static const int mark_key = openrac::bind_from_name("BracketRight");
    bool mark = false;
    if (g_mod->has_input() && g_mod->api().input != nullptr) {
        const openrac::Input in = g_mod->input();
        mark = in.focused() && !in.overlay() && in.held(mark_key);
    } else {
        mark = (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & OMNI_PAD_MARK) == OMNI_PAD_MARK;
    }
    if (mark && !hk.mark_held) {
        ++hk.marks;
        trace_event("======== MARK " + std::to_string(hk.marks) + " ========");
        openrac_camera view{};
        const bool cam = g_mod->camera_view(view);
        std::snprintf(
            line, sizeof line,
            "mark: state %#x pos %.2f %.2f %.2f facing %.3f ground %.3f flat %.3f stick %.2f (%.2f, %.2f) "
            "strafe %d button %d item %#x anim %.2f camera %s eye %.2f %.2f %.2f look %.3f %.3f %.3f",
            st, peek<float>(hero_at(OMNI_HERO_POS)), peek<float>(hero_at(OMNI_HERO_POS + 4)),
            peek<float>(hero_at(OMNI_HERO_POS + 8)), peek<float>(hero_at(OMNI_HERO_FACING)),
            peek<float>(hero_at(OMNI_HERO_GROUND_SPEED)), peek<float>(hero_at(OMNI_HERO_FLAT_SPEED)),
            peek<float>(hero_at(OMNI_HERO_STICK)), peek<float>(hero_at(OMNI_HERO_STICK_X)),
            peek<float>(hero_at(OMNI_HERO_STICK_Y)), hk.strafing ? 1 : 0, hk.strafe_held ? 1 : 0, item,
            peek<float>(hero_at(OMNI_HERO_ANIM_FRAME)), cam ? "ok" : "none", view.eye[0], view.eye[1],
            view.eye[2], view.forward[0], view.forward[1], view.forward[2]
        );
        trace_event(line);
        if (opt.ryno_front) {
            ryno::trace_mark();
        }
        if (opt.keeps_target) {
            keeps_target::trace_mark();
        }
        trace_dump("mark");
    }
    hk.mark_held = mark;
}

// Writes the last two seconds' tick lines and every tick line for two seconds on (a mark, a jolt).
void trace_dump(const char* why) {
    if (hk.after_mark > 0) {  // already writing every tick
        hk.after_mark = 120;
        return;
    }
    if (opt.trace_frames) {  // every tick is written anyway
        return;
    }
    trace_event(std::string(why) + ": the last two seconds:");
    for (int i = 0; i < 120; ++i) {
        const std::string& old = hk.recent[(hk.recent_next + i) % 120];
        if (!old.empty()) {
            g_mod->info(old);
        }
    }
    for (auto& old : hk.recent) {
        old.clear();
    }
    hk.after_mark = 120;
    trace_event(std::string(why) + ": now, and two seconds on:");
}

// The pad words the hero code reads (the menus read separate unmasked copies, left alone).
const std::uint32_t kHeroPadWords[] = {OMNI_PAD_HELD,     OMNI_PAD_PRESSED,     OMNI_PAD_RELEASED, OMNI_PAD_RAW_HELD,
                                       OMNI_PAD_RAW_PRESSED, OMNI_PAD_RAW_RELEASED, OMNI_PAD_LATCHED};

gaddr analog_at(int button) { return pad_at(OMNI_PAD_ANALOG + 4 * button); }

// A button the mod keeps for itself: taken out of those words and of the press history's newest poll.
void hide_from_hero(std::uint32_t button) {
    for (std::uint32_t word : kHeroPadWords) {
        poke<std::uint32_t>(pad_at(word), without(peek<std::uint32_t>(pad_at(word)), button));
    }
    const gaddr newest = ring_buttons(ring_slot(1));
    poke<std::uint32_t>(newest, without(peek<std::uint32_t>(newest), button));
}

// "Aiming view" Left/Right: Swap side's button is the mod's in play, hidden from the hero code (so it no
// longer opens the map: G1_BUTTONS_MAP; the map's other button is untouched). A press while aiming puts
// Ratchet on the crosshair's other side (side_step slides the view there).
void side_swap_from_pad() {
    if (!opt.side_view || !playing()) {
        hk.swap_held = false;
        return;
    }
    const std::uint32_t button = opt.buttons.swap_side;
    const bool held = (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & button) != 0;
    if (held && !hk.swap_held && in_aiming()) {
        hk.side_sign = -hk.side_sign;
        if (opt.trace) {
            trace_event(std::string("Aiming view: Ratchet to the crosshair's ") + (hk.side_sign > 0.0f ? "left" : "right"));
        }
    }
    hk.swap_held = held;
    hide_from_hero(button);
}

// Hook: the first pad's report. Undo last tick's pad and camera edits, let the game read the pad,
// apply Shoot (shoot.cpp), then - on foot with the strafe on - keep the strafe buttons for the mod and
// hide them from the hero code.
template <class Original>
void on_pad_report(Original original, gaddr pad_address, gaddr report, int32_t size) {
    const bool first_pad = pad_address == g_disc->pad;
    if (first_pad) {
        undo_pad_edits();
        undo_cam_edits();
    }
    original(pad_address, report, size);
    if (!first_pad) {
        return;
    }
    shoot::after_pad_poll();
    glide_hold::after_pad_poll(tick_seconds());
    triggers::after_pad_poll(strafe_owns_buttons());
    side_swap_from_pad();

    // Strafing asked: the player's own input (strafe_input.h), never the hero's pad copies, which the Quick Select
    // blanks (1.2.508).
    const bool strafe_owns = strafe_owns_buttons();
    hk.strafe_held = strafe_owns && strafe_input::asked();
    if (!strafe_owns) {
        return;
    }

    hide_from_hero(opt.buttons.strafe);

    // Its pressure too, where known (move/pad.h).
    const int pressure = omni_pad_pressure_slot(opt.buttons.strafe);
    if (pressure >= 0) {
        poke<float>(analog_at(pressure), 0.0f);
    }
}

// The walk or run sequence playing steadily: no blend, queued change or loop request.
bool steady_walk_or_run(gaddr moby, int seq) {
    if (seq != OMNI_SEQ_WALK && seq != OMNI_SEQ_RUN) {
        return false;
    }
    return peek<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ) == seq && peek<int32_t>(hero_at(OMNI_HERO_ANIM_BLEND_CURVE)) < 0
           && peek<int32_t>(hero_at(OMNI_HERO_ANIM_QUEUED)) == 0 && peek<int32_t>(hero_at(OMNI_HERO_ANIM_LOOP_FRAME)) == -1;
}


// Strafing backwards: step the walk/run animation back by hand, then let the game's own advance
// run with no step of its own. Returns false (nothing done, original not called) when it doesn't
// apply; otherwise it has called the original.
template <class Original>
bool backpedal(Original& original) {
    if (!hk.strafing || !running_state(state()) || !omni_backpedalling(hk.sector, peek<float>(hero_at(OMNI_HERO_STICK)))) {
        return false;
    }
    const gaddr moby = peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY));
    const int seq = valid(moby) ? peek<std::uint8_t>(moby + OMNI_MOBY_SEQ) : -1;
    if (!steady_walk_or_run(moby, seq)) {
        return false;
    }

    const gaddr klass = peek<std::uint32_t>(moby + OMNI_MOBY_CLASS);
    const gaddr rec = valid(klass) ? peek<std::uint32_t>(klass + OMNI_CLASS_SEQS + 4 * seq) : 0;
    const int keys = valid(rec) ? peek<std::uint8_t>(rec + OMNI_SEQ_FRAME_COUNT) : 0;
    const int key_now = peek<std::uint8_t>(moby + OMNI_MOBY_FRAME);
    if (keys <= 0 || key_now >= keys) {
        return false;
    }

    // Each key's playback rate is the first float of its data (at most 255 keys).
    float rates[256];
    bool all_keys = true;
    for (int k = 0; k < keys; ++k) {
        const gaddr data = peek<std::uint32_t>(key_word(rec, k));
        all_keys = all_keys && valid(data);
        rates[k] = all_keys ? peek<float>(data) : 0.0f;
    }
    if (!all_keys) {
        original();
        return true;
    }

    omni_anim_place at{peek<float>(moby + OMNI_MOBY_ANIM_TIME), key_now, peek<std::uint8_t>(moby + OMNI_MOBY_NEXT)};
    const int start = omni_anim_sixteenths(&at);
    const int steps = omni_anim_step_back(&at, peek<float>(hero_at(OMNI_HERO_ANIM_SPEED)), rates, keys);
    const bool looped = steps >= keys || (steps > 0 && at.frame > key_now);
    // The game jumps to the next key past 0.99, so stay below it.
    if (at.time > 0.99f) {
        at.time = 0.99f;
    }
    const int end = omni_anim_sixteenths(&at);

    poke<std::uint8_t>(moby + OMNI_MOBY_FRAME, static_cast<std::uint8_t>(at.frame));
    poke<std::uint8_t>(moby + OMNI_MOBY_NEXT, static_cast<std::uint8_t>(at.next));
    poke<float>(moby + OMNI_MOBY_ANIM_TIME, at.time);
    poke<std::uint32_t>(moby + OMNI_MOBY_FRAME_DATA, peek<std::uint32_t>(key_word(rec, at.frame)));
    poke<std::uint32_t>(moby + OMNI_MOBY_NEXT_DATA, peek<std::uint32_t>(key_word(rec, at.next)));
    poke<float>(hero_at(OMNI_HERO_ANIM_RATE), rates[at.frame]);

    // Footstep sounds: play the first trigger crossed going back (as the game does going forward).
    // Triggers follow the keys; high 16 bits = place, low 16 = sound.
    if (g_play_sound) {
        const int trigger_count = peek<std::uint8_t>(rec + OMNI_SEQ_TRIGGER_COUNT);
        for (int n = 0; n < trigger_count; ++n) {
            const std::uint32_t trig = peek<std::uint32_t>(key_word(rec, keys + n));
            if (omni_anim_passed_back(start, end, static_cast<int32_t>(trig) >> 16, looped)) {
                g_play_sound(static_cast<int32_t>(trig & 0xFFFF), 0, moby);
                break;
            }
        }
    }

    const gaddr speed_word = hero_at(OMNI_HERO_ANIM_SPEED);
    const float speed = peek<float>(speed_word);
    poke<float>(speed_word, 0.0f);
    original();
    poke<float>(speed_word, speed);
    return true;
}

// Hook: the hero's animation advance, the first hook of a tick.
template <class Original>
void on_advance_animation(Original original) {
    undo_hero_edits();
    // UYA's run (enhanced_moves.h): the leftover speed after its stop, the run animation's rate.
    enhanced_moves::after_stop(hk.tick);
    enhanced_moves::run_animation_rate(playing());
    // The crouch throw that plays a standing Stance + Wrench keeps its own throw sound quiet.
    extras::anim_before();
    struct CuesBack {
        ~CuesBack() { extras::anim_after(); }
    } cues_back;
    if (!backpedal(original)) {
        original();
    }
}

// Hooks rac1.player.update_motion_input (hero_update). It sets the tick's context before the update
// and the steers for the transitions after it.
void mods_cam_hero();  // (the passive camera's held aim, below)

// The mod keeps nothing from a tick out of play.
void forget_tick() {
    hk.active = false;
    hk.strafing = false;
    hk.turning_back = false;
    hk.backpedal = false;
    hk.movement_view = false;
    hk.camera_view = false;
    hk.blocks_view = false;
    hk.flipping = false;
    hk.flip_steered = false;
    hk.last_state = -1;
}

// A strafe flip the mod set up last tick: UYA's drift from its first tick, and the take-off on its
// second tick (the first game waits five). Each tick of the flip, preset the drift so the game's
// easing arrives at UYA's value (none over a ledge) and drop the push along the take-off yaw.
void flip_tick(int st, bool new_state) {
    const bool chained = extras::took_landing_flip();  // (asked every tick, so it never waits for a later flip)
    if (hk.flip_steered) {
        hk.flip_steered = false;
        hk.flipping = new_state && st == G1_STATE_HIGH_JUMP;
    } else if (st != G1_STATE_HIGH_JUMP) {
        hk.flipping = false;
    } else if (new_state) {
        // A flip the mod didn't set up through the crouch: the one chained on landing (extras.cpp), or, as UYA, any
        // flip begun while strafing with the stick over UYA's 0.3 (the vanilla crouch's flip).
        hk.flipping = chained || (opt.flip_drift_any && hk.strafing && peek<float>(hero_at(OMNI_HERO_STICK)) > UYA_FLIP_DRIFT_STICK);
    }
    if (new_state && st == G1_STATE_HIGH_JUMP) {
        if (hk.flipping) {
            poke<float>(hero_at(OMNI_HERO_DRIFT_SPEED), omni_flip_drift_start(&hk.tick));
        }
        // The take-off: UYA's is on the state's first frame for every one of these (its state entry, 0xB); the game
        // waits five unless it came out of a jump.
        if (hk.flipping || opt.crouch_flip_takeoff) {
            const gaddr takeoff = hero_at(OMNI_HERO_TAKEOFF_FRAME);
            if (peek<int32_t>(takeoff) > UYA_FLIP_TAKEOFF) {
                poke<int32_t>(takeoff, UYA_FLIP_TAKEOFF);
            }
        }
    }

    hk.flip_ledge = false;
    if (!hk.flipping) {
        return;
    }
    const int landing_soon = peek<int16_t>(hero_at(OMNI_HERO_PAST_APEX)) != 0
                             && peek<int32_t>(hero_at(OMNI_HERO_FRAMES_TO_LAND))
                                    < omni_g1_ticks(G1_FLIP_DRIFT_LANDING_TICKS, &hk.tick);
    const gaddr drift_word = hero_at(OMNI_HERO_DRIFT_SPEED);
    const float drift_now = peek<float>(drift_word);
    hk.flip_ledge = flip_over_ledge();
    float drift;
    if (hk.flip_ledge) {
        drift = omni_drift_for_rac1(0.0f, landing_soon, &hk.tick);
    } else {
        drift = omni_flip_drift(drift_now, peek<float>(hero_at(OMNI_HERO_STICK)), landing_soon, &hk.tick);
    }
    poke<float>(drift_word, drift);
    poke<float>(hero_at(OMNI_HERO_AIR_TARGET_SPEED), 0.0f);
}

// Before the hero update: the jump's air speed, the strafe's side timers, and the run's memory.
void before_motion(int st, bool new_state) {
    enhanced_moves::jump_air_speed(st, new_state, hk.tick);  // UYA's air speed (enhanced_moves.h, Air)

    const bool running = running_state(st);
    // Jump momentum (enhanced_moves.h): the strafe's side timers keep counting down off the run too (UYA only counts
    // them while walking), so a side change made in the air doesn't stop him when he lands.
    if (!running && enhanced_moves::config().momentum) {
        omni_side_change_factor(&hk.sides, hk.sector, 0);
    }

    // The run's memory (enhanced_moves.h, Running).
    if (!running) {
        enhanced_moves::run_forget();
    } else if (enhanced_moves::config().running) {
        enhanced_moves::run_remember(read_run_view(), hk.tick);
    }
}

// After the hero update: the hip twist (or its easing back).
void after_motion_twist(int st) {
    const float stick = peek<float>(hero_at(OMNI_HERO_STICK));
    // The stick's push from its axes as well: the tick it's released the game still holds the last
    // push with the axes already zero, and a twist toward a zero stick snapped his body sideways.
    const float push = std::fmin(stick, std::hypot(peek<float>(hero_at(OMNI_HERO_STICK_X)),
                                                   peek<float>(hero_at(OMNI_HERO_STICK_Y))));
    // The Heli-Pack's long jump (0xA) is a dive, his body flat: a hip turn there twists his legs
    // round like a corkscrew, so it gets none, as in the Thruster-Pack's (0x10, where the strafe
    // lets go). His hips straighten within a few ticks of take-off.
    const bool dive = st == G1_STATE_PACK_JUMP;
    const bool moving_state =
        !dive && (running_state(st) || omni_jump_state(st) || st == G1_STATE_FALL || st == G1_STATE_PACK_GLIDE);
    const int undo_ticks = omni_g1_ticks(OMNI_TWIST_UNDO_TICKS, &hk.tick);
    bool twisting = false;
    if (hk.strafing && moving_state) {
        twisting = omni_hip_twist_on(push, st, 0) != 0;  // (walking backwards twists too: twist())
    }

    if (twisting) {
        twist();
        hk.untwist_ticks = undo_ticks;
    } else if (hk.untwist_ticks > 0) {
        untwist(hk.untwist_ticks == undo_ticks);
        hk.untwist_ticks -= 1;
        if (dive) {
            // Quicker than the game's spring: 60% of the turn is left each tick, hips and body together.
            const float left = std::pow(0.6f, hk.tick.fs > 0.0f ? hk.tick.fs : 1.0f);
            for (int which : {OMNI_POSE_HIPS, OMNI_POSE_BODY}) {
                const gaddr rec = pose_record(which);
                poke<float>(rec + OMNI_POSE_ROT_YAW, peek<float>(rec + OMNI_POSE_ROT_YAW) * left);
                poke<float>(rec + OMNI_POSE_ROT_VEL_YAW, 0.0f);
            }
        }
    }
    if (opt.trace && dive) {
        hk.decided += " hips " + std::to_string(std::lround(
            peek<float>(pose_record(OMNI_POSE_HIPS) + OMNI_POSE_ROT_YAW) * OMNI_DEG_PER_RAD));
    }
}

// ======== The debug info panel ========

const char* state_name(int st) {
    switch (st) {
        case G1_STATE_IDLE: return "standing";
        case G1_STATE_LOOK: return "first person";
        case G1_STATE_RUN: return "running";
        case G1_STATE_STOP: return "skidding";
        case G1_STATE_CROUCH: return "crouching";
        case G1_STATE_FALL: return "falling";
        case G1_STATE_JUMP: return "jump";
        case G1_STATE_PACK_GLIDE: return "pack glide";
        case G1_STATE_RUN_JUMP: return "running jump";
        case G1_STATE_PACK_JUMP: return "pack jump";
        case G1_STATE_HIGH_JUMP: return "high jump / flip";
        case G1_STATE_DOUBLE_JUMP: return "double jump";
        case G1_STATE_PACK_LONG_JUMP: return "pack long jump";
        case G1_STATE_WRENCH_COMBO: return "wrench combo";
        case G1_STATE_WRENCH_SLAM: return "hyper-strike";
        case G1_STATE_CROUCH_SWING: return "wrench throw";
        case G1_STATE_RUN_WADING: return "wading";
        case G1_STATE_MAGNET_WALK: return "magnet boots";
        case G1_STATE_OWN_STRAFE: return "game's strafe";
        default: return "";
    }
}

const char* stick_word(int sector) {
    switch (sector) {
        case OMNI_STICK_LEFT: return "left";
        case OMNI_STICK_RIGHT: return "right";
        case OMNI_STICK_BACK: return "back";
        default: return "forward";
    }
}

// One tick's panel text: what Ratchet is doing and what the mod just did.
void update_info_panel(int st) {
    if (!hk.decided.empty()) {
        hk.last_action = hk.decided;
        hk.last_action_frame = hk.frame;
    }
    char buf[512];
    const float per_second = hk.tick.ft > 0.0f ? 1.0f / hk.tick.ft : 60.0f;
    const unsigned ago = hk.frame - hk.last_action_frame;
    std::snprintf(buf, sizeof buf,
                  "Omni Controls debug\n"
                  "state %#x %s  (mode %d, %d ticks)\n"
                  "speed %.1f u/s   stick %.2f %s\n"
                  "strafe %s   strafe view %s   item %d\n"
                  "mod did: %s%s",
                  st, state_name(st), peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)),
                  peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)),
                  static_cast<double>(peek<float>(hero_at(OMNI_HERO_FLAT_SPEED)) * per_second),
                  static_cast<double>(peek<float>(hero_at(OMNI_HERO_STICK))),
                  hk.strafing ? stick_word(hk.sector) : "",
                  hk.strafing ? "on" : "off", hk.movement_view || hk.camera_view ? "on" : "off", peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)),
                  hk.last_action.empty() ? " nothing yet" : hk.last_action.c_str(),
                  hk.last_action.empty() ? "" : (" (" + std::to_string(ago) + " ticks ago)").c_str());
    debug_view::set_panel(buf);
}

// Debug, with the trace (1.2.447, owner: until the pull he should move exactly as if he hadn't fired): around a grapple
// fire, one line a tick: `grapple t` with his state and control mode, his place as the game left it, his move since
// the last tick (from the place after the mod's carry), the velocity word, the item, his animation, and the place the
// mod set (or "-"). The 20 ticks before he enters G1_STATE_GRAPPLE_FIRED are kept and written when he does; then every
// tick through the rope's flight and the pull, and 30 ticks after. step 0: after the level tick; 1: the mod's place.
bool grapple_hook(float out[3]);
int swingshot_rope_state();
struct GrappleTrace {
    std::string ring[20];
    int ring_next = 0, ring_n = 0, after = 0;
    std::string line;
    float last[3] = {0.0f, 0.0f, 0.0f};
    bool have_last = false;
    float game[3] = {0.0f, 0.0f, 0.0f};
};
GrappleTrace g_grapple_trace;

void grapple_trace(int step) {
    GrappleTrace& g = g_grapple_trace;
    if (!opt.trace || !playing()) {
        g.have_last = false;
        return;
    }
    const gaddr at = hero_at(OMNI_HERO_POS);
    const int st = state();
    if (step == 0) {
        game::peek3(at, g.game);
        const float m[3] = {g.have_last ? g.game[0] - g.last[0] : 0.0f, g.have_last ? g.game[1] - g.last[1] : 0.0f,
                            g.have_last ? g.game[2] - g.last[2] : 0.0f};
        char buf[400];
        const gaddr moby = peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY));
        std::snprintf(buf, sizeof buf,
                      "grapple t state %#x mode %#x | place %.3f %.3f %.3f | move %.4f %.4f %.4f | vel %.4f %.4f %.4f | item %d | seq %#x frame %.2f | stick %.2f",
                      st, peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)), g.game[0], g.game[1], g.game[2], m[0], m[1], m[2],
                      peek<float>(hero_at(OMNI_HERO_VELOCITY)), peek<float>(hero_at(OMNI_HERO_VELOCITY + 4)),
                      peek<float>(hero_at(OMNI_HERO_VELOCITY + 8)), item_in_hand(),
                      moby != 0 ? peek<std::uint8_t>(moby + OMNI_MOBY_SEQ) : 0xFF, peek<float>(hero_at(OMNI_HERO_ANIM_FRAME)),
                      peek<float>(hero_at(OMNI_HERO_STICK)));
        g.line = buf;
        float hook[3];
        char extra[160];
        if (grapple_hook(hook)) {
            std::snprintf(extra, sizeof extra, " | rope %.3f state %d | hook %.3f %.3f %.3f", peek<float>(hero_at(OMNI_HERO_ROPE_LENGTH)),
                          swingshot_rope_state(), hook[0], hook[1], hook[2]);
        } else {
            std::snprintf(extra, sizeof extra, " | rope %.3f | hook -", peek<float>(hero_at(OMNI_HERO_ROPE_LENGTH)));
        }
        g.line += extra;
        return;
    }
    float now[3];
    bool moved = false;
    for (int i = 0; i < 3; ++i) {
        now[i] = peek<float>(at + 4 * i);
        moved = moved || now[i] != g.game[i];
    }
    if (moved) {
        char buf[96];
        std::snprintf(buf, sizeof buf, " | mod place %.3f %.3f %.3f", now[0], now[1], now[2]);
        g.line += buf;
    } else {
        g.line += " | mod place -";
    }
    for (int i = 0; i < 3; ++i) {
        g.last[i] = now[i];
    }
    g.have_last = true;
    const int rope = swingshot_rope_state();
    const bool grapple = st == G1_STATE_GRAPPLE_FIRED || st == G1_STATE_GRAPPLE_PULL
                         || (rope >= G1_ROPE_FLYING && rope <= G1_ROPE_PULLING);
    if (grapple) {
        if (g.after == 0) {
            trace_event("grapple trace: the ticks before the fire");
            for (int k = 0; k < g.ring_n; ++k) {
                trace_event(g.ring[(g.ring_next - g.ring_n + k + 20) % 20]);
            }
            g.ring_n = 0;
        }
        g.after = 30;
        trace_event(g.line);
    } else if (g.after > 0) {
        --g.after;
        trace_event(g.line);
    } else {
        g.ring[g.ring_next] = g.line;
        g.ring_next = (g.ring_next + 1) % 20;
        g.ring_n = std::min(g.ring_n + 1, 20);
    }
}

// The grapple, read from the game's code (docs-archive/SWINGSHOT.md, "How the original grapple works"): firing puts him
// in G1_STATE_GRAPPLE_FIRED, whose movement zeroes his velocity each tick, brakes his speed and turns him to the
// target, while the Swingshot item flies the hook out (G1_ROPE_*); once the rope has tightened, the item puts him in
// G1_STATE_GRAPPLE_PULL (if the button is still held), whatever state he is in.
//
// "Grapple lets him move until the pull" (setting grapple_keep_momentum): grapple_quiet.h (1.2.452; 1.2.451 put him
// back in the fall / standing once the rope flew; 1.2.445-1.2.448 carried his place).

// The Swingshot item's own state (G1_ROPE_*), or -1 when the Swingshot isn't the item in hand.
int swingshot_rope_state() {
    const gaddr item = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (!valid(item) || peek<std::int16_t>(item + OMNI_MOBY_OCLASS) != G1_CLASS_SWINGSHOT) {
        return -1;
    }
    return peek<std::uint8_t>(item + OMNI_MOBY_STATE);
}

// The hook's place (the Swingshot item's variable +0x14, a moby), or false.
bool grapple_hook(float out[3]) {
    const gaddr item = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (!valid(item)) {
        return false;
    }
    const gaddr vars = peek<std::uint32_t>(item + OMNI_MOBY_DATA);
    if (!valid(vars)) {
        return false;
    }
    const gaddr hook = peek<std::uint32_t>(vars + OMNI_SWINGSHOT_HOOK);
    if (!valid(hook)) {
        return false;
    }
    game::peek3(hook + OMNI_MOBY_POS, out);
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

// Hook: the hero's update (update_motion_input).
template <class Original>
void on_hero_motion(Original original) {
    undo_hero_edits();
    hk.decided.clear();
    mods_cam_hero();

    if (!playing()) {
        forget_tick();
        original();
        if (opt.info_panel) {
            debug_view::set_panel("Omni Controls debug\nnot in play");
        }
        return;
    }

    hk.active = true;
    hk.tick = read_tick();
    lock_cam::set_frame_scale(hk.tick.fs);

    const int st = state();
    const bool new_state = hk.last_state != st || peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) == 0;
    hk.last_state = st;
    const bool was_strafing = hk.strafing;
    hk.strafing = strafing_this_tick();
    if (was_strafing && !hk.strafing && running_state(st)) {
        hk.turning_back = true;
    }
    if (hk.strafing || !running_state(st)) {
        hk.turning_back = false;
    }
    // The stick's side while strafing. A centred stick keeps the last side, as UYA and Going Commando sort
    // only a pushed stick (rac3-decomp L01_004E8EE0.c, hero_update's stick block): sorted, (0, 0) read as
    // right, so letting go after strafing left slowed him as a change of sides (1.2.537).
    if (!hk.strafing) {
        hk.held_sector = OMNI_STICK_FORWARD;
    } else {
        const float sx = peek<float>(hero_at(OMNI_HERO_STICK_X)), sy = peek<float>(hero_at(OMNI_HERO_STICK_Y));
        if (sx != 0.0f || sy != 0.0f) {
            hk.held_sector = omni_stick_sector(sx, sy);
        }
    }
    hk.sector = hk.held_sector;
    // Backpedalling (stick in his back half), Stance's movement rests: the tag Backpedalling, asked by extras' stance_moves.
    hk.backpedal = hk.strafing && omni_stick_behind(peek<float>(hero_at(OMNI_HERO_STICK_Y)));

    // The blocks' views (game moving him in a long jump or a hit's knockback included: the view stays,
    // only the movement is the game's).
    hk.movement_view = strafing_mode_active();
    hk.camera_view = passive_camera_active();
    hk.blocks_view = modes_can_work();
    // The aim at screen centre and the crosshairs: the aiming block, only in the passive camera (owner,
    // 1.2.307); with the Active Camera (Vanilla) (the classic strafe included) guns aim as the game does.
    lock_cam::set_on(tags::has(tags::Tag::Aiming));
    crosshair::set_draw(opt.lock_camera);
    crosshair::set_grow(opt.crosshair_grow);
    crosshair::set_enemy_colour(opt.crosshair_enemy_colour);
    crosshair::set_faint_opacity(opt.faint_opacity);
    crosshair::set_fallback(opt.fallback_crosshair);
    crosshair::set_browser(opt.crosshair_browser);

    flip_tick(st, new_state);
    before_motion(st, new_state);

    enhanced_moves::begin_motion();
    hk.in_update = true;
    lock_cam::set_reticle_queue(level_at(g_disc->reticle_queue));
    original();
    hk.in_update = false;

    // The update may have ended play (falling out of the world, say).
    const int after = state();
    if (!playing()) {
        return;
    }

    after_motion_twist(after);

    // UYA's flip carries him at his flat speed (not over a ledge).
    if (after == G1_STATE_HIGH_JUMP && hk.flipping && !hk.flip_ledge) {
        poke<float>(hero_at(OMNI_HERO_GROUND_SPEED), peek<float>(hero_at(OMNI_HERO_FLAT_SPEED)));
    }

    const bool square_taken = enhanced_moves::guide_wrench(after, hk.tick);
    guide_transitions(after, square_taken);
    if (opt.info_panel) {
        update_info_panel(after);
    }
    trace_events(after);
    trace_line(after);
}

// UYA's strafe turn: face the camera, with the strafe's own spring and yaw rate. The caller saves
// and restores the move yaw.
template <class Original>
void uya_strafe_turn(Original original, int32_t mode) {
    poke<float>(hero_at(OMNI_HERO_YAW_RATE), hk.strafe_rate);
    poke<float>(hero_at(OMNI_HERO_MOVE_YAW), camera_yaw());

    // On a gravity surface the game turns him toward the stick's world direction instead of the
    // move yaw, so for this call that direction is the camera's forward row.
    const bool on_surface = peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) != 0;
    float saved_dir[4] = {0, 0, 0, 0};
    if (on_surface) {
        const gaddr cam_row = level_at(g_disc->cam_matrix);
        for (int n = 0; n < 4; ++n) {
            const gaddr word = hero_at(OMNI_HERO_STICK_DIR + 4 * n);
            saved_dir[n] = peek<float>(word);
            poke<float>(word, peek<float>(cam_row + 4 * n));
        }
    }

    const float accel = g2_spring(G2_STRAFE_TURN_ACCEL, &hk.tick);
    const float damp = g2_spring(G2_STRAFE_TURN_DAMP, &hk.tick);
    const float limit = g2_turn_limit(G2_STRAFE_TURN_LIMIT, &hk.tick);
    original(mode, accel, damp, limit);

    if (on_surface) {
        for (int n = 0; n < 4; ++n) {
            poke<float>(hero_at(OMNI_HERO_STICK_DIR + 4 * n), saved_dir[n]);
        }
    }
    hk.strafe_rate = peek<float>(hero_at(OMNI_HERO_YAW_RATE));
}

// Call the game's turn with the move yaw temporarily set to `yaw`.
template <class Original>
void turn_toward(Original& original, float yaw, int32_t mode, float accel, float damp, float limit) {
    const gaddr move_word = hero_at(OMNI_HERO_MOVE_YAW);
    const float move = peek<float>(move_word);
    poke<float>(move_word, yaw);
    original(mode, accel, damp, limit);
    poke<float>(move_word, move);
}

// In the air after take-off (the jump states' air turn, or falling). The high jump (flips, handled
// separately), the pack long jump, the ledge jump 0x1C and states 0x0C, 0x11 and 0x4C keep the
// game's own turn.
bool air_strafe_turn_state(int st) {
    // Falling, and gliding on the heli or thruster pack (state 8): he faces the camera too.
    if (st == G1_STATE_FALL || st == G1_STATE_PACK_GLIDE) {
        return true;
    }
    if (!omni_jump_state(st)) {
        return false;
    }
    switch (st) {
        case G1_STATE_HIGH_JUMP:
        case G1_STATE_PACK_LONG_JUMP:
        case G1_STATE_UNUSED_JUMP:
        case G1_STATE_WALL_JUMP:
        case G1_STATE_LEDGE_JUMP:
        case G1_STATE_CLANK_LEDGE_JUMP:
            return false;
        default:
            return peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) >= peek<int32_t>(hero_at(OMNI_HERO_TAKEOFF_FRAME));
    }
}

// The way the strafe moves him: the stick's (the move yaw). With the stick centred (both axes 0) the game
// makes the move yaw his facing (L00 0x2120A0), which strafing is the camera's way: the owner's 1.2.347 log
// shows that tick moving him a whole run step forward (0.103), then the stop sliding on forward. His
// stick's push (+0x229C) still reads full on that tick (it lags a tick), so the test is the game's own:
// both axes 0. Then the way he is already moving (his flat velocity's) is kept, as without the strafe.
float strafe_move_way(float move) {
    if (peek<float>(hero_at(OMNI_HERO_STICK_X)) != 0.0f || peek<float>(hero_at(OMNI_HERO_STICK_Y)) != 0.0f) {
        return move;
    }
    const float vx = peek<float>(hero_at(OMNI_HERO_VELOCITY));
    const float vy = peek<float>(hero_at(OMNI_HERO_VELOCITY + 4));
    const float flat = vx * vx + vy * vy;
    if (!(std::isfinite(flat) && flat > 1e-8f)) {
        return move;
    }
    hk.decided += " strafe-stop-way";
    return std::atan2(vy, vx);
}

// Hook: the game's turn toward a heading.
template <class Original>
void on_turn(Original original, int32_t mode, float accel, float damp, float limit) {
    if (!(hk.in_update && hk.active)) {
        original(mode, accel, damp, limit);
        return;
    }
    const int st = state();

    // Firing turns at the normal running rate, not the slowed one (enhanced_moves.h, While firing).
    omni_spring turn{accel, damp, limit};
    enhanced_moves::firing_turn(turn, hk.strafing, hk.tick);
    accel = turn.accel;
    damp = turn.damp;
    limit = turn.limit;

    // Strafing through a move that faces the view (strafe_faces_view): the game locks a heading to the stick and
    // lunges, swings or throws along it, so pulling back turned him round. Its heading and his turn are the camera's;
    // a wrench move keeps UYA's lock-on spring for the turn.
    if (hk.strafing && strafe_faces_view(st)) {
        const float cam = camera_yaw();
        const bool wrench = enhanced_moves::wrench_turn(st, turn, hk.tick);
        if (wrench || peek<int32_t>(hero_at(OMNI_HERO_HEADING_LOCKED)) != 0) {
            poke<float>(hero_at(OMNI_HERO_ATTACK_YAW), cam);
        }
        turn_toward(original, cam, mode, wrench ? turn.accel : accel, wrench ? turn.damp : damp, wrench ? turn.limit : limit);
        hk.decided += " strafe-face";
        return;
    }

    // Swinging, slamming or throwing: UYA's lock-on spring (enhanced_moves.h, Wrench).
    if (enhanced_moves::wrench_turn(st, turn, hk.tick)) {
        original(mode, turn.accel, turn.damp, turn.limit);
        return;
    }

    // Flipping while strafing: UYA keeps facing the camera (the game faces the take-off direction).
    if (hk.strafing && st == G1_STATE_HIGH_JUMP) {
        const float move = peek<float>(hero_at(OMNI_HERO_MOVE_YAW));
        uya_strafe_turn(original, mode);
        poke<float>(hero_at(OMNI_HERO_MOVE_YAW), move);
        return;
    }

    if (running_state(st) && hk.strafing) {
        // Face the camera; the stick's way is remembered for moving. Switching sides slows him.
        const float move = peek<float>(hero_at(OMNI_HERO_MOVE_YAW));
        hk.strafe_yaw = strafe_move_way(move);
        uya_strafe_turn(original, mode);
        poke<float>(hero_at(OMNI_HERO_YAW_RATE), 0.0f);
        poke<float>(hero_at(OMNI_HERO_YAW_ERROR), 0.0f);
        poke<float>(hero_at(OMNI_HERO_MOVE_YAW), move);
        const int on_foot = peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) == 0;
        const float factor = omni_side_change_factor(&hk.sides, hk.sector, on_foot);
        const gaddr speed = hero_at(OMNI_HERO_GROUND_SPEED);
        poke<float>(speed, peek<float>(speed) * factor);
        return;
    }
    if (running_state(st) && enhanced_moves::config().running) {
        // UYA's run turn (enhanced_moves.h, Running).
        const omni_spring uya_turn = enhanced_moves::run_turn(read_run_view(), hk.tick);
        original(mode, uya_turn.accel, uya_turn.damp, uya_turn.limit);
        return;
    }

    // In the air, strafing: face the camera while still steering with the stick.
    if (hk.strafing && air_strafe_turn_state(st)) {
        hk.strafe_yaw = peek<float>(hero_at(OMNI_HERO_MOVE_YAW));
        turn_toward(original, camera_yaw(), mode, accel, damp, limit);
        return;
    }

    original(mode, accel, damp, limit);
}

// Whether he runs with Stance held this tick: Stance's movement on (the tag StanceMoves: not backpedalling in
// the strafe) while running in state `st`, and not on Magneboots ground (where Stance still crouches). The
// one test for the sprint: its speed (sprinting) and its body movement (the tag SprintMoves).
bool stance_running(int st) {
    return running_state(st) && tags::has(tags::Tag::StanceMoves)
           && !tags::has(tags::Tag::InQuickSelect) && playing()
           && peek<int16_t>(hero_at(OMNI_HERO_UNK308)) != 1;
}

// The sprint's speed. Strafing he sprints facing ahead.
bool sprinting(int st) {
    return opt.sprint && stance_running(st);
}

// Hook: the game easing his speed toward a target.
template <class Original>
void on_approach_speed(Original original, float up, float down) {
    if (!(hk.in_update && hk.active)) {
        original(up, down);
        return;
    }
    const int st = state();
    const bool on_ice = peek<std::uint8_t>(hero_at(OMNI_HERO_ON_ICE)) != 0;
    const gaddr target_word = hero_at(OMNI_HERO_TARGET_SPEED);

    // Hyper-strike: UYA keeps driving forward while high up (enhanced_moves.h, Wrench): its speed for the easing.
    float drive = 0.0f;
    if (enhanced_moves::slam_drives(st, on_ice, drive, hk.tick)) {
        const float game_target = peek<float>(target_word);
        const bool raised = game_target < drive;
        if (raised) {
            poke<float>(target_word, drive);
            hk.decided += " slam-drive";
        }
        original(up, down);
        if (raised && peek<float>(target_word) == drive) {
            poke<float>(target_word, game_target);
        }
        return;
    }

    const bool sprint = sprinting(st) && peek<float>(hero_at(OMNI_HERO_PUSH)) <= 0.0f;

    if (!enhanced_moves::config().running) {
        // The game's own run: its target raised by the sprint for its easing, then given back.
        if (sprint) {
            const float game_target = peek<float>(target_word);
            const float sprint_target = game_target * opt.sprint_speed;
            poke<float>(target_word, sprint_target);
            original(up, down);
            if (peek<float>(target_word) == sprint_target) {
                poke<float>(target_word, game_target);
            }
            hk.decided += " sprint";
            return;
        }
        original(up, down);
        return;
    }

    if (!running_state(st)) {
        // UYA brakes harder standing, skidding and crouching.
        original(up, down * omni_brake_factor(st, on_ice));
        return;
    }

    // On a conveyor the push adds to the game's target, so keep the game's numbers.
    if (peek<float>(hero_at(OMNI_HERO_PUSH)) > 0.0f) {
        original(up, down);
        return;
    }

    // UYA's run speed (enhanced_moves.h, Running), the sprint's on top.
    const omni_speed_step step = enhanced_moves::run_speed(read_run_view(), hk.strafing, down, hk.tick);
    const float game_target = peek<float>(target_word);
    float uya_target = step.target;
    if (sprint) {
        uya_target *= opt.sprint_speed;
        hk.decided += " sprint";
    }
    poke<float>(target_word, uya_target);
    original(step.up, step.down);
    // Give the game's target back, so nothing else reads UYA's.
    if (peek<float>(target_word) == uya_target) {
        poke<float>(target_word, game_target);
    }
}

// Strafing on a gravity surface, the game moves him along his facing whatever angle it's given:
// set the velocity along the stick's direction on the surface instead.
void surface_strafe_velocity() {
    float dir[3];
    float up[3];
    float vel[3];
    for (int n = 0; n < 3; ++n) {
        dir[n] = peek<float>(hero_at(OMNI_HERO_STICK_DIR + 4 * n));
        up[n] = peek<float>(hero_at(OMNI_HERO_GROUND_NORMAL + 4 * n));
    }
    if (!omni_surface_velocity(dir, up, peek<float>(hero_at(OMNI_HERO_GROUND_SPEED)), vel)) {
        return;
    }
    for (int n = 0; n < 3; ++n) {
        poke<float>(hero_at(OMNI_HERO_VELOCITY + 4 * n), vel[n]);
    }
}

// Turned back to the stick within this (radians, about 11 degrees): the run moves along his facing again.
constexpr float kTurnedBack = 0.2f;

// Hook: the game setting his velocity along an angle (99999 or anything past pi = his facing).
template <class Original>
void on_planar_velocity(Original original, float angle) {
    if (!(hk.in_update && hk.active)) {
        original(angle);
        return;
    }
    const int st = state();

    if (running_state(st) && hk.strafing) {
        original(hk.strafe_yaw);
        if (peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) != 0) {
            surface_strafe_velocity();
        }
        return;
    }
    // The strafe just let go, he still facing the camera's way: along the stick while he turns back to it, so
    // he turns where he is instead of running a half circle along his facing. Then the run as usual.
    if (hk.turning_back && running_state(st)) {
        const float move = peek<float>(hero_at(OMNI_HERO_MOVE_YAW));
        const float gap = omni_angle_gap(peek<float>(hero_at(OMNI_HERO_FACING)), move);
        if (gap > kTurnedBack && peek<float>(hero_at(OMNI_HERO_STICK)) >= G2_EXIT_STICK
            && peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) == 0) {
            original(move);
            hk.decided += " turn-back";
            return;
        }
        hk.turning_back = false;
    }
    // UYA's run (enhanced_moves.h, Running). Magnetic ground keeps the game's choice.
    if (running_state(st) && enhanced_moves::config().running && peek<int16_t>(hero_at(OMNI_HERO_UNK308)) == 0) {
        original(enhanced_moves::run_way());
        return;
    }

    const bool asks_facing = angle > OMNI_PI;
    // Gliding on the pack while strafing: the game glides along his facing (held to the camera
    // now); UYA glides along the stick, still facing forward.
    if (hk.strafing && asks_facing && st == G1_STATE_PACK_GLIDE) {
        original(hk.strafe_yaw);
        return;
    }

    // Before take-off, strafing: the game asks for his facing; UYA goes along the stick.
    if (hk.strafing && asks_facing && omni_jump_state(st)
        && peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) < peek<int32_t>(hero_at(OMNI_HERO_TAKEOFF_FRAME))) {
        enhanced_moves::hop_keeps_speed();  // Jump momentum (enhanced_moves.h)
        original(hk.strafe_yaw);
        return;
    }
    original(angle);
}

// While strafing, after the camera's own overrides, make the same camera requests the game's own
// strafe-like state 0x81 makes: no orbit clamp, the slide, a gentle side spring.
template <class Original>
void strafe_camera_requests(Original original, gaddr cam) {
    const bool calls_found = g_orbit_clamp && g_start_slide && g_lateral_spring;
    if (!(hk.strafing && hk.active && calls_found)) {
        original(cam);
        return;
    }

    // The recentring inside the overrides moves the blend weight; keep the value from before.
    const gaddr blend = level_at(g_disc->blend_weight);
    const float kept_blend = peek<float>(blend);
    original(cam);

    g_orbit_clamp(0);
    g_start_slide();
    g_lateral_spring(0.04f, 0.2f);

    // State 0x81 also zeroes the three recentre timers.
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    if (valid(vars)) {
        for (std::uint32_t timer = OMNI_CAMERA_RECENTRE_TIMERS; timer <= OMNI_CAMERA_RECENTRE_TIMERS_END; timer += 2) {
            poke<int16_t>(vars + timer, 0);
        }
    }
    poke<float>(blend, kept_blend);
}

// UYA CHANGE (camera setting "uya"): UYA's Active Camera (Vanilla) values (move/camera.h), steered for this update
// and put back before the next. Before the overrides, the values rac1 reads from then on; after,
// the drag the overrides wrote, scaled from rac1's to UYA's (its easing back in scales with it).
bool uya_camera_on() {
    return opt.camera == OMNI_CAMERA_UYA && game::hero_in_level() && !game::in_scene();
}

void uya_camera_values() {
    const gaddr in = level_at(g_disc->cam_input), slide = level_at(g_disc->cam_slide);
    cam_edit(in, UYA_CAM_INPUT_STIFFNESS);
    cam_edit(in + OMNI_CAM_INPUT_DAMPING, UYA_CAM_INPUT_DAMPING);
    cam_edit(in + OMNI_CAM_INPUT_PITCH_TRACK, UYA_CAM_PITCH_TRACK_STEP);
    cam_edit(in + OMNI_CAM_INPUT_PITCH_RETURN, UYA_CAM_PITCH_RETURN_STEP);
    cam_edit(in + OMNI_CAM_INPUT_PITCH_ANGLE, UYA_CAM_PITCH_ANGLE_STEP);
    cam_edit(slide, UYA_CAM_SLIDE_THRESHOLD);
    cam_edit(slide + OMNI_CAM_SLIDE_SPRING, UYA_CAM_SLIDE_SPRING);
}

void uya_camera_drag() {
    const gaddr weight = level_at(g_disc->blend_weight);
    const float w = peek<float>(weight);
    if (std::isfinite(w) && w > 0.0f && w <= G1_CAM_DRAG + 1e-4f) {
        cam_edit(weight, w * (UYA_CAM_DRAG / G1_CAM_DRAG));
    }
}

// ---- The mod's camera ----
// Its code is in game_camera.inc, a part of this file (compiled here, in this namespace): everything from the
// view's angles and height to walls, handovers and follow_camera_hook. What it needs is above this line; what the
// rest of this file calls of it (mods_cam_hero, write_pending_view, follow_camera_hook, ...) is below.
#include "game_camera.inc"

// An environment variable, or nullptr. On Windows it's asked of the process itself: this library's
// C runtime keeps its own copy, which wouldn't see the test program's later changes.
const char* env_var(const char* name) {
#ifdef _WIN32
    static std::string value;
    char buf[1024];
    const unsigned long n = GetEnvironmentVariableA(name, buf, sizeof buf);
    if (n == 0 || n >= sizeof buf) {
        return nullptr;
    }
    value.assign(buf, n);
    return value.c_str();
#else
    return std::getenv(name);
#endif
}


// ==== Setting groups ====
// Several launcher toggles each switch on a few of the mod's internal switches (opt.*, extra_cfg.*).
// Every feature reads only its own switch, never a launcher key, so splitting a group back into
// separate toggles is: give the switch its own mod.setting line (its old key is in the comment) and
// put that key back in openrac-mod.json. HANDOFF.md has the same map (1.34.0).
// One line of the needs table (end of read_options): the feature's switch and what it needs.
struct FeatureNeed {
    bool* on;
    const bool* needs;
};

bool setting_is_live(const char* key);

// Every setting's value as the last settings pass took it, for the developer program's status file (developer_link).
developer_link::Used g_used;

// A setting's value as text, as the files write it: true/false, a number, a choice's value.
std::string as_text(bool v) { return v ? "true" : "false"; }
std::string as_text(int v) { return std::to_string(v); }
std::string as_text(const std::string& v) { return v; }

// The developer program's text as a value of the setting's type (false: it isn't one).
bool parse_text(const std::string& s, bool& out) {
    if (s == "true" || s == "1" || s == "on") {
        out = true;
        return true;
    }
    if (s == "false" || s == "0" || s == "off") {
        out = false;
        return true;
    }
    return false;
}
bool parse_text(const std::string& s, int& out) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0') {
        return false;
    }
    out = static_cast<int>(v);
    return true;
}
bool parse_text(const std::string& s, std::string& out) {
    out = s;
    return !s.empty();
}

// A setting players don't see (developer-settings.json), or nullptr.
const OmniHiddenSetting* hidden_setting(const char* key) {
    for (const OmniHiddenSetting& h : k_omni_hidden) {
        if (std::strcmp(h.key, key) == 0) {
            return &h;
        }
    }
    return nullptr;
}

// The settings as read_options reads them (owner, 1.2.528): the launcher shows only the player's settings
// (openrac-mod.json); every other one (developer-settings.json) has its one value (since 1.2.530; the player's
// Style's, Vanilla Plus or Modern, in 1.2.528-1.2.529). The Omni Controls Developer program's change comes before
// both, while it runs (developer_link.h), except for the start-only settings. Each value read is kept in g_used for
// the program's status file.
class SettingReader {
public:
    explicit SettingReader(openrac::Mod& mod) : m_mod(mod) {}

    template <class T>
    T setting(const char* key) const {
        const T value = read<T>(key);
        const std::string text = as_text(value);
        for (auto& [k, v] : g_used) {
            if (k == key) {
                v = text;
                return value;
            }
        }
        g_used.emplace_back(key, text);
        return value;
    }

private:
    template <class T>
    T read(const char* key) const {
        if (setting_is_live(key)) {
            if (const std::string* change = developer_link::change_for(key)) {
                T value{};
                if (parse_text(*change, value)) {
                    return value;
                }
            }
        }
        if (const OmniHiddenSetting* h = hidden_setting(key)) {
            if constexpr (std::is_same_v<T, std::string>) {
                return h->text;
            } else if constexpr (std::is_same_v<T, bool>) {
                return h->number != 0;
            } else {
                return static_cast<T>(h->number);
            }
        }
        return m_mod.setting<T>(key);
    }

    openrac::Mod& m_mod;
};

// A whole-number setting counted in hundredths, as a share (100 = 1.0), kept within lo..hi first.
float share_of_100(int value, int lo = 0, int hi = 100) {
    return static_cast<float>(std::clamp(value, lo, hi)) / 100.0f;
}

// ==== What each feature needs: one line each (owner, 1.2.161) ====
// Switches off every feature whose need is off, once read_options has read them all, and sets what comes with a
// feature. (The three camera answers: whether the Aim camera, one of the mod's cameras, the Modern camera is on.)
void settle_needs(const extras::Config& extra_cfg, throw_swing::Amounts& pose_amounts,
                  bool aim_camera_on, bool passive_camera_on, bool modern_camera_on, int follow_percent) {
    // A feature that only works with something else on says so here, not hidden in the line that reads
    // its setting. Whose need is off is switched off, in this order (a line may need one above it). To
    // let a feature work alone later, change its line; nothing else asks.
    const bool stance_not_crouch = extra_cfg.stance_pack_jump || extra_cfg.stance_combo;  // Crouch "Pack jump" or "Ready"
    const FeatureNeed needs[] = {
        {&opt.lock_camera, &aim_camera_on},              // Crosshairs: the Aim camera (owner, 1.2.307)
        {&opt.blaster_crosshair_aim, &aim_camera_on},    // the modified guns' auto-aim on the crosshair's enemy: the Aim camera
        {&opt.devastator_crosshair_aim, &aim_camera_on},
        {&opt.suck_crosshair_aim, &aim_camera_on},
        {&opt.target_objects, &aim_camera_on},           // Target crates and buttons: the Aim camera
        {&opt.suck_pull_aim, &aim_camera_on},            // the Suck Cannon pulls where the camera looks: the Aim camera
        {&opt.shot_ball, &opt.suck_straight},          // Suck Cannon shot ball (Debug): the Modified Suck Cannon
        {&opt.bomb_glove, &aim_camera_on},               // Modified Bomb Glove: the Aim camera
        {&opt.bomb_glove_crosshair, &opt.bomb_glove},  // Bomb Glove aim "Crosshair": the Modified Bomb Glove
        {&opt.glove_passive_camera, &aim_camera_on},         // Glove aiming: the Aim camera
        {&opt.suck_infinite, &opt.suck_straight},      // Infinite Suck Cannon ammo (Debug): the Modified Suck Cannon
        {&opt.suck_laser_marker, &aim_camera_on},        // Suck Cannon range crosshair: the Aim camera
        {&opt.mouse_aim, &passive_camera_on},                // the mouse turns the passive camera: the passive camera
        {&opt.side_view, &aim_camera_on},                // Aim view Left/Right: the Aim camera...
        {&opt.side_view, &opt.strafe_on},                    // ...and aiming, which comes with strafing mode
        {&opt.aim_close, &aim_camera_on},                // Aim distance Close: the same
        {&opt.aim_close, &opt.strafe_on},
        {&opt.pitch_distance, &modern_camera_on},           // Camera distance by angle: the Modern camera
        {&opt.settle, &modern_camera_on},                   // the camera's angle settles back (built in): the Modern camera
        {&opt.floor_follow, &modern_camera_on},             // Camera follows the ground under him: the same
        {&opt.glide_look, &modern_camera_on},               // Camera looks down while gliding: the same
        {&opt.smooth_height, &passive_camera_on},            // Camera height moves smoothly: the mod's camera
        {&opt.soft_walls, &passive_camera_on},               // Camera eases round walls: the same
        {&opt.grapple_fire_pose, &opt.grapple_momentum},     // Grapple fire pose: Grapple lets him move until the pull
        {&opt.every_move, &passive_camera_on},               // Camera stays on in every move: the same
        {&opt.shot_glide, &passive_camera_on},               // Smooth missile camera: the same
        {&opt.shot_along, &passive_camera_on},               // Visibomb fires where the camera looks: the same
        {&opt.away_back, &passive_camera_on},                // Camera back after the vendor: the same
        {&opt.game_back, &passive_camera_on},                // Smooth return from the game's cameras: the same
        {&opt.level_views, &passive_camera_on},              // Landing views: the same
        {&opt.shake, &passive_camera_on},                    // Camera shake: the same
        {&opt.level_framing, &passive_camera_on},            // Level camera hints, distance and height: the same
        {&opt.level_turn, &modern_camera_on},                // ...turning and the locked stick: the Modern camera
        {&opt.level_locks, &modern_camera_on},
        {&opt.warp_cut, &passive_camera_on},                 // Camera faces his way after a warp: the mod's camera
        {&opt.low_ceilings, &passive_camera_on},             // Camera lowers under low ceilings: the same
        {&opt.platform_turn, &modern_camera_on},             // Camera turns with turning platforms: the Modern camera
        {&opt.fall_watch, &passive_camera_on},               // Camera watches him fall: the mod's camera
        {&opt.magnet_walls, &opt.every_move},                // Camera tilts on Magneboots walls: Always-on camera
        {&opt.cuts, &passive_camera_on},                     // the ways in and out (1.2.727): the same
        {&opt.picture_in, &passive_camera_on},
        {&opt.picture_out, &passive_camera_on},
        {&opt.glide_along, &passive_camera_on},
        {&opt.move_helpers, &passive_camera_on},             // Camera helpers by his move: the same
        {&opt.fixed_views, &opt.every_move},                 // Camera stays on in fixed-direction views: Always-on camera
        {&opt.wall_jump_follow, &passive_camera_on},        // Camera follows wall jumps: one of the mod's cameras
        {&opt.ledge_follow, &passive_camera_on},            // Camera follows ledge climbs: the same
        {&opt.follow_on, &modern_camera_on},                // Camera follows his running: the Modern camera
        {&opt.stretch, &modern_camera_on},                  // Camera distance stretches with his running: the Modern camera
        {&opt.explore_framing, &passive_camera_on},          // Camera sits closer when not aiming: the same
        {&opt.camera_tuning, &passive_camera_on},            // Live camera tuning (Debug): the passive camera
        {&opt.ryno_marks, &opt.markers_on_enemies},         // Modified R.Y.N.O.'s marks: the game's own marker drawn as the marks are (else it sits beside)
        {&opt.ryno_hold, &opt.ryno_marks},                  // ...its lock-on when you fire: its marks
        {&opt.ryno_beep, &opt.ryno_marks},                  // ...its marker beep: its marks
        {&opt.keeps_target, &opt.devastator_crosshair_aim}, // a Devastator missile keeps its target: the homing rule's green marker...
        {&opt.keeps_target, &opt.strafe_on},                // ...which is strafing's
        {&opt.sprint, &stance_not_crouch},                 // Stance sprint: Stance not the crouch
    };
    for (const FeatureNeed& n : needs) {
        *n.on = *n.on && *n.needs;
    }
    if (!aim_camera_on) {  // the lock-on cones (numbers): the Aim camera
        opt.mouse_cone = 0.0f;
        opt.pad_cone = 0.0f;
    }
    // Any weapon's auto-aim on the crosshair's enemy (the target picks, the summary).
    opt.crosshair_targeting = opt.blaster_crosshair_aim || opt.devastator_crosshair_aim || opt.suck_crosshair_aim;
    opt.arc_line = opt.arc_line && (opt.suck_straight || opt.bomb_glove);  // Arc lines (Debug): a lobbing weapon's
    opt.follow = opt.follow_on ? static_cast<float>(follow_percent) / 100.0f : 0.0f;

    // What comes with a feature, once its needs are settled.
    opt.mods_camera = passive_camera_on;      // the passive camera itself
    opt.one_camera = passive_camera_on;    // was "one_camera": written into the game's own camera
    // Ready shows one thing, the Sprint animation, and only while he sprints (the tag SprintMoves, below): whenever
    // Ready is his action, with the speed boost or without (the slider at 0: owner, 1.2.624). Nothing anywhere else
    // but the Ready pose standing still (owner, 1.2.663; throw_swing.cpp `ready_stands`).
    opt.sprint_shows = pose_amounts.sprint_clip && stance_not_crouch;
    pose_amounts.sprint = opt.sprint_shows;
    if (!stance_not_crouch) {
        pose_amounts.ready_pose = 0.0f;
    }
}

void read_options(openrac::Mod& game_mod, extras::Config& extra_cfg, enhanced_moves::Config& moves_cfg,
                  bool& throw_swing, throw_swing::Amounts& pose_amounts) {
    const SettingReader mod{game_mod};
    g_used.clear();
    // (No "Style" since 1.2.530, owner: play_style, 1.2.528-1.2.529, picked the developer settings' values.)
    // "Responsive movement" (uya_movement; "UYA movement" until 1.2.533)
    const bool uya_movement = mod.setting<bool>("uya_movement");
    moves_cfg.turn_tight = 1.0f + static_cast<float>(std::clamp(mod.setting<int>("run_turn_tightness"), 0, 150)) * 0.01f;  // 1.2.712
    moves_cfg.walk_start = static_cast<float>(std::clamp(mod.setting<int>("move_slowest_walk"), 0, 20)) * 0.01f;  // 1.2.708
    moves_cfg.running = uya_movement && mod.setting<bool>("responsive_running");        // was "ground": UYA running (enhanced_moves.h)
    // Under the same switch since 1.2.666 (owner): the packs' changes, Modern stick response, Responsive weapons.
    // Each part has its own developer switch (owner, 1.2.667: the launcher's switches are the player's groups; the
    // Developer program switches every feature by itself).
    extra_cfg.pack_no_wait = uya_movement && mod.setting<bool>("thruster_long_jump_no_wait");  // extras.cpp pack_jump
    extra_cfg.pack_landing_jump = uya_movement && mod.setting<bool>("pack_jump_on_landing");  // extras.cpp landing_rebound
    moves_cfg.air = uya_movement && mod.setting<bool>("responsive_air_speed");            // was "air": UYA air control
    moves_cfg.stick_push = uya_movement && mod.setting<bool>("responsive_stick_push");     // was "uya_stick": UYA stick push (enhanced_moves.h)
    moves_cfg.air_steer = uya_movement && mod.setting<bool>("responsive_air_steer");      // was "uya_air_steer": UYA air steering
    // The jumps' take-off at once, and its parts (developer settings, 1.2.538): UYA's time to jump after running off an
    // edge, and the double jump cut sooner under a ceiling (all in "Responsive jumps" until 1.2.549; owner 1.2.550).
    moves_cfg.takeoff = uya_movement && mod.setting<bool>("responsive_takeoff");
    moves_cfg.push_time = uya_movement && mod.setting<bool>("double_jump_push_time");  // the double jump's push as long on PAL as on NTSC
    // UYA's crouch (owner 1.2.553: Responsive movement off, the vanilla crouch; on, UYA's): the speed he carries in,
    // its waits as long on every disc, the throw's ways out (Responsive wrench's until 1.2.552). Its braking: running.
    moves_cfg.crouch_entry = uya_movement && mod.setting<bool>("uya_crouch_entry");
    moves_cfg.crouch_waits = uya_movement && mod.setting<bool>("uya_crouch_waits");
    moves_cfg.throw_exits = uya_movement && mod.setting<bool>("crouch_throw_exits");
    moves_cfg.throw_start = uya_movement && mod.setting<bool>("crouch_throw_start");  // 1.2.554: the throw from standing, running or mid-combo; UYA's blend in
    moves_cfg.edge_jump = uya_movement && mod.setting<bool>("uya_edge_jump");
    moves_cfg.jump_ceiling = uya_movement && mod.setting<bool>("uya_double_jump_ceiling");
    moves_cfg.water_jump = uya_movement && mod.setting<bool>("uya_water_jump");  // 1.2.573
    opt.water_jump_fish = moves_cfg.water_jump && mod.setting<bool>("water_jump_fish");  // 1.2.636
    opt.thruster_flames = uya_movement && mod.setting<bool>("thruster_double_jump_flame");  // 1.2.665

    // Pack long jump steering (1.2.700; a player slider of degrees 1.2.576-1.2.698): the mod's own, not UYA's.
    moves_cfg.long_jump_steer = mod.setting<bool>("pack_long_jump_steering")
                                    ? static_cast<float>(std::clamp(mod.setting<int>("long_jump_steer"), 0, 90)) * 0.017453293f
                                    : 0.0f;
    moves_cfg.long_jump_stiff = static_cast<float>(std::clamp(mod.setting<int>("long_jump_stiffness"), 0, 100)) * 0.01f;  // 1.2.710
    moves_cfg.long_jump_brake_within = static_cast<float>(std::clamp(mod.setting<int>("long_jump_brake_within"), 5, 150)) * 0.017453293f;  // 1.2.711
    moves_cfg.long_jump_brake = static_cast<float>(std::clamp(mod.setting<int>("long_jump_brake"), 0, 100)) * 0.01f;  // 1.2.709

    // "Jump momentum" (keep_momentum; "Momentum kept in jumps" until 1.2.527) - the mod's own idea, not UYA's
    moves_cfg.momentum = mod.setting<bool>("keep_momentum");
    extra_cfg.buttons = opt.buttons;
    // ("Keep moving in Quick Select", 1.2.501-1.2.526, removed: removed-features/quick_select_keep_moving/.)

    // The two blocks the player picks (owner, 1.2.314; were the settings Strafing, Lock strafe camera,
    // Main camera, then Aiming / Strafe mode). Strafing mode = how he moves: he faces the camera's way
    // and the stick moves him relative to it (else platformer mode, the game's). Camera = which camera:
    // the Active Camera (Vanilla) (the game's) or the passive camera.
    //
    // "Strafing" (strafing): Off (always platformer mode), Hold (strafing mode while Strafe is held),
    // Toggle (a press turns it on, the next off: strafe_input.cpp), Always. Anything else: Hold.
    const std::string strafing = mod.setting<std::string>("strafing");
    modes::OnWhen strafing_when = modes::OnWhen::StrafeHeld;
    if (strafing == "off") {
        strafing_when = modes::OnWhen::Never;
    } else if (strafing == "always") {
        strafing_when = modes::OnWhen::Always;
    }
    opt.strafe_on = strafing_when != modes::OnWhen::Never;
    opt.strafe_toggle = strafing == "toggle";

    // "Camera type" (camera_mode, owner 1.2.375): the camera while not aiming. Vanilla and UYA (1.2.541; Classic and
    // Responsive Classic 1.2.534-1.2.540): the
    // game's own (the Active Camera (Vanilla)), UYA with UYA's handling (owner 1.2.534: was the switch
    // "UYA camera", uya_camera). Modern: the mod's camera with its helpers (follow, settle, stretch: the Modern
    // section's settings). Passive: the mod's camera turned only by the player, as the aiming camera turns. Stored
    // values: original (Classic, 1.2.534), classic (Responsive Classic: the saved Classic kept its feel, the switch
    // having been on by default), modern, passive; the 1.2.314-1.2.374 ones read as their new place: shooter_always
    // = Modern, shooter_strafing (and anything unknown) = Responsive Classic.
    // "Aim camera" (aim_camera): while strafing, the aiming camera (crosshair, over the shoulder,
    // Aiming view / distance). Off: strafing stays in the camera above. All the mod's cameras are one
    // code ("the passive camera" in code: tag PassiveCamera, mods_cam_*, look_z_*), the line g_cam.
    const std::string camera_mode = mod.setting<std::string>("camera_mode");
    const bool modern_camera = camera_mode == "modern" || camera_mode == "shooter_always";
    opt.passive_look = camera_mode == "passive";
    opt.aim_camera = mod.setting<bool>("aim_camera");
    g_cam = &k_passive_camera;
    opt.modes = modes::rules_for(strafing_when, modern_camera || opt.passive_look, opt.aim_camera);
    extra_cfg.modes = opt.modes;  // (1.2.522: was copied before the rules were made, so extras always had Hold's)
    bool passive_camera_on = opt.modes.camera != modes::OnWhen::Never;
    bool aim_camera_on = passive_camera_on && opt.aim_camera;  // aiming can ever show
    bool modern_camera_on = modern_camera;                     // the Modern camera's helpers

    // "Strafe flips" (flips; "UYA flips" until 1.2.533)
    opt.flips = mod.setting<bool>("flips");
    // Its parts as UYA's (developer switches, 1.2.673): with Strafe flips off nothing of them runs.
    opt.wrench_free = mod.setting<bool>("wrench_free_movement");
    opt.strafe_swing_forward = mod.setting<bool>("strafe_swing_forward");
    opt.flip_chain = opt.flips && mod.setting<bool>("flip_on_landing");
    opt.flip_landing = opt.flips && mod.setting<bool>("flip_landing_heading");
    // The Classic crouch is UYA's crouch (1.2.690): its flip drifts as the strafe flip while strafing whether or not
    // Strafe flips is on, takes off at once, and Jump-then-crouch keeps UYA's time.
    const std::string stance = mod.setting<std::string>("r1_button");  // the Crouch choice, read once
    const bool classic_crouch = uya_movement && stance == "crouch";
    opt.flip_drift_any = (opt.flips || classic_crouch) && mod.setting<bool>("crouch_flip_drift");
    opt.crouch_flip_takeoff = classic_crouch && mod.setting<bool>("crouch_flip_takeoff");
    opt.jump_crouch_window = classic_crouch && mod.setting<bool>("jump_crouch_window");
    opt.flip_air = opt.flip_chain && mod.setting<bool>("flip_landing_air");
    extra_cfg.landing_flip = opt.flip_chain;    // extras.cpp landing_flip
    extra_cfg.flip_landing = opt.flip_landing;  // extras.cpp strafe_landing
    // "Crosshairs" (lock_camera) - needs the passive camera (the needs table below)
    opt.lock_camera = mod.setting<bool>("lock_camera");
    // "Crosshair grow and shrink" (crosshair_grow) - a picture only
    opt.crosshair_grow = mod.setting<bool>("crosshair_grow");
    // "Crosshair turns red on enemies" (crosshair_enemy_colour) - a picture only
    opt.crosshair_enemy_colour = mod.setting<bool>("crosshair_enemy_colour");
    // "Crosshair browser" (crosshair_browser, Debug): each of the game's crosshairs, named on screen.
    opt.crosshair_browser = mod.setting<bool>("crosshair_browser");

    // "Target reticles" (target_reticles): shown / hidden (the same lock-on, no markers: lock_cam weapon_marker,
    // world_markers set_hidden; owner 1.2.529, until then nothing homed while strafing) / off (the
    // Blaster's, R.Y.N.O.'s and gold Devastator's target picks find nothing; Devastator missiles
    // lose theirs)
    const std::string reticles = mod.setting<std::string>("target_reticles");
    opt.reticles = lock_cam::Reticles::Shown;
    if (reticles == "hidden") {
        opt.reticles = lock_cam::Reticles::Hidden;
    } else if (reticles == "off") {
        opt.reticles = lock_cam::Reticles::Off;
    }
    // The modified weapons (owner 1.2.527): one setting each holds all of that weapon's behaviour (crosshairs and
    // reticles are their own settings). Each modified gun's auto-aim takes only the enemy the crosshair is on, in the
    // aim camera (was the one setting "Auto-aim on the crosshair's enemy", crosshair_targeting, until 1.2.527:
    // lock_cam set_crosshair_targeting, by weapon).
    // "Modified Blaster" (modified_blaster): its auto-aim.
    opt.blaster_crosshair_aim = mod.setting<bool>("modified_blaster");
    // "Modified Devastator" (modified_devastator): its lock-on, and a missile keeps its target (keeps_target.cpp; was
    // "Devastator keeps its target", devastator_keeps_target, 1.2.502-1.2.526).
    const bool modified_devastator = mod.setting<bool>("modified_devastator");
    opt.devastator_crosshair_aim = modified_devastator;
    opt.keeps_target = modified_devastator;
    // "Mouse lock-on cone" and "Controller lock-on cone" (owner 1.2.561), tenths of a degree, 0-100, separate settings:
    // lock_cam.cpp cone_now. (Until 1.2.560 the controller's was an on/off, controller_aim_cone, at 5 degrees; owner
    // 1.2.478, "Easier aim on a controller" until 1.2.526, "Controller aim assist" 1.2.527.)
    opt.mouse_cone = static_cast<float>(std::clamp(mod.setting<int>("mouse_lock_on_cone"), 0, 100)) / 10.0f;
    opt.pad_cone = static_cast<float>(std::clamp(mod.setting<int>("controller_lock_on_cone"), 0, 100)) / 10.0f;
    // "Target crates and buttons" (target_objects, owner 1.2.509): lock_cam.cpp live_target.
    opt.target_objects = mod.setting<bool>("target_objects");
    // "Crosshair opacity (%)" and "Reticle opacity (%)" (owner 1.2.519), 0-100: world_markers::queue_opacity.
    opt.crosshair_opacity = share_of_100(mod.setting<int>("crosshair_opacity"));
    opt.crosshair_size = static_cast<float>(std::clamp(mod.setting<int>("crosshair_size"), 25, 300)) * 0.01f;  // 1.2.716
    opt.reticle_opacity = share_of_100(mod.setting<int>("reticle_opacity"));
    // "Fallback crosshair" (fallback_crosshair, owner 1.2.548): the weapons the game gives no crosshair whose line says
    // so (G1_CROSSHAIR_FALLBACK, data/weapons.h) show the chosen weapon's, or none (off). A picture only. (On/off until
    // 1.2.585, the wrench throw's: a saved on/off is of the wrong type now, so OpenRAC gives the default.)
    opt.fallback_crosshair = g1_fallback_item(mod.setting<std::string>("fallback_crosshair"));
    // "Out-of-ammo crosshair (%)" (crosshair_out_of_reach_opacity, its key from 1.2.544-1.2.583, when it was for nothing in
    // reach; owner 1.2.584), 0-100, 100 off: the crosshair's share of its opacity while the weapon has 0 ammo
    // (data/weapons.h, the faint crosshair rule; crosshair.cpp). Looks only.
    opt.faint_opacity
        = share_of_100(mod.setting<int>("crosshair_out_of_reach_opacity"));
    // "Modified Suck Cannon" (modified_suck_cannon, owner 1.2.193): its fired enemies ride the mod's own
    // shot, which bursts where it lands (suck_cannon.cpp). Off (or where suck_cannon::load can't run, NTSC): the game's own
    // Suck Cannon, and no Suck Cannon hook. The Suck Cannon settings below need it (the needs table).
    opt.suck_straight = mod.setting<bool>("modified_suck_cannon");
    // Its auto-aim (above), and its parts (developer settings since 1.2.528; built in 1.2.527): aims like the Blaster
    // outside strafing (lock_cam.cpp facing_targeting), pulls where the camera looks, its burst's blast, fired
    // enemies facing the camera's way, and its shot (suck_cannon.cpp).
    opt.suck_crosshair_aim = opt.suck_straight;
    opt.suck_facing = opt.suck_straight && mod.setting<bool>("suck_cannon_facing_aim");
    opt.suck_blast = opt.suck_straight && mod.setting<bool>("suck_cannon_blast");
    opt.suck_face_camera = opt.suck_straight && mod.setting<bool>("suck_cannon_face_camera");
    opt.suck_pull_aim = opt.suck_straight && mod.setting<bool>("suck_cannon_pull_aim");
    opt.suck_shot.arc = mod.setting<bool>("suck_cannon_arc");
    opt.suck_shot.speed = share_of_100(mod.setting<int>("suck_cannon_speed"), 50, 200);
    opt.suck_shot.range_burst = mod.setting<bool>("suck_cannon_range_burst");
    opt.suck_shot.direct_hit = mod.setting<bool>("suck_cannon_direct_hit");
    opt.suck_shot.fired_pose = mod.setting<bool>("suck_cannon_fired_pose");
    opt.suck_shot.spin = static_cast<float>(std::clamp(mod.setting<int>("suck_cannon_spin_speed"), 0, 8));
    opt.suck_shot.spin_way = suck_cannon::spin_way_of(mod.setting<std::string>("suck_cannon_spin_way"));
    // "Modified Bomb Glove" (modified_bomb_glove, owner 1.2.207; 1.2.202-1.2.206 two settings): in the passive
    // camera the glove throws where the screen's middle points, snaps to a near enemy, and draws its arc line. Its
    // aim, "Bomb Glove: aim" (bomb_glove_aim: floor / crosshair; docs-archive/BOMB-GLOVE-MODES.md).
    opt.bomb_glove = mod.setting<bool>("modified_bomb_glove");
    opt.bomb_glove_crosshair = mod.setting<std::string>("bomb_glove_aim") == "crosshair";
    // "Modified R.Y.N.O." (modified_ryno, owner 1.2.527; were five settings, owner 2026-12-18, RYNO.md): the
    // salvo's later missiles take the green marker's rule (on screen, in front, its reach), a green marker on each
    // enemy they would go at, the salvo only at the enemies marked when it fired (red until ready again), the menus'
    // cursor beep when a marker appears, and picks only in its cone round the crosshair, never behind a wall.
    const bool modified_ryno = mod.setting<bool>("modified_ryno");
    opt.ryno_front = modified_ryno;
    opt.ryno_marks = modified_ryno;
    opt.ryno_hold = modified_ryno;
    opt.ryno_beep = modified_ryno;
    opt.ryno_sight = modified_ryno;
    // "Lock-on markers stay on enemies" (markers_on_enemies, owner 2026-12-18): the green target markers drawn
    // with OpenRAC's own picture sums (world_markers.cpp); the game's sat beside their enemies.
    opt.markers_on_enemies = mod.setting<bool>("markers_on_enemies");
    // The throwing gloves (gloves.cpp, owner 1.2.229): their instant throw is part of "Responsive weapons" (below;
    // "Gloves throw instantly" until 1.2.527); "Glove aiming" (gloves_aim_camera; needs the passive camera, in the
    // needs table); "No vanilla Bomb Glove auto-aim" (gloves_no_classic_lock).
    opt.glove_passive_camera = mod.setting<bool>("gloves_aim_camera");
    opt.glove_no_classic_lock = mod.setting<bool>("gloves_no_classic_lock");

    // "Shoot" (r2_shoot)
    opt.shoot = mod.setting<bool>("r2_shoot");

    // "DualSense (experimental)" (dualsense, 1.2.737; off, the mod never opens the pad) and its parts, the first of them
    // "Trigger strength (%)" (trigger_strength; 0 off): triggers.h.
    opt.triggers.strength = std::clamp(mod.setting<int>("trigger_strength"), 0, 100);
    if (!mod.setting<bool>("dualsense")) {
        opt.triggers.strength = 0;
    }
    opt.triggers.shoot = opt.shoot && mod.setting<bool>("trigger_shoot");
    opt.triggers.empty = mod.setting<bool>("trigger_empty");
    opt.triggers.at_click = mod.setting<bool>("trigger_fires_at_click");
    if (env_var("OPENRAC_UYA_MOVEMENT_NO_PAD") != nullptr) {
        opt.triggers.strength = 0;  // (the tests: never the real pad on the desk)
    }

    // "Keyboard and mouse bindings" (keyboard_bindings): the keys from the bindings file.
    opt.key_bindings = mod.setting<bool>("keyboard_bindings");

    // "Controller camera speed (%)" (camera_speed) and "Controller aim speed (%)" (aim_speed; Camera speed and Aim
    // speed until 1.2.540), 25-200: how fast the stick turns
    // the passive camera when not aiming and while aiming (view_after_input; 1.2.359, MODERN-CAMERA.md step B;
    // 1.2.364: 100% not aiming = Rift Apart's speeds). 0 (never a choice: the sliders start at 25) means not
    // given, as from the test host: 100.
    const auto stick_speed = [](int v) {
        return v <= 0 ? 1.0f : share_of_100(v, 25, 200);
    };
    opt.look_speed = stick_speed(mod.setting<int>("camera_speed"));
    opt.aim_speed = stick_speed(mod.setting<int>("aim_speed"));

    // "Mouse camera speed (%)" (mouse_camera_speed, 1.2.527) and "Mouse aim speed (%)" (aim_mouse_sensitivity, the
    // one mouse setting until 1.2.527), 0 = the mouse doesn't turn it: the mouse turns the passive camera, not aiming
    // and aiming (mouse_aim.cpp). Since 1.2.540 each is a share of OpenRAC's own mouse sensitivity, which it follows with
    // OpenRAC's Invert vertical; Mouse camera speed is a developer setting since. ("Invert mouse", aim_mouse_invert,
    // removed in 1.2.527.)
    opt.mouse_camera_speed = mod.setting<int>("mouse_camera_speed");
    opt.mouse_aim_speed = mod.setting<int>("aim_mouse_sensitivity");
    opt.mouse_aim = opt.mouse_camera_speed > 0 || opt.mouse_aim_speed > 0;

    // "Aiming view" (camera_side, owner 1.2.330): Centred (as before), or Left/Right: while aiming in the
    // passive camera Ratchet stands left of the crosshair and Swap side moves him to its other side
    // (side_step); Swap side's button then no longer opens the map. Anything else: Centred.
    opt.side_view = mod.setting<std::string>("camera_side") == "left_right";
    // "Aim distance" (aim_distance, owner 1.2.331; UYA 1.2.532): Normal: aiming as far back as the camera sits not
    // aiming (the Modern camera at rest; explore_wanted); UYA: UYA's distance (Normal until 1.2.531); Close: closer
    // and a little lower (close_step). Anything else: Normal.
    const std::string aim_distance = mod.setting<std::string>("aim_distance");
    opt.aim_close = aim_distance == "close";
    opt.aim_normal = aim_distance != "close" && aim_distance != "uya";
    // "Camera distance follows its angle" (1.2.357): while not aiming, closer and lower looking up, a little
    // further back looking down (pitch_distance_step, g_cam->pitch_curve).
    opt.pitch_distance = mod.setting<bool>("camera_pitch_distance");
    // "Camera settles back" (camera_settle, 1.2.360, MODERN-CAMERA.md step C; built in 1.2.527): while not aiming and
    // he moves, a while after the camera stick was last touched, the pitch eases back to slightly down
    // (settle_help_next).
    opt.settle = mod.setting<bool>("camera_settle");
    // "Camera follows his running (%)" (1.2.361, MODERN-CAMERA.md step D; 1.2.363 Rift Apart's), 0-100: while
    // not aiming and he runs across the view, it turns his way (follow_rate_next); 100 = Rift Apart's. 0 = off.
    const int follow_percent = std::clamp(mod.setting<int>("camera_follow"), 0, 100);
    opt.follow_on = follow_percent > 0;
    // "Camera distance stretches with his running" (1.2.368, Rift Apart's): while not aiming, further back
    // running away, a little closer running at it (stretch_step).
    opt.stretch = mod.setting<bool>("camera_stretch");
    // "Camera sits closer when not aiming" (1.2.372, Rift Apart's framing): explore_step.
    opt.explore_framing = mod.setting<bool>("camera_framing");
    opt.floor_follow = mod.setting<bool>("camera_floor_follow");
    opt.glide_look = mod.setting<bool>("camera_glide_look");
    // "Camera follows wall jumps" (camera_wall_jump_follow, 1.2.600): Modern and Passive, aiming or not.
    opt.wall_jump_follow = mod.setting<bool>("camera_wall_jump_follow");
    // "Camera follows ledge climbs" (camera_ledge_follow, 1.2.669): Modern and Passive.
    opt.ledge_follow = mod.setting<bool>("camera_ledge_follow");
    opt.smooth_height = mod.setting<bool>("camera_smooth_height");
    opt.soft_walls = mod.setting<bool>("camera_soft_walls");
    opt.shot_glide = mod.setting<bool>("shot_camera_glide");
    opt.shot_along = mod.setting<bool>("shot_along_view");
    opt.away_back = mod.setting<bool>("camera_back_after_vendor");
    // "Smooth return from the game's cameras" (camera_glide_back, 1.2.601): k_ways_in.
    opt.game_back = mod.setting<bool>("camera_glide_back");
    // "Landing views" (camera_landing_views) and "Camera shake" (camera_shake), 1.2.724.
    opt.level_views = mod.setting<bool>("camera_landing_views");
    opt.shake = mod.setting<bool>("camera_shake");
    // "Level camera hints" (camera_level_hints: off / picked / every) and its parts, 1.2.725: level_hints_step.
    const std::string hints = mod.setting<std::string>("camera_level_hints");
    const bool hints_on = hints == "picked" || hints == "every";
    opt.level_everywhere = hints == "every";
    opt.level_framing = hints_on && mod.setting<bool>("camera_level_framing");
    opt.level_turn = hints_on && mod.setting<bool>("camera_level_turn");
    opt.level_locks = hints_on && mod.setting<bool>("camera_level_locks");
    // What vanilla's camera does in four small places (1.2.726), each its own.
    opt.warp_cut = mod.setting<bool>("camera_faces_warps");
    opt.low_ceilings = mod.setting<bool>("camera_low_ceilings");
    opt.platform_turn = mod.setting<bool>("camera_turns_with_platforms");
    opt.fall_watch = mod.setting<bool>("camera_watches_fall");
    opt.magnet_walls = mod.setting<bool>("camera_on_magnet_walls");  // (1.2.729)
    // How the picture changes hands (1.2.727): k_ways_in, mods_cam_off.
    opt.cuts = mod.setting<bool>("camera_cuts_with_game");
    opt.picture_in = mod.setting<bool>("camera_starts_from_picture");
    opt.picture_out = mod.setting<bool>("camera_leaves_from_picture");
    opt.glide_along = mod.setting<bool>("camera_glides_along");
    // "Camera helpers by his move" (camera_move_helpers, 1.2.602): k_camera_moves.
    opt.move_helpers = mod.setting<bool>("camera_move_helpers");
    // "Camera stays on in fixed-direction views" (camera_in_fixed_views, 1.2.603): k_replaced_cameras' line 14.
    opt.fixed_views = mod.setting<bool>("camera_in_fixed_views");
    opt.wall_from_him = mod.setting<bool>("camera_wall_from_him");  // (1.2.610)
    opt.fixed_way = mod.setting<bool>("camera_takes_fixed_way");  // (1.2.609; needs fixed_views: replaced_camera)
    opt.exact_copy = mod.setting<bool>("camera_exact_copy");  // (1.2.607)
    // "Aim assist slowdown (%)", "Aim assist pull (%)" (1.2.647): aim_assist.h. 0: off.
    // The slowdown is literal since 1.2.668 (owner): 30 = the aim camera at 70% of Controller aim speed; 80 at most.
    opt.assist_slowdown = share_of_100(mod.setting<int>("aim_assist_slowdown"), 0, 80);
    opt.assist_pull = share_of_100(mod.setting<int>("aim_assist_pull"));
    opt.glide_hold = uya_movement ? static_cast<float>(mod.setting<int>("glide_hold_time")) / 100.0f : 0.0f;
    opt.glide_mash_gap = static_cast<float>(mod.setting<int>("glide_mash_gap")) / 100.0f;
    // "Wall pull-in time", "Wall look-ahead" (hundredths of a second; 1.2.608)
    opt.wall_in = static_cast<float>(std::clamp(mod.setting<int>("camera_wall_in_time"), 0, 50)) * 0.01f;
    opt.wall_ahead = static_cast<float>(std::clamp(mod.setting<int>("camera_wall_look_ahead"), 0, 100)) * 0.01f;
    // "Camera closest distance" (camera_least_distance, hundredths of a unit; 1.2.606)
    opt.least_distance = static_cast<float>(std::clamp(mod.setting<int>("camera_least_distance"), 30, 200)) * 0.01f;
    // "Camera stays on in every move" (1.2.399): the mod's camera wherever the game runs its follow camera, and
    // in the game's cameras it replaces (camera_may_work).
    opt.every_move = mod.setting<bool>("camera_every_move");
    opt.grapple_momentum = mod.setting<bool>("grapple_keep_momentum");
    opt.grapple_fire_pose = mod.setting<bool>("grapple_fire_pose");
    // Debug "Live camera tuning (camera.txt)" (1.2.362): the passive camera's numbers in a file read live.
    opt.camera_tuning = mod.setting<bool>("camera_tuning");
    // Debug "Recorder: game log" / "Recorder: controller replay" (1.2.365): for the recorder program
    // (recorder_link.h); they do something only while it records.
    opt.recorder_log = mod.setting<bool>("recorder_log");
    opt.controller_replay = mod.setting<bool>("controller_replay");
    // "Movement stick: modern response" (1.2.369): the stick's push in a straight line after a small dead
    // zone, as newer games (stick_response.h).
    opt.stick_response = uya_movement && mod.setting<bool>("move_stick_response");

    // "Responsive weapons" (firing_fixes; "More responsive firing" until 1.2.527, when "Gloves throw instantly",
    // gloves_throw_at_once, joined it)
    opt.free_fire = uya_movement && mod.setting<bool>("firing_free_camera");               // was "free_fire": no camera lock while firing
    moves_cfg.firing_turn = uya_movement && mod.setting<bool>("firing_normal_turn");       // ...and no slow turn (enhanced_moves.h)
    opt.glove_at_once = uya_movement && mod.setting<bool>("gloves_throw_at_once");           // the throwing gloves let go the moment you fire (gloves.cpp)
    extra_cfg.grapple_quiet = opt.grapple_momentum;
    moves_cfg.fire_double_jump = uya_movement && mod.setting<bool>("firing_double_jump");  // was "fire_double_jump": double jump while firing
    extra_cfg.double_jump_throw = uya_movement && mod.setting<bool>("double_jump_glove_throw");  // the Bomb Glove throws in the double jump (1.2.213)
    moves_cfg.throw_gives_way = uya_movement && mod.setting<bool>("standing_throw_gives_way");    // a standing throw ends for the pushed stick (1.2.213)

    // "Responsive wrench" (uya_wrench; "UYA wrench" until 1.2.533): UYA's timing, the combo chaining a frame sooner (matched by hand
    // against the PS2 game), and the hyper-strike's timing with it.
    moves_cfg.wrench = uya_movement && mod.setting<bool>("uya_wrench");  // (enhanced_moves.h); a part of Responsive movement since 1.2.667
    moves_cfg.high_jump_strike = uya_movement && mod.setting<bool>("high_jump_hyper_strike");  // 1.2.664; Responsive movement's since 1.2.666
    moves_cfg.long_jump_strike = uya_movement && mod.setting<bool>("long_jump_hyper_strike");  // 1.2.575; the same

    // The game's camera handling: UYA's but with Camera type Classic (the "UYA camera" switch until 1.2.533).
    opt.camera = camera_mode == "original" ? OMNI_CAMERA_RAC1 : OMNI_CAMERA_UYA;

    // "Strafe wrench throw" (quick_throw)
    // (the launcher's Wrench throw on strafe, and the developer's own switch)
    extra_cfg.quick_throw = mod.setting<bool>("strafe_wrench_throw") && mod.setting<bool>("quick_throw");

    // "Crouch" (r1_button; "Stance" until 1.2.538): crouch [Original] / pack_jump [Pack jump] / combo [Ready]
    extra_cfg.stance_pack_jump = stance == "pack_jump";  // was "no_crouch"
    extra_cfg.stance_combo = stance == "combo";       // was "r1_combo"

    // The throw's upper-body swing animation (was "throw_swing") plays on any standing throw, so it
    // comes with either way of throwing: strafe + Square or Stance + Wrench (Stance set to Combo).
    throw_swing = extra_cfg.quick_throw || extra_cfg.stance_combo;

    // The everyday face (a developer setting since 1.2.528): 0 to 100 percent, how far his face goes toward the crouch's.
    // (The Ready pose, r1_ready_stance and its parts' sliders, until 1.2.651: removed-features/ready_pose_and_layered_sprint.)
    pose_amounts.everyday_face = share_of_100(mod.setting<int>("everyday_face"));

    // "Ready sprint" (r1_sprint; "Stance sprint" until 1.2.538; owner 1.2.527: no longer testing): his run while Stance is held becomes a speed
    // boost; needs Stance not to be the crouch. "Sprint speed (%)" (stance_sprint_speed, owner 1.2.529): 0 to 100 of
    // the most, kSprintMost percent faster than his run (100 = 20% faster, 50 = 10%). (r1_sprint_speed until 1.2.528:
    // 0 to 100 percent faster; a new key so an old saved value isn't read on the new scale.)
    constexpr int kSprintMost = 20;
    // 0 is no speed boost (1.2.599, owner; its own switch r1_sprint until then); the Sprint animation still
    // plays (1.2.624, owner: sprint_shows, below).
    const int sprint_percent = std::clamp(mod.setting<int>("stance_sprint_speed"), 0, 100);
    opt.sprint = sprint_percent > 0;
    opt.sprint_speed = 1.0f + static_cast<float>(sprint_percent * kSprintMost) / 10000.0f;
    // "Ready sprint: Sprint animation" (sprint_animation, 1.2.623): the sprint plays the Sprint animation (sprint_clip.h) in
    // step with his run. Off: the sprint shows nothing (until 1.2.651, his run changed by numbers).
    pose_amounts.sprint_clip = mod.setting<bool>("sprint_animation");
    // "Left hand stays on the weapon" (left_hand_on_weapon, 1.2.659): his left hand keeps one place on a two-handed
    // weapon while he stands, walks, runs or sprints (hand_hold.h); "Left hand steadiness" (left_hand_steady): the
    // seconds that place is steadied over, in hundredths (0: where the game's animation has the hand each tick).
    pose_amounts.ready_pose = share_of_100(mod.setting<int>("r1_stationary_crouch"));
    pose_amounts.hand_hold = mod.setting<bool>("left_hand_on_weapon");
    pose_amounts.hand_steady = share_of_100(mod.setting<int>("left_hand_steady"), 0, 300);

    // The Stance + Wrench throw's catch speed, standing (the game's crouch throw, extras.cpp) or moving
    // (throw_swing.cpp), 100 its own speed to 300 (a developer setting since 1.2.528; built in 1.2.527).
    extra_cfg.catch_speed = share_of_100(mod.setting<int>("r1_throw_catch_speed"), 100, 300);
    pose_amounts.catch_speed = extra_cfg.catch_speed;

    // The weapon demo idles (testing): standing still with such a weapon, its pause menu demo plays
    // as an idle (demo_idle.cpp). A picture only. One setting each.
    opt.demo_idles.blaster = mod.setting<bool>("blaster_demo_idle");
    opt.demo_idles.ryno = mod.setting<bool>("ryno_demo_idle");
    // "Demo browser" (demo_browser, Debug): [ and ] play each item demo on him, named on screen.
    opt.demo_idles.browser = mod.setting<bool>("demo_browser");

    // "Jump height" (uya_jump_height; since 1.2.643: "Higher jumps" 1.2.551-1.2.642, "UYA jump height" until 1.2.527 and
    // in 1.2.550, "UYA jumps" until 1.2.533, "Responsive jumps" until 1.2.549): the heights and the double jump's push;
    // off (Vanilla, the default) / always (UYA, from the start). A stored "heli" (UYA's once the Heli-Pack is unlocked,
    // the default until 1.2.642; the choice is gone, owner 1.2.643) reads as Vanilla.
    {
        const std::string jumps = mod.setting<std::string>("uya_jump_height");
        moves_cfg.jumps = jumps == "always";
        moves_cfg.item_available = g_disc->item_available;
    }

    // Debug: the on-screen views (debug_view.cpp)
    opt.aim_laser = mod.setting<bool>("aim_laser");
    opt.info_panel = mod.setting<bool>("info_panel");
    // "Suck Cannon shot ball" (suck_shot_ball): only with the mod's shot (suck_cannon.cpp).
    opt.shot_ball = mod.setting<bool>("suck_shot_ball");
    // "Gold weapon switch (Comma)" (gold_weapon_switch, Debug, testing): gold_switch.cpp.
    opt.gold_switch = mod.setting<bool>("gold_weapon_switch");
    opt.suck_cone = mod.setting<bool>("suck_cone");
    // "Show lock-on" (lock_on_cone, owner 1.2.565): the lock-on cone and each enemy's lock-on sphere, one switch (two
    // settings 1.2.562-1.2.564: Show lock-on cone, Show lock-on spheres [hit_spheres]).
    opt.lock_cone = mod.setting<bool>("lock_on_cone");
    opt.hit_spheres = opt.lock_cone;
    // "Suck Cannon distance crosshair" (suck_laser_marker, Experimental features since 1.2.293, off by default; owner 1.2.270): lock_cam.cpp.
    opt.suck_laser_marker = mod.setting<bool>("suck_laser_marker");
    // "Arc lines (Slash)" (arc_lines, Debug, owner 1.2.210): the arc a shot or throw would fly, for every lobbing
    // weapon (suck_cannon.cpp, bomb_glove.cpp); Slash shows and hides them all (lob::load_arc_key).
    opt.arc_line = mod.setting<bool>("arc_lines");
    // "Infinite Suck Cannon ammo (End)" (suck_infinite_ammo, Debug, for testing): fired enemies go back into the gun.
    opt.suck_infinite = mod.setting<bool>("suck_infinite_ammo");

    // Debug: "trace", "trace_frames", or OPENRAC_UYA_MOVEMENT_TRACE
    const char* trace_env = env_var("OPENRAC_UYA_MOVEMENT_TRACE");
    const bool trace_env_on = trace_env != nullptr && std::strcmp(trace_env, "1") == 0;
    const bool trace_setting = mod.setting<bool>("trace");  // (both read always: the developer program's status lists them)
    const bool trace_frames_setting = mod.setting<bool>("trace_frames");
    opt.trace = trace_env_on || trace_setting;
    opt.trace_frames = opt.trace && (trace_env != nullptr || trace_frames_setting);
    extra_cfg.trace = opt.trace;
    moves_cfg.trace = opt.trace;

    settle_needs(extra_cfg, pose_amounts, aim_camera_on, passive_camera_on, modern_camera_on, follow_percent);
}

// ==== end of the setting groups ====

// ==== Every setting changes while playing (owner, 1.2.524; connect.h) ====
// Every hook and callback is taken at the start whatever the settings, and each asks its feature's switch each time
// it runs (g_want for this file's own, each file's flags for theirs): off, it passes straight through to the game. A
// setting changed in the game's menu, the launcher or the developer program runs the settings pass (configure) again,
// at a quiet moment: everything takes its new value, nothing is taken. Only the settings developer-settings.json marks
// "start_only" count from the next start (connect.h says why; until 1.2.527 the list k_start_only here): Custom key
// bindings, Live camera tuning, the recorder's two. configure keeps their start's values.
// (The Modified Suck Cannon's blast, part of it since 1.2.527, keeps the start's: its hit watch, which one mod alone
// may hold, is taken only if it was on at the start; suck_cannon.cpp load. The rest of it is live.)
bool setting_is_live(const char* key) {
    const OmniHiddenSetting* h = hidden_setting(key);
    return h == nullptr || !h->start_only;
}

// What each of this file's hooks does now (all taken at the start): the conditions each was once taken on.
enum class Picks { Game, Crosshair, None };  // the Blaster's and gold Devastator's target picks
struct Wants {
    bool level = false;     // Level_UpdatePlay: the end of the level's tick
    bool items = false;     // Hero_UpdateEquippedItems
    bool motion = false;    // Hero_UpdateMotionInput: the movement and extras
    bool advance = false;   // Hero_AdvanceAnimation
    bool turn = false;      // Hero_TurnToHeading
    bool planar = false;    // Hero_SetPlanarVelocity
    bool approach = false;  // Hero_ApproachSpeed
    Picks picks = Picks::Game;
};
Wants g_want;
Options g_start;              // the settings as the start's pass left them (the start-only ones keep these)
bool g_level_hooked = false;  // Level_UpdatePlay taken (else no one camera)
bool g_approach_hooked = false;
std::string g_hooks_missing;  // hook points this OpenRAC refused at the start, for the summary

// A quiet moment to take changed settings (the rule): out of play, or on his feet standing or running, his item not
// firing or thrown, and no shot or bomb the mod flies. So what a feature does over several ticks (a throw, a shot in
// flight, a jump) never has its settings change under it.
bool quiet_now() {
    if (playing()) {
        const int st = state();
        if (!on_foot_now() || (st != G1_STATE_IDLE && st != G1_STATE_RUN)
            || peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM)) != 0
            || peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_THROWN)) != 0) {
            return false;
        }
    }
    return !suck_cannon::busy() && !bomb_glove::busy() && !keeps_target::busy();
}

void configure(openrac::Mod& mod);

// At a tick boundary, after a setting changed: the whole settings pass again, at a quiet moment (false: not yet).
bool settings_changed() {
    if (!quiet_now()) {
        return false;
    }
    configure(*g_mod);
    return true;
}

// ==== The recorder's game log (Debug "Recorder: game log", 1.2.365; recorder_link.h) ====
// Its fields, in the order recorder_fields gives them (recorder_link adds the time before and the pad
// report's bytes after).
constexpr const char* kRecorderFields =
    "fs,level,state,mode,x,y,z,facing,vx,vy,vz,view,eye_x,eye_y,eye_z,cam_yaw,cam_pitch,cam_across,cam_up,"
    "aiming,follow,settle,cam_idle,move_x,move_y,look_x,look_y,held,wall_want,wall_room,wall_hit,wall_len";

// After the level's tick (the camera shown is this tick's): angles in degrees (yaw as atan2, left
// turns +), velocity in units a second, the camera's eye across from his place and up from his feet;
// view 1 = the mod's camera (the passive camera), 0 = the game's own; follow in degrees a second;
// move and look = the sticks as the game read them (pad +0x108, +0x100; forward = y below 0).
std::string recorder_fields() {
    constexpr float to_degrees = OMNI_DEG_PER_RAD;  // radians x this = degrees
    const float fs = read_tick().fs;
    const float per_second = fs > 0.0f ? 60.0f / fs : 0.0f;
    openrac_camera view{};
    bool have = hk.mods_view_shown;
    if (have) {
        view = hk.mods_view;
    } else {
        have = g_mod->camera_view(view);
    }
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS + 4));
    const float hz = peek<float>(hero_at(OMNI_HERO_POS + 8));
    float yaw = 0.0f, pitch = 0.0f, across = 0.0f, up = 0.0f;
    if (have) {
        yaw = std::atan2(view.forward[1], view.forward[0]) * to_degrees;
        pitch = pitch_of(view.forward[2]) * to_degrees;
        across = std::hypot(view.eye[0] - hx, view.eye[1] - hy);
        up = view.eye[2] - hz;
    }
    char line[640];
    std::snprintf(
        line, sizeof line,
        "%.3f,%d,%d,%d,%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%.3f,%.2f,%.2f,%.3f,%.3f,%d,%.1f,%.3f,%.2f,"
        "%.3f,%.3f,%.3f,%.3f,%u,%.3f,%.3f,%d,%.3f",
        fs, g_mod->loaded_level(), peek<int32_t>(hero_at(OMNI_HERO_STATE)), peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)),
        hx, hy, hz, peek<float>(hero_at(OMNI_HERO_FACING)) * to_degrees, peek<float>(hero_at(OMNI_HERO_VELOCITY)) * per_second,
        peek<float>(hero_at(OMNI_HERO_VELOCITY + 4)) * per_second, peek<float>(hero_at(OMNI_HERO_VELOCITY + 8)) * per_second,
        hk.mods_view_shown ? 1 : 0, view.eye[0], view.eye[1], view.eye[2], yaw, pitch, across, up, in_aiming() ? 1 : 0,
        hk.follow_rate * to_degrees, hk.settle_help, hk.cam_idle, peek<float>(pad_at(OMNI_PAD_MOVE_STICK)),
        peek<float>(pad_at(OMNI_PAD_MOVE_STICK + 4)), peek<float>(pad_at(OMNI_PAD_ANALOG)),
        peek<float>(pad_at(OMNI_PAD_ANALOG + 4)), peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)),
        hk.free_distance, hk.wall_room, hk.wall_hit ? 1 : 0, hk.wall_distance);
    return line;
}

// Debug "Live camera tuning (camera.txt)" (1.2.362): the passive camera's line becomes a copy the file
// changes, and the numbers worth trying while playing are put in the file (camera_tuning.h).
void load_camera_tuning(openrac::Mod& mod) {
    g_tuned_cam = *g_cam;
    g_cam = &g_tuned_cam;
    constexpr float a_degree = 0.01745329f;  // a degree in radians, as camera.txt has always counted it
    CameraStyle& c = g_tuned_cam;
    camera_tuning::add("camera_speed", &opt.look_speed, 0.01f, "% how fast the stick turns the camera when not aiming");
    camera_tuning::add("aiming_speed", &opt.aim_speed, 0.01f, "% ...while aiming");
    camera_tuning::add("look_turn", &c.look_turn_top, a_degree, "degrees a second the stick turns it sideways when not aiming, at 100%");
    camera_tuning::add("look_tilt", &c.look_tilt_top, a_degree, "degrees a second the stick tilts it up and down when not aiming, at 100%");
    camera_tuning::add("look_turn_time", &c.look_turn_time, 1.0f, "seconds the stick takes to get up to full speed when not aiming");
    camera_tuning::add("look_up_most", &c.look_tilt_up, a_degree, "degrees it looks up at most when not aiming");
    camera_tuning::add("look_down_most", &c.look_tilt_down, a_degree, "degrees it looks down at most when not aiming (negative)");
    camera_tuning::add("look_limit_ease", &c.look_limit_ease, a_degree, "degrees before each end where it slows down");
    camera_tuning::add("look_axis_snap", &c.look_axis_snap, 1.0f, "a push's other axis counts only when at least this share of the main one");
    camera_tuning::add("follow", &opt.follow, 0.01f, "% how strongly the camera follows his running (100 = Rift Apart's, 0 = off)");
    camera_tuning::add("follow_top", &c.follow_top, a_degree, "degrees a second it turns at most, running sideways");
    camera_tuning::add("follow_ramp", &c.follow_ramp, a_degree, "degrees a second it speeds up by, each second");
    camera_tuning::add("follow_push", &c.follow_push, 1.0f, "how far the stick must be pushed (0-1) before it follows (less: walking)");
    camera_tuning::add("follow_wait", &c.follow_wait, 1.0f, "seconds after you last touched the camera stick before it follows");
    camera_tuning::add("follow_stop", &c.follow_stop, 1.0f, "seconds it takes to stop from full after letting go of the stick");
    camera_tuning::add("follow_from", &c.follow_from, a_degree, "degrees off the camera's way the stick must point before it follows");
    camera_tuning::add("follow_full", &c.follow_full, a_degree, "degrees off where it follows fully");
    camera_tuning::add("follow_fade", &c.follow_fade, a_degree, "degrees off (toward the camera) where it starts following less");
    camera_tuning::add("follow_none", &c.follow_none, a_degree, "degrees off where it stops following");
    camera_tuning::add("wait", &c.help_wait, 1.0f, "seconds after you last touched the camera before the helpers start");
    camera_tuning::add("settle_moving_for", &c.help_moving_for, 1.0f, "seconds he must have been moving before the angle settles back");
    camera_tuning::add("fade_in", &c.help_fade, 1.0f, "seconds the helpers take to come in");
    camera_tuning::add("fade_out", &c.help_drop, 1.0f, "seconds they take to go when he stops");
    camera_tuning::add("settle_angle", &c.settle_pitch, -a_degree, "degrees down the camera settles back to");
    camera_tuning::add("settle_time", &c.settle_time, 1.0f, "seconds it takes to settle back");
    camera_tuning::add("glide_angle", &c.glide_pitch, -a_degree, "degrees down the camera eases to while he glides");
    camera_tuning::add("glide_quick_time", &c.glide_quick_time, 1.0f, "fewest seconds it takes to get there (the pack opened low)");
    camera_tuning::add("glide_half_time", &c.glide_half_time, 1.0f, "seconds each half of the move takes (halfway as he passes the take-off height)");
    camera_tuning::add("glide_height", &c.glide_height, 1.0f, "how high over his feet it looks at in the full glide (lower: he sits higher on screen)");
    camera_tuning::add("glide_drop_out", &c.glide_drop_out, 1.0f, "seconds that point takes to go back up after the glide");
    camera_tuning::add("heli_rise", &c.heli_rise, 1.0f, "Heli-Pack high jump: how far over the take-off floor the camera rises");
    camera_tuning::add("heli_rise_time", &c.heli_rise_time, 1.0f, "...in seconds, then it follows him");
    camera_tuning::add("thruster_rise", &c.thruster_rise, 1.0f, "Thruster-Pack high jump: how far over the take-off floor the camera rises");
    camera_tuning::add("thruster_rise_time", &c.thruster_rise_time, 1.0f, "...in seconds, then it follows him");
    camera_tuning::add("air_follow_time", &c.air_follow_time, 1.0f, "seconds the camera's height takes to go over to following him (glide, after the rise)");
    camera_tuning::add("smooth_air", &c.smooth_air, 1.0f, "Camera height moves smoothly: seconds to 90% of a height change in the air");
    camera_tuning::add("smooth_ground", &c.smooth_ground, 1.0f, "...and on the ground");
    camera_tuning::add("wall_ball", &c.wall_ball, 1.0f, "Camera eases round walls: the wall test's width round the camera");
    camera_tuning::add("wall_hold", &c.wall_hold, 1.0f, "...seconds it stays in after a wall pushed it");
    camera_tuning::add("wall_out_time", &c.wall_out_time, 1.0f, "...seconds to 90% of the way back out");
    camera_tuning::add("swing_height_time", &c.swing_height_time, 1.0f, "On a Swingshot swing point: seconds for the camera's height to follow him 90% (higher = less bobbing)");
    camera_tuning::add("swing_back", &c.swing_back, 1.0f, "...how many times further back the camera sits there (1 = normal)");
    camera_tuning::add("swing_back_ease", &c.swing_back_ease, 1.0f, "...seconds it takes to move into the swing position on a grab");
    camera_tuning::add("swing_back_out", &c.swing_back_out, 1.0f, "...seconds it takes to move back out of it after landing");
    camera_tuning::add("swing_rope_gap", &c.swing_rope_gap, 1.0f, "...how much shorter than the rope the camera stays there (so it never meets the swing point)");
    camera_tuning::add("swing_catch_time", &c.swing_catch_time, 1.0f, "...grabbing the first swing point, how gently the height catches up to him (seconds)");
    camera_tuning::add("shot_in", &c.shot_in, 1.0f, "Smooth missile camera (the Visibomb Gun): seconds the view takes to glide into the missile's");
    camera_tuning::add("shot_in_turned", &c.shot_in_turned, 1.0f, "...seconds when it goes back past the camera");
    camera_tuning::add("shot_out", &c.shot_out, 1.0f, "...and back out of it, when it ended close by");
    camera_tuning::add("game_back", &c.game_back, 1.0f, "Smooth return from the game's cameras: seconds the picture glides to the mod's view");
    camera_tuning::add("shot_clear", &c.shot_clear, 1.0f, "...how near Ratchet's body it gets before he isn't drawn");
    camera_tuning::add("shot_near", &c.shot_near, 1.0f, "...how close to him the missile must end for the glide back");
    camera_tuning::add("distance", &c.distance, 1.0f, "how far behind him the camera sits");
    camera_tuning::add("stretch_away", &c.stretch_away, 0.01f, "% of the distance added for each unit a second he runs away (5.66 = the Vanilla camera's, 4.86 = Rift Apart's)");
    camera_tuning::add("stretch_toward", &c.stretch_toward, 0.01f, "% of the distance taken off for each unit a second he runs at it (2.7)");
    camera_tuning::add("stretch_ease", &c.stretch_ease, 1.0f, "how slowly the stretch comes and goes (seconds; 90% in about 2.3 times this)");
    camera_tuning::add("explore_distance", &c.explore_distance, 1.0f, "how far behind him it sits when not aiming (Camera sits closer)");
    camera_tuning::add("explore_height", &c.explore_height, 1.0f, "how high over his feet it looks from when not aiming");
    camera_tuning::add("close_distance", &c.close_distance, 1.0f, "how far behind him it sits aiming with Aim distance Close");
    camera_tuning::add("close_height", &c.close_height, 1.0f, "how high over his feet it looks from aiming with Aim distance Close");
    camera_tuning::add("height", &c.eye_height, 1.0f, "how high over his feet it looks from");
    std::string why;
    if (!camera_tuning::load(mod, why)) {
        g_cam = &k_passive_camera;
        opt.camera_tuning = false;
        mod.warn("Live camera tuning: off, " + why + ".");
    }
}

// The service another mod asks whether the mod's own camera is on screen (other_cameras.h): a fix to the game's
// follow camera stands aside meanwhile (the hyper-strike camera sweep's, a vanilla fix that left this mod in 1.2.642).
void offer_camera_service(openrac::Mod& mod) {
    static const omni_controls_camera k_service = {
        sizeof(omni_controls_camera), [] { return tags::has(tags::Tag::PassiveCameraShown) ? 1 : 0; }};
    mod.provide(OMNI_CONTROLS_CAMERA_SERVICE, OMNI_CONTROLS_CAMERA_SERVICE_VERSION, k_service);
}

// ==== The tags this file owns (tags.h) ====
// Each answered by the function that decided it before tags existed, so asking the tag gives the
// same answer at the same moment.
void provide_tags() {
    using tags::Tag;
    tags::reset();
    tags::provide(Tag::Playing, playing);
    tags::provide(Tag::OnFoot, on_foot_now);
    tags::provide(Tag::StrafingMode, in_strafing_mode);
    tags::provide(Tag::PassiveCamera, in_passive_camera);
    // The passive camera on screen: asked for, or its aim still held or easing back.
    tags::provide(Tag::PassiveCameraShown, [] {
        return wants_passive_camera() || hk.mods_cam_on || hk.mods_view_shown || hk.mods_cam_release > 0;
    });
    tags::provide(Tag::Aiming, in_aiming);
    tags::provide(Tag::Strafing, [] { return hk.strafing; });
    tags::provide(Tag::Backpedalling, [] { return hk.backpedal; });
    // UYA's flip test, for a Jump the game takes on a landing tick (extras.cpp): strafing, the stick pushed, not forward.
    tags::provide(Tag::FlipOnLanding, [] {
        return opt.flip_chain && hk.strafing && omni_flip_wanted(peek<float>(hero_at(OMNI_HERO_STICK)), hk.sector) != 0;
    });
    tags::provide(Tag::Sprinting, [] { return sprinting(state()); });
    // The sprint's body movement: whenever he runs with Stance held, sped up or not, but not strafing (on the
    // side-step it rocks him from side to side).
    tags::provide(Tag::SprintMoves, [] { return opt.sprint_shows && stance_running(state()) && !hk.strafing; });
}

// The settings pass: reads the settings and hands each feature its values. At the start (connect::first()) it also
// takes every hook and callback, whatever the settings; it runs again whenever a setting changes while playing
// (settings_changed), taking nothing then.
// The end of the level's tick (its camera included), before the picture: the mod's view into the game's camera,
// hidden or off target markers stripped, the debug drawings, the recorder's line. Taken once, at the start.
void take_level_hook(openrac::Mod& mod) {
    g_level_hooked = false;
    try {
        mod.hook<hp::Level_UpdatePlay>([](auto original) {
            const bool more = g_want.level || mods_camera_in_use();
            original();
            prompt_text::after_level_tick();
            if (!more) {
                return;
            }
            grapple_trace(0);
            grapple_trace(1);
            if (mods_camera_in_use()) {
                took_off_step();
                replaced_camera_tick();
                shot_camera_tick();
                mods_cam_taken_step();
                write_pending_view();
                handover_log_tick();
                // Aim assist chooses its enemy for the next tick's camera step (aim_assist.h).
                aim_assist::after_level_tick(in_aiming() && hk.mods_view_shown && hk.blend_w >= 0.999f, hk.mods_view,
                                             tick_seconds());
            }
            water_by_the_view();  // (asks for itself: once more after the view is given back)
            lock_cam::set_reticle_queue(level_at(g_disc->reticle_queue));
            lock_cam::after_level_tick();
            if (opt.suck_straight) {
                suck_cannon::after_level_tick();
            }
            if (opt.ryno_marks) {
                ryno::after_level_tick();
            }
            keeps_target::after_level_tick();  // (always: the Suck Cannon's own shots report whatever the Devastator's setting)
            // (Always: with its parts off it draws nothing, so markers switched off go at once.)
            world_markers::after_level_tick();  // after the queue's other readers (above)
            world_markers::queue_opacity();  // the crosshairs' and reticles' opacity: the queue's last reader
            {
                debug_view::Sphere spheres[debug_view::kSphereMax];
                int n = opt.shot_ball && opt.suck_straight ? suck_cannon::shot_balls(spheres, debug_view::kSphereMax) : 0;
                n += opt.hit_spheres ? lock_cam::enemy_spheres(spheres + n, debug_view::kSphereMax - n) : 0;
                debug_view::set_spheres(spheres, n);
            }
            {
                debug_view::Line lines[debug_view::kLineMax];
                int n = opt.suck_cone ? suck_cone::lines(lines, debug_view::kLineMax) : 0;
                n += opt.lock_cone ? lock_cam::cone_lines(lines + n, debug_view::kLineMax - n) : 0;
                n += opt.arc_line && opt.suck_straight ? suck_cannon::arc_lines(lines + n, debug_view::kLineMax - n) : 0;
                n += opt.arc_line && opt.bomb_glove ? bomb_glove::arc_lines(lines + n, debug_view::kLineMax - n) : 0;
                debug_view::set_lines(lines, n);
            }
            if (opt.recorder_log && recorder_link::logging()) {
                recorder_link::write(recorder_fields());
            }
        });
        g_level_hooked = true;
    } catch (const openrac::Error& e) {
        mod.warn(std::string("one camera and the end-of-tick probe are off: ") + e.what());
    }
}

// Around the item update (inside the hero's update, after his matrices): the gun aims at the crosshair in the
// strafe mode, double-jump-while-firing puts the fire button back.
void take_items_hook(openrac::Mod& mod) {
    mod.hook<hp::Hero_UpdateEquippedItems>([](auto original) {
        if (!g_want.items) {
            original();
            return;
        }
        extras::fire_jump_restore();
        mods_view_this_tick();
        lock_cam::aim_begin();
        if (opt.keeps_target) {
            keeps_target::before_items();
        }
        grapple_quiet::before_items();
        original();
        if (opt.keeps_target) {
            keeps_target::after_items();
        }
        grapple_quiet::after_items();
        lock_cam::aim_end();
    });
    mod.on_frame([] {
        if (mods_camera_in_use()) {
            mods_cam_frame();
        }
        if (!opt.mods_camera) {
            return;
        }
        lock_cam::throw_track();
        if (opt.camera_tuning) {
            camera_tuning::watch();
        }
    });
}

// The hero's own hooks, the pad's report and the follow camera's overrides. Each passes straight through to the
// game (or the next mod) when g_want says its settings are off.
void take_hero_hooks(openrac::Mod& mod) {
    g_hooks_missing.clear();
    mod.hook<hp::Hero_UpdateMotionInput>([](auto original) {
        if (!g_want.motion) {
            original();
            return;
        }
        if (opt.hook_update) {
            on_hero_motion(original);
        } else {
            original();
        }
        mods_view_this_tick();  // the strafe + Square throw is aimed in extras, next
        extras::after_motion_input();
        extras::fire_jump_hide();
    });
    mod.hook<hp::Hero_AdvanceAnimation>([](auto original) {
        if (!g_want.advance) {
            original();
            return;
        }
        on_advance_animation(original);
    });
    mod.hook<hp::Hero_TurnToHeading>([](auto original, int32_t mode, float accel, float damp, float limit) {
        if (!g_want.turn) {
            original(mode, accel, damp, limit);
            return;
        }
        on_turn(original, mode, accel, damp, limit);
    });
    mod.hook<hp::Hero_SetPlanarVelocity>([](auto original, float asked) {
        if (!g_want.planar) {
            original(asked);
            return;
        }
        const float angle_out = extras::planar_angle(asked);  // landing while strafing
        if (opt.hook_velocity) {
            on_planar_velocity(original, angle_out);
        } else {
            original(angle_out);
        }
    });
    // Older OpenRAC builds lack this hook point; the rest of the mod still loads.
    g_approach_hooked = false;
    try {
        mod.hook<hp::Hero_ApproachSpeed>([](auto original, float rise, float fall) {
            if (!g_want.approach) {
                original(rise, fall);
                return;
            }
            on_approach_speed(original, rise, fall);
        });
        g_approach_hooked = true;
    } catch (const openrac::Error& e) {
        g_hooks_missing = std::string(" No speed hook, so running speeds stay vanilla (") + e.what() + ").";
    }
    // The weapons' target picks. Target reticles off: they find nothing, so shots go along the aim and the
    // markers drawn on targets go too (drones, the Glove of Doom's agents and the Tesla Claw's arc still find
    // their own; the R.Y.N.O.'s is ryno.cpp's). Auto-aim on the crosshair's enemy, and the homing rule (only what
    // gets the green marker, or would with the reticles hidden): the Blaster's pick is the mod's in the passive
    // camera (lock_cam::crosshair_target), and the gold Devastator's missiles never pick new targets of their own.
    // The Devastator's lock is set in lock_cam.
    try {
        mod.hook<hp::Weapon_Blaster_PickTarget>([](auto original, int32_t ignore, std::uint32_t from,
                                                   std::uint32_t yaw, std::uint32_t pitch) -> std::uint32_t {
            if (g_want.picks == Picks::None) {
                return 0;
            }
            gaddr target = 0;
            if (g_want.picks == Picks::Crosshair && lock_cam::crosshair_target(target)) {
                return target;
            }
            return original(ignore, from, yaw, pitch);
        });
        mod.hook<hp::Weapon_GoldDevastator_PickTarget>(
            [](auto original, std::uint32_t missile, std::uint32_t data, std::uint32_t skip) {
                if (g_want.picks == Picks::None
                    || (g_want.picks == Picks::Crosshair && lock_cam::homing_rule_on(G1_ITEM_DEVASTATOR))) {
                    return;
                }
                original(missile, data, skip);
            });
    } catch (const openrac::Error& e) {
        g_hooks_missing += std::string(" Target picks: partly unavailable (") + e.what() + ").";
    }
    mod.hook<hp::Pad_ProcessReport>([](auto original, gaddr pad_address, gaddr report, int32_t size) {
        // extras undoes its edits before the poll (always: a part switched off still puts back what it
        // changed) and reads Stance and the crouch buttons after the strafe took its buttons.
        const bool first_pad = pad_address == g_disc->pad;
        if (first_pad) {
            camera_out_of_play();
            extras::pad_before();
        }
        on_pad_report(original, pad_address, report, size);
        if (first_pad) {
            extras::pad_after();
        }
    });
    mod.hook<hp::FollowCamera_ApplyOverrides>([](auto original, gaddr cam) {
        follow_camera_hook(original, cam);
    });
}

// What is on, as one line for the log (the settings pass ends with it).
std::string settings_summary(openrac::Mod& mod, bool strafe, bool extra, const throw_swing::Amounts& pose_amounts,
                             bool throw_swing) {
    const bool everyday_face = pose_amounts.everyday_face > 0.0f;
    std::string summary = "Disc: " + std::string(mod.version());
    summary += std::string(". Running: ") + (enhanced_moves::config().running ? "Responsive" : "Vanilla");
    summary += std::string(". Air control: ") + (enhanced_moves::config().air ? "Responsive" : "Vanilla");
    summary += ". Strafe: ";
    if (!strafe) {
        summary += "Off";
    } else {
        summary += "on";
        summary += opt.flips ? ", flips" : "";
        summary += ", hip twist";
    }
    if (opt.shoot) {
        summary += ". Shoot";
    }
    if (opt.triggers.strength > 0) {
        summary += ". DualSense triggers: " + std::to_string(opt.triggers.strength) + "%";
    }
    if (opt.key_bindings) {
        summary += ". Keyboard bindings";
    }
    if (opt.side_view) {
        summary += ". Aiming view: left/right (Swap side)";
    }
    if (opt.aim_close) {
        summary += ". Aiming distance: close";
    } else if (!opt.aim_normal) {
        summary += ". Aiming distance: UYA";
    }
    if (opt.pitch_distance) {
        summary += ". Camera distance follows its angle";
    }
    if (opt.settle) {
        summary += ". Camera angle settles back";
    }
    if (opt.follow_on) {
        summary += ". Camera follows his running: " + std::to_string(std::lround(opt.follow * 100.0f)) + "%";
    }
    if (opt.stretch) {
        summary += ". Camera distance stretches with his running";
    }
    if (opt.explore_framing) {
        summary += ". Camera sits closer when not aiming";
    }
    if (opt.floor_follow) {
        summary += ". Camera follows the ground under him";
    }
    if (opt.glide_look) {
        summary += ". Camera looks down while gliding";
    }
    if (opt.wall_jump_follow) {
        summary += ". Camera follows wall jumps";
    }
    if (opt.ledge_follow) {
        summary += ". Camera follows ledge climbs";
    }
    if (opt.smooth_height) {
        summary += ". Camera height moves smoothly";
    }
    if (opt.soft_walls) {
        summary += ". Camera eases round walls";
    }
    if (opt.every_move) {
        summary += ". Camera stays on in every move";
    }
    if (opt.shot_glide) {
        summary += ". Smooth missile camera";
    }
    if (opt.away_back) {
        summary += ". Camera back after the vendor";
    }
    if (opt.game_back) {
        summary += ". Smooth return from the game's cameras";
    }
    if (opt.level_views) {
        summary += ". Landing views";
    }
    if (opt.shake) {
        summary += ". Camera shake";
    }
    if (opt.level_framing || opt.level_turn || opt.level_locks) {
        summary += std::string(". Level camera hints") + (opt.level_everywhere ? " on every planet" : "")
                   + (opt.level_framing ? ", distance and height" : "") + (opt.level_turn ? ", turning" : "")
                   + (opt.level_locks ? ", the locked stick" : "");
    }
    if (opt.warp_cut) {
        summary += ". Camera faces his way after a warp";
    }
    if (opt.low_ceilings) {
        summary += ". Camera lowers under low ceilings";
    }
    if (opt.platform_turn) {
        summary += ". Camera turns with turning platforms";
    }
    if (opt.fall_watch) {
        summary += ". Camera watches him fall";
    }
    if (opt.magnet_walls) {
        summary += ". Camera tilts on Magneboots walls";
    }
    if (opt.cuts || opt.picture_in || opt.picture_out || opt.glide_along) {
        summary += std::string(". Between the game's cameras and the mod's:") + (opt.cuts ? " cuts with the game," : "")
                   + (opt.picture_in ? " in from the picture shown," : "") + (opt.picture_out ? " out from it," : "")
                   + (opt.glide_along ? " gliding along with him," : "");
        summary.pop_back();
    }
    if (opt.move_helpers) {
        summary += ". Camera helpers by his move";
    }
    if (opt.fixed_views) {
        summary += ". Camera stays on in fixed-direction views";
    }
    if (opt.grapple_momentum) {
        summary += ". Grapple lets him move until the pull";
    }
    if (opt.grapple_fire_pose) {
        summary += ". Grapple: his upper body fires the Swingshot";
    }
    if (opt.stick_response) {
        summary += ". Movement stick: modern response";
    }
    if (opt.look_speed != 1.0f || opt.aim_speed != 1.0f) {
        summary += ". Controller camera speed " + std::to_string(std::lround(opt.look_speed * 100.0f)) + "%, aiming "
                   + std::to_string(std::lround(opt.aim_speed * 100.0f)) + "%";
    }
    if (opt.mouse_aim) {
        summary += ". The mouse turns the passive camera (" + std::to_string(opt.mouse_camera_speed) + "%, aiming "
                   + std::to_string(opt.mouse_aim_speed) + "% of OpenRAC's mouse sensitivity)";
    }
    summary += std::string(". Wrench: ") + (enhanced_moves::config().wrench ? "Responsive" : "Vanilla");
    summary += std::string(". Camera handling: ") + (opt.camera == OMNI_CAMERA_UYA ? "UYA" : "Vanilla");
    if (extra && !extras::describe().empty()) {
        summary += ". Omni Controls: " + extras::describe();
    }
    if (throw_swing) {
        summary += ", throw swing (head kept)";
    }
    summary += demo_idle::summary();
    if (opt.crosshair_targeting && opt.reticles != lock_cam::Reticles::Off) {
        summary += ", auto-aim on the crosshair's enemy";
    }
    if (opt.suck_straight) {
        summary += ", Modified Suck Cannon";
        summary += opt.suck_blast ? " (its burst blasts, gold twice as strong)" : "";
        summary += opt.suck_face_camera ? " (fired enemies face the camera's way)" : "";
        summary += opt.suck_shot.fired_pose ? " (fired enemies leave in their flying pose)" : "";
        if (opt.suck_shot.spin > 0.0f) {
            summary += opt.suck_shot.spin_way == suck_cannon::SpinWay::kClockwise ? " (fired enemies spin clockwise "
                                                                                  : " (fired enemies roll forward ";
            summary += std::to_string(static_cast<int>(opt.suck_shot.spin)) + " turns a second)";
        }
        summary += opt.suck_shot.arc ? " (fires in an arc)" : " (fires straight)";
        summary += opt.suck_shot.range_burst ? " (bursts at its range)" : "";
        summary += opt.suck_shot.direct_hit ? "" : " (no direct hit damage)";
            summary += opt.suck_pull_aim ? " (pulls where the camera looks)" : "";
    }
    if (opt.bomb_glove) {
        summary += ", Modified Bomb Glove";
    }
    if (opt.glove_at_once) {
        summary += ", gloves throw instantly";
    }
    if (opt.glove_passive_camera) {
        summary += ", gloves aim with the passive camera";
    }
    if (opt.glove_no_classic_lock) {
        summary += ", gloves: no lock-on in the Active Camera (Vanilla)";
    }
    if (opt.gold_switch) {
        summary += ", gold weapon switch (,)";
    }
    if (everyday_face) {
        summary += ", everyday crouch face " + std::to_string(std::lround(pose_amounts.everyday_face * 100.0f)) + "%";
    }
    if (opt.sprint) {
        summary += ", Ready sprint +" + std::to_string(static_cast<int>(std::lround((opt.sprint_speed - 1.0f) * 100.0f))) + "%";
        if (opt.sprint_shows) {
            summary += " (the Sprint animation)";
        }
    } else if (opt.sprint_shows) {
        summary += ", Ready run: the Sprint animation, no speed boost";
    }
    if (opt.trace) {
        summary += ". Trace: on";
    }
    return summary;
}

void configure(openrac::Mod& mod) {
    const bool first = connect::first();
    opt = Options{};
    extras::Config extra_cfg;
    enhanced_moves::Config moves_cfg;
    bool throw_swing = false;
    throw_swing::Amounts pose_amounts;
    read_options(mod, extra_cfg, moves_cfg, throw_swing, pose_amounts);
    if (!first) {
        // The start-only settings keep the start's values (developer-settings.json's start_only; setting_is_live).
        opt.key_bindings = g_start.key_bindings;
        opt.recorder_log = g_start.recorder_log;
        opt.controller_replay = g_start.controller_replay;
        opt.camera_tuning = g_start.camera_tuning;
        if (opt.camera_tuning) {
            g_cam = &g_tuned_cam;  // (read_options put the plain line back)
        }
    }

    const bool strafe = opt.strafe_on;
    const bool movement = strafe || moves_cfg.running || moves_cfg.air || moves_cfg.wrench;
    // The recorder's controller replay first, then the keyboard bindings: their pad callbacks replace
    // the buttons before every other feature's reads them (the keyboard's stand aside while a replay plays).
    if (first && opt.camera_tuning) {
        load_camera_tuning(mod);
    }
    if (first && (opt.recorder_log || opt.controller_replay)) {
        std::string why;
        if (!recorder_link::load(mod, opt.recorder_log, opt.controller_replay, kRecorderFields, why)) {
            opt.recorder_log = false;
            opt.controller_replay = false;
            mod.warn("Recorder link: off, " + why + ".");
        }
    }
    stick_response::Shape stick_shape;
    stick_shape.dead_zone = static_cast<float>(std::clamp(mod.setting<int>("move_stick_dead_zone"), 0, 40)) * 0.01f;
    stick_shape.full_at = static_cast<float>(std::clamp(mod.setting<int>("move_stick_full_at"), 60, 100)) * 0.01f;
    stick_shape.curve = 1.0f + static_cast<float>(std::clamp(mod.setting<int>("move_stick_curve"), 0, 100)) * 0.01f;
    opt.stick_response = stick_response::load(mod, opt.stick_response, opt.trace, stick_shape);
    if (first && opt.key_bindings) {
        std::string why;
        opt.key_bindings = key_bindings::load(mod, opt.buttons, opt.trace, why);
        if (!opt.key_bindings) {
            mod.info("Keyboard and mouse bindings: off, " + why + "; OpenRAC's own keys are used.");
        }
    }
    // The player's Strafe input, Hold or Toggle: after the keyboard's buttons, before every other reader of it.
    // Asked by strafing, or by a block on while Strafe is held.
    opt.strafe_toggle = opt.strafe_toggle && strafe;
    strafe_input::load(mod, opt.buttons.strafe, opt.strafe_toggle, opt.trace,
                       opt.strafe_on || opt.modes.movement == modes::OnWhen::StrafeHeld
                           || opt.modes.camera == modes::OnWhen::StrafeHeld
                           || opt.modes.aiming == modes::OnWhen::StrafeHeld);
    opt.triggers.buttons = opt.buttons;
    opt.triggers.trace = opt.trace;
    triggers::load(mod, opt.triggers);  // (after the keys, before extras reads the report)
    opt.mouse_aim = mouse_aim::load(mod, opt.mouse_aim ? opt.mouse_camera_speed : 0, opt.mouse_aim ? opt.mouse_aim_speed : 0);
    // Swingshot steers with the camera: after the modern response and the keys, so it straightens their stick.
    enhanced_moves::set(moves_cfg);  // (extras' hooks ask its parts)
    const bool extra = extras::load(mod, extra_cfg);
    opt.hook_update = movement;
    opt.hook_velocity = strafe || moves_cfg.running;

    shoot::load(opt.shoot, opt.buttons.shoot);
    if (first) {
        offer_camera_service(mod);
    }
    water_jump_fish::load(mod, opt.water_jump_fish, opt.trace);
    thruster_flames::load(mod, opt.thruster_flames);
    if (first) {
        lock_cam::load(mod, opt.trace, *g_disc);
    }
    lock_cam::set_reticles(opt.reticles);
    lock_cam::set_shot_along_view(opt.shot_along);
    lock_cam::set_crosshair_targeting(G1_ITEM_BLASTER, opt.blaster_crosshair_aim);
    lock_cam::set_crosshair_targeting(G1_ITEM_DEVASTATOR, opt.devastator_crosshair_aim);
    lock_cam::set_crosshair_targeting(G1_ITEM_SUCK_CANNON, opt.suck_crosshair_aim);
    lock_cam::set_cones(opt.mouse_cone, opt.pad_cone);
    lock_cam::set_enemy_lock_on_size(share_of_100(mod.setting<int>("enemy_lock_on_size")));  // 1.2.720
    aim_assist::set(opt.assist_slowdown, opt.assist_pull, opt.trace);
    glide_hold::set(opt.glide_hold, opt.glide_mash_gap);
    lock_cam::set_target_objects(opt.target_objects);
    world_markers::set_opacity(opt.crosshair_opacity, opt.reticle_opacity);
    world_markers::set_crosshair_size(opt.crosshair_size);
    world_markers::set_hidden(opt.reticles != lock_cam::Reticles::Shown);
    lock_cam::set_facing_aim(opt.suck_facing);
    lock_cam::set_laser_marker(opt.suck_laser_marker);

    // The weapons' own parts: each takes its hooks at the start whatever its setting, and says whether it is on.
    std::string suck_why;  // why the Suck Cannon setting is off, for the summary
    opt.suck_straight = suck_cannon::load(mod, opt.suck_straight, opt.trace, opt.suck_blast, opt.suck_face_camera,
                                          opt.suck_shot, opt.arc_line, opt.suck_infinite, opt.suck_pull_aim, suck_why);
    std::string bomb_why;  // why the Bomb Glove setting is off, for the summary
    opt.bomb_glove = bomb_glove::load(mod, opt.bomb_glove, opt.trace, opt.arc_line, opt.bomb_glove_crosshair, bomb_why);
    {
        gloves::Settings gs;
        gs.at_once = opt.glove_at_once;
        gs.passive_camera = opt.glove_passive_camera;
        gs.no_classic_lock = opt.glove_no_classic_lock;
        gs.modified_bomb = opt.bomb_glove;
        opt.gloves = gloves::load(mod, gs, opt.trace, bomb_why);
        if (!opt.gloves) {
            opt.bomb_glove = false;  // its aim runs in the glove's update
            opt.glove_at_once = false;
            opt.glove_passive_camera = false;
            opt.glove_no_classic_lock = false;
        }
    }
    opt.arc_line = opt.arc_line && (opt.suck_straight || opt.bomb_glove);
    if (first) {
        lob::load_arc_key(mod);  // the Slash key: every arc line
    }

    // After the level's tick (its camera included), before the picture: write the strafe view into the
    // game's camera, and strip hidden/off target markers.
    g_want.level = opt.mods_camera || opt.reticles != lock_cam::Reticles::Shown || opt.suck_straight || opt.hit_spheres
                   || opt.shot_ball || opt.suck_cone || opt.lock_cone || opt.arc_line || opt.recorder_log
                   || (opt.lock_camera && opt.crosshair_enemy_colour)  // the green marker rule
                   || opt.ryno_marks || opt.markers_on_enemies || opt.keeps_target
                   || opt.crosshair_opacity < 1.0f || opt.reticle_opacity < 1.0f || opt.crosshair_size != 1.0f;  // world_markers::queue_opacity
    if (first) {
        take_level_hook(mod);
    }
    if (!g_level_hooked) {
        opt.one_camera = false;
    }

    // Around the item update (inside the hero's update, after his matrices): the gun aims at the
    // crosshair in the strafe mode, double-jump-while-firing puts the fire button back.
    grapple_quiet::set_on(opt.grapple_momentum, opt.trace);
    g_want.items = opt.strafe_on || moves_cfg.fire_double_jump || extra_cfg.double_jump_throw
                   || opt.grapple_momentum || opt.suck_facing;
    if (first) {
        take_items_hook(mod);
    }

    debug_view::load(mod, opt.aim_laser, opt.info_panel,
                     opt.demo_idles.browser || (opt.crosshair_browser && opt.lock_camera), opt.hit_spheres || opt.shot_ball || opt.suck_cone || opt.lock_cone || opt.arc_line);

    if (first) {
        skeleton::reset();
    }
    throw_swing::load(mod, throw_swing, opt.grapple_fire_pose, pose_amounts, opt.trace);
    opt.demo_idle = demo_idle::load(mod, opt.demo_idles, opt.trace);
    if (first && opt.trace && opt.demo_idles.browser) {  // (both on the ] key since 1.2.366)
        mod.warn("Demo browser: its ] key also writes the Trace mark.");
    }

    // The gold switch and the crosshair browser both use the , key: the browser keeps it.
    std::string gold_why;
    if (opt.gold_switch && opt.crosshair_browser && opt.lock_camera) {
        opt.gold_switch = false;
        mod.warn("Gold weapon switch is off: the Crosshair browser uses the same key (,).");
    }
    opt.gold_switch = gold_switch::load(mod, opt.gold_switch, *g_disc, gold_why);
    // Target reticles Off: the R.Y.N.O.'s pick finds nothing (ryno.cpp), so its own parts stand aside.
    std::string ryno_why;
    opt.ryno_marks = opt.ryno_marks && opt.ryno_front && opt.reticles != lock_cam::Reticles::Off;
    // The green markers the mod draws itself (its pictures first: the R.Y.N.O.'s marks need them).
    std::string markers_why;
    opt.keeps_target = opt.keeps_target && opt.reticles != lock_cam::Reticles::Off;  // Off: no lock-on, nothing marked
    if (!world_markers::load(mod, opt.markers_on_enemies, opt.ryno_marks || opt.keeps_target || opt.suck_straight,
                             markers_why)) {
        opt.markers_on_enemies = false;
    }
    opt.ryno_front = ryno::load(mod, opt.ryno_front, opt.reticles == lock_cam::Reticles::Off, opt.trace, opt.ryno_marks, opt.ryno_hold,
                                opt.ryno_beep, opt.ryno_sight, ryno_why);
    opt.ryno_marks = opt.ryno_marks && opt.ryno_front;
    opt.keeps_target = keeps_target::load(mod, opt.keeps_target, opt.trace, markers_why);

    // The Omni Controls Developer program's link (developer_link.h): its changes count from the next settings pass.
    // Opt-in (1.2.632): only with OPENRAC_UYA_MOVEMENT_DEVELOPER=1 in the game's environment. Without it the mod
    // never looks for the program's file, so nothing that can write to the mod's data folder changes a setting.
    if (first) {
        const char* developer = env_var("OPENRAC_UYA_MOVEMENT_DEVELOPER");
        if (developer != nullptr && std::strcmp(developer, "1") == 0) {
            developer_link::load(mod);
            trigger_tuning::load(mod);
            mod.info("Developer link: on (OPENRAC_UYA_MOVEMENT_DEVELOPER=1)");
        }
    }

    // The mod's one overlay callback, for every part that added a drawer above (overlay.h).
    if (first && !overlay::start(mod)) {
        debug_view::no_overlay(mod);
        world_markers::stop();  // the game draws its markers as ever
        if (opt.markers_on_enemies || opt.ryno_marks) {
            markers_why += " Target reticles stay on enemies and the Modified R.Y.N.O.'s reticles: off (this OpenRAC "
                           "can't draw on screen).";
        }
    }

    // Game functions only the strafe calls (its camera requests, and footsteps when backpedalling).
    if (first) {
        g_orbit_clamp = mod.function<ClampCall>(g_disc->orbit_clamp);
        g_start_slide = mod.function<NoArgCall>(g_disc->start_slide);
        g_lateral_spring = mod.function<TwoFloatCall>(g_disc->lateral_spring);
        g_play_sound = mod.function<SoundCall>(g_disc->play_sound);
    }
    if (strafe && (g_orbit_clamp == nullptr || g_start_slide == nullptr || g_lateral_spring == nullptr)) {
        throw openrac::Error("Omni Controls: a game function strafing needs is missing on this disc");
    }

    // Each hook does its work only for the settings that need it, so any one setting works alone, and passes
    // straight through to the game (or the next mod) when it has nothing to do. Two always have something: the pad's
    // report and the follow camera's overrides ("Controller camera speed" sets the vanilla camera's turn speed
    // whatever else is on, 1.2.531), so they have no switch here.
    g_want.motion = movement || extra;
    g_want.advance = movement || extra_cfg.stance_combo;
    g_want.turn = strafe || moves_cfg.running || moves_cfg.wrench || opt.free_fire;
    g_want.planar = extra || opt.hook_velocity;
    g_want.approach = moves_cfg.running || moves_cfg.wrench || opt.sprint;
    g_want.picks = opt.reticles == lock_cam::Reticles::Off ? Picks::None : opt.crosshair_targeting ? Picks::Crosshair : Picks::Game;
    if (first) {
        take_hero_hooks(mod);
    }

    std::string missing;

    missing += suck_why;
    missing += bomb_why;
    missing += gold_why;
    missing += ryno_why;
    missing += markers_why.empty() ? std::string() : " " + markers_why;
    if (g_want.approach || g_want.picks != Picks::Game) {
        missing += g_hooks_missing;
    }
    // One summary line in the log.
    std::string summary = settings_summary(mod, strafe, extra, pose_amounts, throw_swing);
    summary += "." + missing;
    mod.info(first ? summary : "Settings changed while playing. " + summary);
    developer_link::taken(g_used);  // the developer program's status file, and its note on screen

    if (first && !g_approach_hooked && g_want.approach) {
        mod.warn("This OpenRAC is too old for part of the mod: running speeds stay vanilla, and "
                 "the hyper-strike from high up doesn't drive forward. Update OpenRAC to get them.");
    }
}

}  // namespace

void load(openrac::Mod& mod) {
    g_mod = &mod;
    connect::begin_first();  // (the tests load the mod several times)
    provide_tags();
    g_disc = omni_find_disc(std::string(mod.version()).c_str());
    if (!g_disc) {
        throw openrac::Error("Omni Controls supports the PAL v2.00 and NTSC-U v1.00 discs only; this one is "
                             + std::string(mod.version()));
    }
    game::bind(mod, *g_disc);
    hk = Hooks{};
    configure(mod);
    g_start = opt;
    {
        // The settings in OpenRAC's own menu (settings_menu.h).
        std::string why;
        if (!settings_menu::load(mod, opt.trace, settings_menu::Live{setting_is_live, settings_changed, developer_link::poll}, why)) {
            mod.info(why.substr(why.empty() ? 0 : 1));
        }
    }
    connect::end_first();
}

void unload() { triggers::unload(); }

}  // namespace omni_controls::rac1
