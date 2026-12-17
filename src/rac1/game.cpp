// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls, first game: the hook layer. The movement decisions themselves are plain functions
// in move/ (run, air, strafe, camera, wrench) with no game memory; this file reads the game into
// them and writes back what they decide. Addresses: data/addresses.h; hero/pad offsets: data/memory.h.
//
// One tick, in hook order:
//   pad report        undo last tick's pad and camera edits; hide the strafe and shoot buttons from the hero code while the
//                     strafe owns them; R2 shoots
//   animation         undo last tick's hero edits; cap the speed after a mod-made stop; UYA's run
//                     rate; the backwards walk/run
//   hero update       before: the tick's numbers, the flip's drift, the jump's air speed, the run's
//                     memory. Inside: the turn, the speed and the velocity hooks give UYA's numbers.
//                     After: the hip twist, then one-tick edits that make the game's own transitions
//                     pick UYA's outcome (stops, jumps, flips, wrench timing)
//   follow camera     the strafe's camera requests and the stick's turn speed
#ifdef _WIN32
// Only this one Windows call: windows.h's macros (near, far, small...) would clash with names here.
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*,
                                                                               unsigned long);
#endif
#include "rac1/game.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>

#include "openrac/games/rac1.hpp"
#include "rac1/move/air.h"
#include "rac1/move/camera.h"
#include "rac1/data/addresses.h"
#include "rac1/bindings.h"
#include "rac1/debug_view.h"
#include "rac1/extras.h"
#include "rac1/fix_glove_empty_sound.h"
#include "rac1/fix_glove_throw_sound.h"
#include "rac1/fix_hyperstrike_turn.h"
#include "rac1/game_access.h"
#include "rac1/gold_switch.h"
#include "rac1/move/pad.h"
#include "rac1/move/run.h"
#include "rac1/data/memory.h"
#include "rac1/data/weapons.h"
#include "rac1/crosshair.h"
#include "rac1/quick_select.h"
#include "rac1/r2_shoot.h"
#include "rac1/lock_cam.h"
#include "rac1/skeleton.h"
#include "rac1/suck_cannon.h"
#include "rac1/bomb_glove.h"
#include "rac1/gloves.h"
#include "rac1/lob.h"
#include "rac1/suck_cone.h"
#include "rac1/tags.h"
#include "rac1/demo_idle.h"
#include "rac1/move/strafe.h"
#include "rac1/throw_swing.h"
#include "rac1/uya.h"
#include "rac1/move/wrench.h"
#ifdef OMNI_RELEASE
#include "release_fixed.h"  // made by tools/make_release.py in the release build's folder
#endif

namespace omni_controls::rac1 {

namespace {

using openrac::gaddr;
namespace hp = openrac::rac1;

// What the launcher settings switched on, read once at load (see "Setting groups" in read_options).
struct Options {
    // Movement
    bool ground = true;         // UYA running, turning and stopping
    bool air = true;            // UYA jump air speed
    bool keep_momentum = true;  // strafe side timers count down off the run too
    bool free_fire = false;     // firing doesn't lock the camera or slow the turn
    bool qs_keep_moving = true; // the quick select open: the strafe button (strafe, camera) and his stick kept
    bool qs_pause = true;       // the quick select held open: the world held
    bool qs_watch = false;      // the quick select's ring is watched (either of the two above)
    // Strafe
    bool strafe_on = false;     // the strafe is on (uya_strafe)
    Bindings buttons;           // the mod's actions' buttons (bindings.h): the one place a keybind would set them
    bool flips = true;
    // lock-strafe camera and aiming (lock_cam.cpp)
    bool held_aim = false;      // UYA's lock-strafe camera
    bool one_camera = false;    // ...written into the game's own camera (off if its hook is missing)
    bool lock_camera = false;   // crosshairs drawn in the strafe mode
    bool crosshair_grow = false;  // ...growing in when they appear
    bool crosshair_enemy_colour = false;  // ...grey, red on an enemy
    bool crosshair_browser = false;       // Debug: , and . show each of the game's crosshairs
    bool hit_spheres = false;             // Debug: enemies' hit spheres drawn
    bool shot_ball = false;               // Debug: a blue ball on each Suck Cannon shot
    bool suck_cone = false;               // Debug: the Suck Cannon's pull cone drawn
    bool suck_laser_marker = false;       // Experimental: the Suck Cannon's distance crosshair, where the laser ends (aim camera)
    bool arc_line = false;                // Debug: the lobbing weapons' arcs drawn (Slash)
    bool suck_infinite = false;           // Debug: infinite Suck Cannon ammo on F9
    int reticles = 0;           // target reticles: 0 shown, 1 hidden, 2 off
    bool crosshair_targeting = false;  // the Blaster's and Devastator's auto-aim: the crosshair's enemy only
    bool suck_straight = false;  // the Suck Cannon's fired enemies fly straight, no target, no tumble
    bool suck_blast = false;     // ...and its shots' burst blasts what is around it (gold: twice as strong)
    bool suck_face_camera = false;  // ...and its fired enemies face the camera's way
    suck_cannon::ShotSettings suck_shot;  // ...and its shot's arc, speed, and burst at its range
    bool suck_pull_aim = false;  // ...and its pull aims up and down where the camera looks
    bool bomb_glove = false;     // Modified Bomb Glove (bomb_glove.cpp)
    bool bomb_glove_crosshair = false;  // ...its aim: Crosshair, else Floor (bomb_glove_aim)
    bool glove_at_once = false;  // Gloves throw instantly (gloves.cpp)
    bool glove_aim_camera = false;  // Gloves aim with the aim camera (gloves.cpp)
    bool glove_no_classic_lock = false;  // Gloves: no lock-on in the classic camera (gloves.cpp)
    bool gloves = false;         // gloves.cpp runs
    bool gold_switch = false;    // Debug: the , key turns the weapon in hand gold or back (gold_switch.cpp)
    // Buttons and wrench
    bool r2_shoot = false;      // R2 is Circle, when it isn't a strafe button
    bool sprint = false;        // R1 held while running: faster (R1 button not crouching)
    float sprint_speed = 1.10f; // ...by this much (1.10 = 10% faster)
    bool wrench = true;         // UYA wrench timing
    int combo_early = 0;        // the combo's next swing opens this many frames sooner
    // Camera turn speed: OMNI_CAMERA_UYA or OMNI_CAMERA_RAC1 (move/camera.h)
    int camera = OMNI_CAMERA_UYA;
    bool pause_classic_hyperstrike_turn = false;
    bool fix_double_glove_throw_sound = false;
    bool fix_glove_empty_sound = false;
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
    bool hook_pad = false;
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
    bool strafe_view = false;  // the strafe's view (camera, crosshairs, aim) is on: strafing, or where the game moves him
    int sector = OMNI_STICK_FORWARD;
    int last_state = -1;
    std::string decided;     // what the mod did this tick (trace)
    // ---- Pad ----
    bool strafe_held = false;  // the strafe's button is down (read before it's hidden from the game)
    std::uint32_t pad_r1 = 0;  // R1 a flip added to the held buttons
    RingEdit ring_edits[64];
    int ring_edit_count = 0;

    // ---- Hero words edited for the transitions ----
    TickEdit hero_edits[4];
    int hero_edit_count = 0;
    int edited_state = -1;
    bool idle_clamp = false;  // a mod-made stop: cap the speed next tick

    // ---- Running and strafing ----
    omni_run_memory flags{};
    omni_side_timers sides{};
    float k = 1.0f;            // the run's acceleration share, from the turn
    float strafe_rate = 0.0f;  // the strafe turn's yaw rate
    float strafe_yaw = 0.0f;   // the stick's direction while strafing
    bool flip_steered = false;
    bool flipping = false;     // mid-way through a flip the mod set up
    bool flip_ledge = false;   // UYA's ledge check stopped the drift this tick
    bool twisting = false;
    int untwist_ticks = 0;
    float untwist_share = 0.0f;

    // ---- Follow camera ----
    TickEdit cam_edits[12];
    int cam_edit_count = 0;
    int cam_edit_level = -1;
    float cam_gain = 0.0f;  // turn per tick at full stick, last update

    // ---- lock-strafe camera ----
    bool aim_on = false;    // aim held this camera update
    bool aim_set = false;   // the mod's view is the one shown
    float aim_yaw = 0.0f, aim_pitch = 0.0f;
    float aim_yaw_rate = 0.0f, aim_pitch_rate = 0.0f;
    int aim_release = 0;    // frames of easing back after the strafe
    gaddr aim_cam = 0;
    std::uint32_t aim_cam_frame = 0;
    int aim_flags = 0;      // the camera's turn flags before the mod's
    bool aim_flags_set = false;
    float aim_game_eye[3] = {0, 0, 0};
    openrac_camera aim_view{};  // the view shown, for next tick's hero logic
    bool ls_eye_dirty = false;  // the game's eye was written: give it back next update
    openrac_camera ls_pending{};
    bool ls_pending_on = false;
    int ls_blend = 0;
    float ls_w = 0.0f;
    bool ls_handed_back = false;
    float ls_eye_z = 0.0f, ls_eye_vz = 0.0f;
    float ls_wall = 6.0f, ls_wall_v = 0.0f;
    // The game camera's own distance setting (orbit +0x2C = vars +0x15C) from before the strafe: one camera
    // rewrites it every tick while held, and it is put back on letting go.
    float ls_saved_distance = 0.0f;
    bool ls_distance_saved = false;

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
    std::string ls_note;
    std::string end_note;
    // Camera jolt finder
    bool cw_have = false;
    float cw_eye[3] = {0, 0, 0}, cw_vel[3] = {0, 0, 0};
    float cw_yaw = 0, cw_pitch = 0, cw_yaw_v = 0, cw_pitch_v = 0;
    int cw_cooldown = 0;
    int jolts = 0;
    int far_cooldown = 0;  // the "camera far" auto-mark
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
using game::state;
using game::control_mode;
using game::on_foot_mode;
using game::ring_slot;
using game::ring_buttons;
using game::key_word;

// The yaw the stick is read against: the lock-strafe camera's held aim if there is one, else the game camera's.
float camera_yaw() {
    return hk.aim_on ? hk.aim_yaw : peek<float>(level_at(g_disc->camera_yaw));
}

// Ratchet is under the player's control on foot: a level with his moby, no cutscene, no vehicle.
bool playing() {
    const bool hero_exists = g_mod->loaded_level() >= 0 && peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0;
    if (!hero_exists) {
        return false;
    }
    const bool cutscene = peek<int32_t>(level_at(g_disc->cinematic_mode)) != 0;
    const bool vehicle = peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) != 0;
    return !cutscene && !vehicle;
}

// ======== The lock-strafe mode: one input, one state ========
// Every feature asks these, never a button: the button is a detail of the input, so a keybind or a
// mode that is always in lock-strafe changes strafe_held() alone.
//   Input: the strafe's button is held (opt.buttons.strafe, L2 today; read in the pad hook).
//   State: in_strafe_mode(): its button held and its view on (strafing, or the long jump and a hit's
//          knockback, where the game moves him but the view stays); in_lock_strafe(): the same with
//          the UYA lock-strafe camera (its camera, crosshair targeting and the homing rule).
bool strafe_held() { return hk.strafe_held; }
bool in_strafe_mode() { return hk.strafe_view && hk.strafe_held; }
bool in_lock_strafe() { return opt.held_aim && in_strafe_mode(); }


// The strafe owns its button right now (the option is on, he's on foot or being knocked back by a hit, and
// not in the game's own strafe-like state 0x81). A hit doesn't let go of the strafe button: in UYA he is still
// strafing once the knockback ends.
bool strafe_owns_buttons() {
    if (!opt.strafe_on || !playing()) {
        return false;
    }
    const int mode = control_mode();
    return (on_foot_mode(mode) || mode == G1_MODE_HURT) && state() != G1_STATE_OWN_STRAFE;
}

// With the strafe button held, the game still moves him here: the thruster-pack long jump (UYA lets go of the
// strafe and the jump carries on as the game does it) and a hit's knockback. The strafe view stays on;
// only the movement is the game's.
bool strafe_lets_game_move() {
    return state() == G1_STATE_PACK_LONG_JUMP || control_mode() == G1_MODE_HURT;
}

// the strafe button is down and owned, the follow camera is the one in use, and the gravity allows
// it. (Whether the strafe moves him is decided below.)
bool strafe_button_active() {
    if (!strafe_held() || !strafe_owns_buttons()) {
        return false;
    }
    const gaddr cam = peek<std::uint32_t>(level_at(g_disc->follow_cam));
    if (!valid(cam) || peek<int16_t>(cam + OMNI_CAMERA_KIND) != 0) {
        return false;
    }
    return omni_gravity_allows_strafe(peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)), state());
}

// This tick strafes (moves and turns as the strafe): not where the game moves him (above).
bool strafing_this_tick() {
    return strafe_button_active() && !strafe_lets_game_move();
}

bool running_state(int st) { return st == G1_STATE_RUN || st == G1_STATE_RUN_WADING; }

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
        case 15:
        case 16:
        case 21:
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
    // free_fire: firing doesn't hold the turn or slow it (unless strafing).
    const bool firing_counts = !opt.free_fire || hk.strafing;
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

// Put the pad back before the next poll: the R1 a flip added to the held buttons, then the ring
// edits, latest first.
void undo_pad_edits() {
    if (hk.pad_r1) {
        const gaddr held = pad_at(OMNI_PAD_HELD);
        const gaddr prev = pad_at(OMNI_PAD_PREV_HELD);
        poke<std::uint32_t>(held, without(peek<std::uint32_t>(held), hk.pad_r1));
        poke<std::uint32_t>(prev, without(peek<std::uint32_t>(prev), hk.pad_r1));
        hk.pad_r1 = 0;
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

// ======== Wrench: making the game's swing logic follow UYA's ========

// The game only reads Square for the wrench when it's the item out and ready.
bool wrench_ready() {
    return omni_wrench_in_hand(peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)), peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)),
                               peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY)));
}

bool wrench_thrown() { return peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_THROWN)) != 0; }

bool on_slippery_ground() { return peek<std::uint8_t>(hero_at(OMNI_HERO_ON_SLIP)) != 0; }

omni_swing_view read_swing(int st) {
    omni_swing_view v{};
    v.state = st;
    v.record = peek<int32_t>(hero_at(OMNI_HERO_ATTACK_RECORD));
    v.frame = peek<float>(hero_at(OMNI_HERO_ANIM_FRAME));
    v.blending = peek<int32_t>(hero_at(OMNI_HERO_ANIM_CHANGING)) != 0;
    v.anim_done = (peek<int32_t>(hero_at(OMNI_HERO_ANIM_FLAGS)) & 2) != 0;
    v.stick = peek<float>(hero_at(OMNI_HERO_STICK));
    v.timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
    v.square_age = press_age(G1_BUTTON_WRENCH);
    v.cross_age = press_age(G1_BUTTON_JUMP);
    // The game reads R2 together with R1 here (its crouch buttons).
    v.r1_held = (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & G1_BUTTONS_CROUCH) != 0;
    v.magnet_ground = peek<int16_t>(hero_at(OMNI_HERO_UNK308));
    v.slip = on_slippery_ground();
    v.wrench_out = wrench_thrown();
    v.open_early = opt.combo_early;
    return v;
}

omni_square_view read_square_view(int st) {
    omni_square_view v{};
    v.state = st;
    v.control_mode = peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE));
    v.timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
    v.rail_land = peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND));
    v.high_jump_late = peek<int32_t>(hero_at(OMNI_HERO_UNK450));
    v.frame = peek<float>(hero_at(OMNI_HERO_ANIM_FRAME));
    v.slip = on_slippery_ground();
    return v;
}

const char* swing_word(int outcome) {
    switch (outcome) {
        case OMNI_SWING_CHAIN: return "chain";
        case OMNI_SWING_JUMP: return "jump";
        case OMNI_SWING_RUN: return "run";
        case OMNI_SWING_STAND: return "idle";
        default: return "stay";
    }
}

// Mid-swing (combo or throw): apply the plan from move/wrench.h.
void follow_swing_plan(int st) {
    const omni_swing_view view = read_swing(st);
    const omni_swing_plan plan = omni_swing_plan_for(&view, &hk.tick);

    if (plan.nudge == OMNI_NUDGE_HOLD) {
        tick_edit<int32_t>(hero_at(OMNI_HERO_ANIM_CHANGING), 1, true);
    } else if (plan.nudge == OMNI_NUDGE_FRAME) {
        tick_edit<float>(hero_at(OMNI_HERO_ANIM_FRAME), plan.frame, true);
        // Presses the new frame's wider window would pick up, but UYA wouldn't.
        if (plan.hide_square > 0) {
            ring_hide(G1_BUTTON_WRENCH, plan.hide_square);
        }
        if (plan.hide_cross > 0) {
            ring_hide(G1_BUTTON_JUMP, plan.hide_cross);
        }
    }

    if (plan.rac2_does == plan.rac1_does) {
        return;
    }
    std::string note = " swing-";
    note += swing_word(plan.rac2_does);
    note += "-for-";
    note += swing_word(plan.rac1_does);
    if (plan.nudge == OMNI_NUDGE_FRAME) {
        note += " steer-frame";
    } else if (plan.nudge == OMNI_NUDGE_HOLD) {
        note += " steer-hold";
    }
    hk.decided += note;
}

// Run after the hero update, before the game's transitions: give the wrench UYA's timing. Returns
// whether the game will take a Square on foot this tick (then a strafe flip mustn't add R1, or the
// Square would become a throw).
bool guide_wrench(int st) {
    if (!wrench_ready()) {
        return false;
    }

    const int square_age = press_age(G1_BUTTON_WRENCH);
    const omni_square_view sv = read_square_view(st);
    const omni_square_windows windows = omni_square_windows_for(&sv, &hk.tick);
    const bool standing_or_running = sv.control_mode < 2;
    const bool game_takes_square = standing_or_running && omni_press_within(square_age, windows.rac1);

    if (!opt.wrench) {
        return game_takes_square;
    }

    // With the wrench out UYA ignores Square, where the game would slam or crouch-throw.
    const bool out = wrench_thrown();
    if (out) {
        const int late = omni_g1_ticks(G1_WRENCH_AIR_LATE_WINDOW, &hk.tick);
        if (omni_press_within(square_age, late)) {
            ring_hide(G1_BUTTON_WRENCH, late);
            hk.decided += " wrench-out";
        }
    }

    if (st == G1_STATE_WRENCH_COMBO || st == G1_STATE_CROUCH_SWING) {
        follow_swing_plan(st);
        return false;
    }
    if (out) {
        return false;
    }

    // UYA still remembers this Square; the game has forgotten it, so press it again in the newest poll.
    if (omni_square_buffered(windows, square_age)) {
        ring_press(ring_slot(1), G1_BUTTON_WRENCH);
        hk.decided += " square-buffer";
        return standing_or_running;
    }
    return game_takes_square;
}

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

// Show the game a ground speed just below the one where it would skid to a stop.
void hide_skid_speed() {
    const float skid_from = G1_EXIT_STOP_SPEED * hk.tick.ft;
    if (peek<float>(hero_at(OMNI_HERO_SPEED_XY)) >= skid_from) {
        tick_edit<float>(hero_at(OMNI_HERO_SPEED_XY), skid_from * 0.99f);
    }
}

// A strafe flip: the game's crouch high jump, which it does for X + R1 + a stick flick. Returns
// whether it was set up.
bool try_strafe_flip(int st, float stick, int cross_slot) {
    const bool allowed_now = st == G1_STATE_IDLE
                                 ? peek<int16_t>(hero_at(OMNI_HERO_UNK308)) != 1
                                 : peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES))
                                       <= omni_g1_ticks(G1_RUN_JUMP_AIR_TICKS, &hk.tick);
    if (!allowed_now || !omni_flip_wanted(stick, hk.sector)) {
        return false;
    }
    // Add R1 only if the player isn't already holding it (so only the mod's R1 is taken back).
    const gaddr held_at = pad_at(OMNI_PAD_HELD);
    const std::uint32_t held = peek<std::uint32_t>(held_at);
    if ((held & G1_BUTTON_CROUCH) == 0) {
        poke<std::uint32_t>(held_at, held | G1_BUTTON_CROUCH);
        hk.pad_r1 = G1_BUTTON_CROUCH;
    }
    ring_press(cross_slot, OMNI_PAD_FLICK);
    hk.flip_steered = true;
    hk.decided += " flip";
    return true;
}

// Run after the hero update, before the game's transitions. `square_taken`: the wrench takes a
// Square this tick (it wins over a flip).
void guide_transitions(int st, bool square_taken) {
    hk.edited_state = st;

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
        // UYA does the plain jump while strafing or under 0.85 stick; a target speed of 0 keeps
        // the game from choosing its running jump.
        if (running && (opt.ground || hk.strafing) && !omni_running_jump(stick, hk.strafing)) {
            tick_edit<float>(hero_at(OMNI_HERO_TARGET_SPEED), 0.0f);
            hk.decided += " plain-jump";
            return;
        }
    } else if (running && opt.ground) {
        // Where UYA stops running, stop straight away - no skid: a speed under the skid test and
        // a timer past the game's minimum run time.
        if (omni_run_should_stop(stick, hk.strafing, omni_angle_gap(facing, camera_yaw()))) {
            hide_skid_speed();
            const int min_run = omni_g1_ticks(G1_EXIT_IDLE_TICKS, &hk.tick);
            if (peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) <= min_run) {
                tick_edit<int32_t>(hero_at(OMNI_HERO_STATE_TIMER), min_run + 1);
            }
            hk.idle_clamp = true;
            hk.decided += " exit";
            return;
        }
        // Strafing, stick released, still turning to the camera: UYA keeps running; don't skid.
        if (hk.strafing && stick < G2_EXIT_STICK) {
            hide_skid_speed();
            hk.decided += " no-skid";
            return;
        }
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

// ======== Follow camera edits ========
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

// In play (on foot or not - Clank's camera turns the same way), set how fast the stick turns the
// follow camera for the rest of this update. `cam` is the camera's moby.
void set_camera_turn_speed(gaddr cam, float turn_scale) {
    const bool in_play = g_mod->loaded_level() >= 0 && peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0
                         && peek<int32_t>(level_at(g_disc->cinematic_mode)) == 0;
    if (!in_play) {
        return;
    }

    const gaddr gain_word = level_at(g_disc->cam_gain);
    const float game_gain = peek<float>(gain_word);
    const int speed_option = peek<int32_t>(g_mod->relocate(g_disc->cam_option));
    const float gain = omni_camera_gain(opt.camera, game_gain, speed_option) * turn_scale;
    hk.cam_gain = gain;
    if (gain != game_gain) {
        cam_edit(gain_word, gain);
    }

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
        std::snprintf(line, sizeof line, "camera option %d gain %.5f -> %.5f stick %.2f %.2f flags %d",
                      speed_option, game_gain, gain, sx, sy, turn_flags);
        g_mod->info(line);
    }
}

// ---- The hooks ----

// Writes the trace line for one of Ratchet's ticks, with every input the decisions used.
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
    add(" along %d turnaround %d", hk.flags.along, hk.flags.turning_round);
    add(" err %.3f flat %.4f", hero_f(OMNI_HERO_YAW_ERROR), hero_f(OMNI_HERO_FLAT_SPEED));
    add(" target %.4f ground %.4f", hero_f(OMNI_HERO_TARGET_SPEED), hero_f(OMNI_HERO_GROUND_SPEED));
    add(" facing %.3f camera %.3f", hero_f(OMNI_HERO_FACING), static_cast<double>(camera_yaw()));
    add(" k %.1f flip %d", static_cast<double>(hk.k), hk.flipping ? 1 : 0);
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
    const std::uint32_t item = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (item == 0 || item >= 0x02000000u || peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)) != G1_ITEM_READY) {
        return -1;
    }
    return peek<std::int16_t>(item + OMNI_MOBY_OCLASS);
}

// Each tick with the trace on: his state, the item in hand and the level, written when they change;
// and the mark: F8 on the keyboard writes "MARK n", a snapshot, the last two seconds' tick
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
    const int item = item_in_hand();
    if (item != hk.last_item) {
        std::snprintf(line, sizeof line, "item in hand %#x", item);
        trace_event(item < 0 ? std::string("item in hand: none") : std::string(line));
        hk.last_item = item;
    }

    // The mark key: F8 on the keyboard (OpenRAC's own keys are F2-F4 and F9-F11). A host with no
    // keyboard for mods (the test simulator) marks with the pad bits OMNI_PAD_MARK instead.
    static const int mark_key = openrac::bind_from_name("F8");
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
            "strafe %d L2 %d item %#x anim %.2f camera %s eye %.2f %.2f %.2f look %.3f %.3f %.3f",
            st, peek<float>(hero_at(OMNI_HERO_POS)), peek<float>(hero_at(OMNI_HERO_POS + 4)),
            peek<float>(hero_at(OMNI_HERO_POS + 8)), peek<float>(hero_at(OMNI_HERO_FACING)),
            peek<float>(hero_at(OMNI_HERO_GROUND_SPEED)), peek<float>(hero_at(OMNI_HERO_FLAT_SPEED)),
            peek<float>(hero_at(OMNI_HERO_STICK)), peek<float>(hero_at(OMNI_HERO_STICK_X)),
            peek<float>(hero_at(OMNI_HERO_STICK_Y)), hk.strafing ? 1 : 0, hk.strafe_held ? 1 : 0, item,
            peek<float>(hero_at(OMNI_HERO_ANIM_FRAME)), cam ? "ok" : "none", view.eye[0], view.eye[1],
            view.eye[2], view.forward[0], view.forward[1], view.forward[2]
        );
        trace_event(line);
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

// Hook: the first pad's report. Undo last tick's pad and camera edits, let the game read the pad,
// apply R2 shoots (r2_shoot.cpp), then - on foot with the strafe on - keep the strafe buttons for the mod and
// hide them from the hero code.
template <class Original>
void on_pad_report(Original original, gaddr pad_address, gaddr report, int32_t size) {
    const bool first_pad = pad_address == g_disc->pad;
    // While the quick select's ring is up the game asks (pad mode 2) for this report's buttons to
    // be blanked for him, all but Start and Select: the strafe button among them.
    bool qs_masked = false;
    if (first_pad) {
        undo_pad_edits();
        undo_cam_edits();
        qs_masked = peek<int32_t>(pad_at(OMNI_PAD_MODE)) == 2;
    }
    original(pad_address, report, size);
    if (!first_pad) {
        return;
    }
    r2_shoot::after_pad_poll();

    const bool strafe_owns = strafe_owns_buttons();
    std::uint32_t held = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD));
    // "Keep moving in Quick Select": the strafe button read from the copy made before the blanking, so the strafe,
    // its camera and the crosshair stay on while the ring is up.
    if (opt.qs_keep_moving && (qs_masked || tags::has(tags::Tag::InQuickSelect))) {
        held |= peek<std::uint32_t>(pad_at(OMNI_PAD_HELD_UNMASKED)) & opt.buttons.strafe;
    }
    hk.strafe_held = strafe_owns && (held & opt.buttons.strafe) != 0;
    if (!strafe_owns) {
        return;
    }

    for (std::uint32_t word : kHeroPadWords) {
        poke<std::uint32_t>(pad_at(word), without(peek<std::uint32_t>(pad_at(word)), opt.buttons.strafe));
    }
    const gaddr newest = ring_buttons(ring_slot(1));
    poke<std::uint32_t>(newest, without(peek<std::uint32_t>(newest), opt.buttons.strafe));

    // Its pressure too, where known (move/pad.h).
    const int pressure = omni_pad_pressure_slot(opt.buttons.strafe);
    if (pressure >= 0) {
        poke<float>(analog_at(pressure), 0.0f);
    }
}

// After a mod-made stop, UYA caps the leftover speed as he stands (the game has already handed the
// run's momentum to the idle state by now).
void cap_speed_after_stop() {
    if (state() != G1_STATE_IDLE || peek<int32_t>(hero_at(OMNI_HERO_PREV_STATE)) != G1_STATE_RUN) {
        return;
    }
    const float cap = omni_stop_speed_cap(&hk.tick);

    float v[3];
    float sum = 0.0f;
    for (int axis = 0; axis < 3; ++axis) {
        v[axis] = peek<float>(hero_at(OMNI_HERO_MOMENTUM + 4 * axis));
    }
    sum = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    const float len = std::sqrt(sum);
    if (std::isfinite(len) && len > cap) {
        for (int axis = 0; axis < 3; ++axis) {
            poke<float>(hero_at(OMNI_HERO_MOMENTUM + 4 * axis), v[axis] * cap / len);
        }
    }

    const gaddr ground = hero_at(OMNI_HERO_GROUND_SPEED);
    if (peek<float>(ground) > cap) {
        poke<float>(ground, cap);
    }
}

// UYA plays the run animation at its own rate for his speed.
void uya_run_rate() {
    const bool applies = opt.ground && playing() && running_state(state()) && peek<int32_t>(hero_at(OMNI_HERO_STEP)) == 1
                         && peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) == 0;
    if (!applies) {
        return;
    }
    const gaddr rate = hero_at(OMNI_HERO_ANIM_SPEED);
    poke<float>(rate, uya_run_anim_speed(peek<float>(rate), peek<float>(hero_at(OMNI_HERO_GROUND_SPEED))));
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
    if (hk.idle_clamp) {
        hk.idle_clamp = false;
        cap_speed_after_stop();
    }
    uya_run_rate();
    // The crouch throw that plays a standing R1 + Square keeps its own throw sound quiet.
    extras::anim_before();
    struct CuesBack {
        ~CuesBack() { extras::anim_after(); }
    } cues_back;
    if (fix_glove_throw_sound::applies()) {
        fix_glove_throw_sound::before_advance();
        original();
        fix_glove_throw_sound::after_advance();
        return;
    }
    if (!backpedal(original)) {
        original();
    }
}

// Hooks rac1.player.update_motion_input (hero_update). It sets the tick's context before the update
// and the steers for the transitions after it.
void held_aim_hero();  // (the lock-strafe camera's held aim, below)

// The mod keeps nothing from a tick out of play.
void forget_tick() {
    hk.active = false;
    hk.strafing = false;
    hk.backpedal = false;
    hk.strafe_view = false;
    hk.flipping = false;
    hk.flip_steered = false;
    hk.last_state = -1;
}

// A strafe flip the mod set up last tick: UYA's drift from its first tick, and the take-off on its
// second tick (the first game waits five). Each tick of the flip, preset the drift so the game's
// easing arrives at UYA's value (none over a ledge) and drop the push along the take-off yaw.
void flip_tick(int st, bool new_state) {
    if (hk.flip_steered) {
        hk.flip_steered = false;
        hk.flipping = new_state && st == G1_STATE_HIGH_JUMP;
        if (hk.flipping) {
            poke<float>(hero_at(OMNI_HERO_DRIFT_SPEED), omni_flip_drift_start(&hk.tick));
            const gaddr takeoff = hero_at(OMNI_HERO_TAKEOFF_FRAME);
            if (peek<int32_t>(takeoff) > UYA_FLIP_TAKEOFF) {
                poke<int32_t>(takeoff, UYA_FLIP_TAKEOFF);
            }
        }
    } else if (st != G1_STATE_HIGH_JUMP) {
        hk.flipping = false;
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
    if (opt.air && new_state && omni_jump_state(st)) {
        const gaddr air = hero_at(OMNI_HERO_AIR_STICK_SPEED);
        poke<float>(air, omni_air_speed(st, peek<float>(air), &hk.tick));
    }

    const bool running = running_state(st);
    // keep_momentum: the side timers keep counting down off the run too (UYA only counts them
    // while walking), so a side change made in the air doesn't stop him when he lands.
    if (!running && opt.keep_momentum) {
        omni_side_change_factor(&hk.sides, hk.sector, 0);
    }

    if (!running) {
        hk.flags = omni_run_memory{0, 0};
    } else if (opt.ground) {
        omni_run_view v = read_run_view();
        omni_run_remember(&hk.flags, &v, &hk.tick);
        poke<int16_t>(hero_at(OMNI_HERO_TURNAROUND), static_cast<int16_t>(hk.flags.turning_round));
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

    hk.twisting = twisting;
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
            peek<float>(pose_record(OMNI_POSE_HIPS) + OMNI_POSE_ROT_YAW) * 57.29578f));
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
                  "strafe %s   L2 view %s   item %d\n"
                  "mod did: %s%s",
                  st, state_name(st), peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)),
                  peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)),
                  static_cast<double>(peek<float>(hero_at(OMNI_HERO_FLAT_SPEED)) * per_second),
                  static_cast<double>(peek<float>(hero_at(OMNI_HERO_STICK))),
                  hk.strafing ? stick_word(hk.sector) : "",
                  hk.strafing ? "on" : "off", hk.strafe_view ? "on" : "off", peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)),
                  hk.last_action.empty() ? " nothing yet" : hk.last_action.c_str(),
                  hk.last_action.empty() ? "" : (" (" + std::to_string(ago) + " ticks ago)").c_str());
    debug_view::set_panel(buf);
}

// Hook: the hero's update (update_motion_input).
template <class Original>
void on_hero_motion(Original original) {
    undo_hero_edits();
    hk.decided.clear();
    held_aim_hero();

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
    hk.strafing = strafing_this_tick();
    hk.sector = OMNI_STICK_FORWARD;
    if (hk.strafing) {
        hk.sector = omni_stick_sector(peek<float>(hero_at(OMNI_HERO_STICK_X)), peek<float>(hero_at(OMNI_HERO_STICK_Y)));
    }
    // Backpedalling (stick in his back half), R1's movement rests: the tag Backpedalling, asked by extras' r1_moves.
    hk.backpedal = hk.strafing && omni_stick_behind(peek<float>(hero_at(OMNI_HERO_STICK_Y)));

    // The aim at screen centre comes with the lock-strafe camera or the crosshairs; with neither
    // (the classic strafe) guns aim as the game does.
    // The strafe view (lock-strafe camera, crosshairs, aim) stays on through the long jump and a hit's
    // knockback too, though the game moves him there: only the view, not the movement.
    hk.strafe_view = hk.strafing || (strafe_lets_game_move() && strafe_button_active());
    lock_cam::set_on(tags::has(tags::Tag::StrafeMode) && (opt.held_aim || opt.lock_camera));
    crosshair::set_draw(opt.lock_camera);
    crosshair::set_grow(opt.crosshair_grow);
    crosshair::set_enemy_colour(opt.crosshair_enemy_colour);
    crosshair::set_browser(opt.crosshair_browser);

    flip_tick(st, new_state);
    before_motion(st, new_state);

    hk.k = 1.0f;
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

    const bool square_taken = guide_wrench(after);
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

// The game's slowed firing turn (0.003 accel, 0.04 damp, 4.36 rad/s), recognised by its numbers.
bool is_firing_turn(float accel, float damp, float limit) {
    const float ft = hk.tick.ft;
    const float fs2 = hk.tick.fs2;
    if (!(ft > 0.0f && fs2 > 0.0f)) {
        return false;
    }
    return std::fabs(limit / ft - 4.3633232f) < 0.01f && std::fabs(damp / fs2 - 0.04f) < 1e-4f
           && std::fabs(accel / fs2 - 0.003f) < 1e-5f;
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
        case 0x0C:
        case 0x11:
        case 0x1C:
        case 0x4C:
            return false;
        default:
            return peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) >= peek<int32_t>(hero_at(OMNI_HERO_TAKEOFF_FRAME));
    }
}

// Hook: the game's turn toward a heading.
template <class Original>
void on_turn(Original original, int32_t mode, float accel, float damp, float limit) {
    if (!(hk.in_update && hk.active)) {
        original(mode, accel, damp, limit);
        return;
    }
    const int st = state();

    // free_fire: firing turns at the normal running rate, not the slowed one
    // (0.019 x s accel, 0.1 damp, 9.95 x s rad/s with s = (stick + 1) / 2).
    if (opt.free_fire && !hk.strafing && is_firing_turn(accel, damp, limit)) {
        const float s = (peek<float>(hero_at(OMNI_HERO_STICK)) + 1.0f) * 0.5f;
        // (Multiplied in this order on purpose: float results depend on it.)
        accel = hk.tick.fs2 * 0.019f * s;
        damp = hk.tick.fs2 * 0.1f;
        limit = hk.tick.ft * 9.948377f * s;
        hk.decided += " free-fire-turn";
    }

    // Swinging, slamming or throwing: UYA's lock-on spring.
    const bool wrench_state = st == G1_STATE_WRENCH_COMBO || st == G1_STATE_WRENCH_SLAM || st == G1_STATE_CROUCH_SWING;
    if (opt.wrench && wrench_state) {
        omni_spring uya{};
        if (omni_wrench_lockon_turn(st, omni_spring{accel, damp, limit}, &hk.tick, &uya)) {
            original(mode, uya.accel, uya.damp, uya.limit);
        } else {
            original(mode, accel, damp, limit);
        }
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
        hk.strafe_yaw = move;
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
    if (running_state(st) && opt.ground) {
        // UYA's run turn; its share k is taken from the heading error before the turn.
        const omni_run_view v = read_run_view();
        const omni_spring uya_turn = omni_run_spring(&v, &hk.flags, &hk.tick);
        hk.k = omni_run_share(&v, &hk.flags);
        original(mode, uya_turn.accel, uya_turn.damp, uya_turn.limit);
        return;
    }

    // Strafing through an item's short states (0x20 the held item's attack, like the Walloper's
    // punch; 0x23 the Bomb Glove's throw and other recoveries): the game locks a heading to the
    // stick and lunges or throws along it, so pulling back turned him round. Use the camera's.
    if (hk.strafing && (st == 0x20 || st == 0x23)) {
        const float cam = camera_yaw();
        if (peek<int32_t>(hero_at(OMNI_HERO_HEADING_LOCKED)) != 0) {
            poke<float>(hero_at(OMNI_HERO_ATTACK_YAW), cam);
        }
        turn_toward(original, camera_yaw(), mode, accel, damp, limit);
        hk.decided += " strafe-face";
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

// Whether the R1 sprint is on this tick: R1's movement on (the tag R1Moves: not backpedalling in
// the strafe) while running in state `st`, and not on Magneboots ground (where R1 still crouches). The
// one test for the sprint: its speed here, its body movement through throw_swing's callback.
// Strafing he sprints facing ahead.
bool sprinting(int st) {
    return opt.sprint && running_state(st) && tags::has(tags::Tag::R1Moves)
           && !tags::has(tags::Tag::InQuickSelect) && playing()
           && peek<int16_t>(hero_at(OMNI_HERO_UNK308)) != 1;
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

    // Hyper-strike: UYA keeps driving forward while high up (the game only drives toward a target).
    if (opt.wrench && st == G1_STATE_WRENCH_SLAM && !on_ice) {
        const bool drives = omni_slam_drives(peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE)),
                                             peek<std::uint32_t>(hero_at(OMNI_HERO_MELEE_TARGET)) != 0,
                                             peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)), &hk.tick);
        if (drives) {
            const float game_target = peek<float>(target_word);
            const float drive = omni_slam_drive_speed(&hk.tick);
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
    }

    const bool sprint = sprinting(st) && peek<float>(hero_at(OMNI_HERO_PUSH)) <= 0.0f;

    if (!opt.ground) {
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

    // If something else (another mod) scaled the game's braking, scale UYA's numbers the same way.
    const float game_brake = omni_rac1_run_brake(peek<int16_t>(hero_at(OMNI_HERO_TURNAROUND)) != 0, &hk.tick);
    float scale = 1.0f;
    if (game_brake > 0.0f) {
        scale = down / game_brake;
    }
    if (!(std::isfinite(scale) && scale >= 0.0f)) {
        scale = 1.0f;
    }

    omni_run_view v = read_run_view();
    float share = hk.k;
    if (hk.strafing) {
        // Strafing, UYA uses no heading error and the full share.
        v.heading_error = 0.0f;
        share = 1.0f;
    }
    const omni_speed_step step = omni_run_speed(&v, &hk.flags, share, &hk.tick);
    const float game_target = peek<float>(target_word);
    float uya_target = step.target * scale;
    if (sprint) {
        uya_target *= opt.sprint_speed;
        hk.decided += " sprint";
    }
    poke<float>(target_word, uya_target);
    original(step.up * scale, step.down * scale);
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
    // UYA's run: along the move yaw while slow and turned away from the stick, else along his
    // facing. Magnetic ground keeps the game's choice.
    if (running_state(st) && opt.ground && peek<int16_t>(hero_at(OMNI_HERO_UNK308)) == 0) {
        original(hk.flags.along ? peek<float>(hero_at(OMNI_HERO_MOVE_YAW)) : 99999.0f);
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
        for (std::uint32_t timer = 0x12; timer <= 0x16; timer += 2) {
            poke<int16_t>(vars + timer, 0);
        }
    }
    poke<float>(blend, kept_blend);
}

// Hooks rac1.camera.follow.apply_overrides. It undoes the last update's camera steers, asks for
// rac1's strafe camera (its state 0x81's) while strafing, then sets the turn speed for the rest of
// the camera's update.
// UYA CHANGE (camera setting "uya"): UYA's follow camera values (move/camera.h), steered for this update
// and put back before the next. Before the overrides, the values rac1 reads from then on; after,
// the drag the overrides wrote, scaled from rac1's to UYA's (its easing back in scales with it).
bool uya_camera_on() {
    return opt.camera == OMNI_CAMERA_UYA && g_mod->loaded_level() >= 0
           && peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0
           && peek<int32_t>(level_at(g_disc->cinematic_mode)) == 0;
}

void uya_camera_values() {
    const gaddr in = level_at(g_disc->cam_input), slide = level_at(g_disc->cam_slide);
    cam_edit(in, UYA_CAM_INPUT_STIFFNESS);
    cam_edit(in + 4, UYA_CAM_INPUT_DAMPING);
    cam_edit(in + 0x10, UYA_CAM_PITCH_TRACK_STEP);
    cam_edit(in + 0x14, UYA_CAM_PITCH_RETURN_STEP);
    cam_edit(in + 0x18, UYA_CAM_PITCH_ANGLE_STEP);
    cam_edit(slide, UYA_CAM_SLIDE_THRESHOLD);
    cam_edit(slide + 4, UYA_CAM_SLIDE_SPRING);
}

void uya_camera_drag() {
    const gaddr weight = level_at(g_disc->blend_weight);
    const float w = peek<float>(weight);
    if (std::isfinite(w) && w > 0.0f && w <= G1_CAM_DRAG + 1e-4f) {
        cam_edit(weight, w * (UYA_CAM_DRAG / G1_CAM_DRAG));
    }
}

// ---- UYA style lock strafe ----
//
// In the strafe mode, the view is a lock-strafe camera of the mod's own, as UYA builds its own: an
// eye point over Ratchet (his x and y; a height that springs to 2.0 over him, holding still
// through jumps under 3 units), the stick turning and tilting the aim directly, and the view 6
// units straight back from the eye along the aim, cut short at once by walls and eased back out.
// The game's follow camera goes on under it (the stick taken from it by its turn flags 1 and 2),
// and the view eases from it on the strafe and back to it after the strafe, so it feels like one camera changing
// its settings. Only the view changes (camera_set); the game's camera gets its own place back
// before its next update.
constexpr float OMNI_AIM_YAW_TOP = 0.05f;      // radians a tick at full stick
constexpr float OMNI_AIM_PITCH_TOP = 0.03f;    // radians a tick at full stick
constexpr float OMNI_AIM_SPEED_UP = 0.006f;    // the speeds ease up by this a tick (and drop at once)
constexpr float OMNI_AIM_PITCH_DOWN = -1.2217f;  // UYA lock-strafe's limits: 70 down, 60 up
constexpr float OMNI_AIM_PITCH_UP = 1.0472f;
constexpr float OMNI_LS_EYE_HEIGHT = 2.0f;     // the eye over his feet
constexpr float OMNI_LS_HIGH_HOLD = 7.0f;      // jumps under this keep the eye's height (the packs'
                                             // high jumps and UYA's too); above it the eye follows smoothly
constexpr float OMNI_LS_EYE_ACCEL = 0.00444f;  // the eye height's spring (UYA's)
constexpr float OMNI_LS_EYE_TOP = 0.533f;
constexpr float OMNI_LS_DISTANCE = 6.0f;       // the view this far back from the eye
constexpr float OMNI_LS_WALL_GAP = 0.3f;       // kept off walls
constexpr float OMNI_LS_OUT_ACCEL = 0.00556f;  // easing back out after a wall (UYA's)
constexpr float OMNI_LS_OUT_TOP = 0.333f;
constexpr int OMNI_LS_BLEND_IN = 12;           // ticks from the game's camera to this one
constexpr int OMNI_AIM_RELEASE = 30;           // and back after the strafe

// The aim stick: a radial dead zone, as modern third-person shooters read it. How far the stick is
// pushed in any direction counts, not each axis on its own (a dead zone per axis snapped small
// pushes onto the axes: a cross), and the direction is kept exactly. Nothing inside 0.15 of its
// travel, full at 0.95, and between them a gentle curve (to the power 1.5) so that small pushes
// turn slowly, for fine aim.
constexpr float OMNI_AIM_RADIAL_DEAD = 0.15f;
constexpr float OMNI_AIM_RADIAL_FULL = 0.95f;
constexpr float OMNI_AIM_RADIAL_CURVE = 1.5f;

void aim_shape_radial(float& x, float& y) {
    const float r = std::sqrt(x * x + y * y);
    if (r <= OMNI_AIM_RADIAL_DEAD) {
        x = y = 0.0f;
        return;
    }
    const float t = std::fmin((r - OMNI_AIM_RADIAL_DEAD) / (OMNI_AIM_RADIAL_FULL - OMNI_AIM_RADIAL_DEAD), 1.0f);
    const float m = std::pow(t, OMNI_AIM_RADIAL_CURVE);
    x = x / r * m;
    y = y / r * m;
}

// The turn's speed eases up toward the stick's and drops to it at once (a turn stops when the stick
// does).
float aim_step(float rate, float want) {
    if (std::fabs(want) < std::fabs(rate) || want * rate < 0.0f) {
        return want;
    }
    const float step = OMNI_AIM_SPEED_UP;
    return rate + std::fmax(-step, std::fmin(step, want - rate));
}

float smoothstep01(float w) {
    w = std::fmax(0.0f, std::fmin(1.0f, w));
    return w * w * (3.0f - 2.0f * w);
}

// The eye's height: his own plus 2.0, held through small jumps, sprung.
float ls_eye_target(float hz) {
    if (peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES)) > 0) {
        const float base = peek<float>(hero_at(OMNI_HERO_LAST_GROUND_Z));
        if (std::isfinite(base) && hz >= base) {
            // Level up to the hold, then up with him from there (no step at the hold).
            return base + OMNI_LS_EYE_HEIGHT + std::fmax(0.0f, hz - (base + OMNI_LS_HIGH_HOLD));
        }
    }
    return hz + OMNI_LS_EYE_HEIGHT;
}

void ls_eye_step(float hz) {
    const float dz = ls_eye_target(hz) - hk.ls_eye_z;
    if (std::fabs(dz) > 8.0f) {  // a warp: there at once
        hk.ls_eye_z += dz;
        hk.ls_eye_vz = 0.0f;
        return;
    }
    const float want = std::copysign(std::fmin(OMNI_LS_EYE_TOP, std::sqrt(2.0f * OMNI_LS_EYE_ACCEL * std::fabs(dz))), dz);
    hk.ls_eye_vz += std::fmax(-OMNI_LS_EYE_ACCEL * 4.0f, std::fmin(OMNI_LS_EYE_ACCEL * 4.0f, want - hk.ls_eye_vz));
    if (std::fabs(hk.ls_eye_vz) > std::fabs(dz) && hk.ls_eye_vz * dz > 0.0f) {
        hk.ls_eye_vz = dz;
    }
    hk.ls_eye_z += hk.ls_eye_vz;
}

// The held aim after this tick's stick: what the camera's update below makes of it. A pure step, so
// the guns can be aimed with it earlier in the same tick (held_aim_this_tick).
struct AimStep {
    float yaw, pitch, yaw_rate, pitch_rate;
};

AimStep aim_after_stick() {
    float x = peek<float>(pad_at(OMNI_PAD_ANALOG)), y = peek<float>(pad_at(OMNI_PAD_ANALOG + 4));
    aim_shape_radial(x, y);
    // The same ways round as the follow camera reads them (follow_camera.c, its stick read).
    const float a = peek<int32_t>(g_mod->relocate(g_disc->cam_invert_x)) == 0 ? -x : x;
    const float b = peek<int32_t>(g_mod->relocate(g_disc->cam_invert_y)) == 0 ? y : -y;
    AimStep s;
    s.yaw_rate = aim_step(hk.aim_yaw_rate, a * OMNI_AIM_YAW_TOP);
    s.pitch_rate = aim_step(hk.aim_pitch_rate, -b * OMNI_AIM_PITCH_TOP);
    s.yaw = std::remainder(hk.aim_yaw + s.yaw_rate, 6.2831853f);
    s.pitch = std::fmax(OMNI_AIM_PITCH_DOWN, std::fmin(OMNI_AIM_PITCH_UP, hk.aim_pitch + s.pitch_rate));
    return s;
}

// The weapons are aimed during Ratchet's update, but the camera (and with it the crosshair) only
// moves after it, so they were aimed with last tick's view: one tick behind when turning. With the
// lock-strafe view fully in, this works out this tick's view ahead of the camera (the same stick
// step it is about to take, from where he is now) and gives it to the aiming. The camera itself is
// untouched.
void held_aim_this_tick() {
    if (!in_lock_strafe() || !hk.aim_on || !hk.aim_set || hk.ls_w < 0.999f) {
        return;
    }
    const AimStep next = aim_after_stick();
    const float cp = std::cos(next.pitch), sp = std::sin(next.pitch);
    const float cy = std::cos(next.yaw), sy = std::sin(next.yaw);
    openrac_camera v{};
    v.size = sizeof v;
    v.forward[0] = cy * cp;
    v.forward[1] = sy * cp;
    v.forward[2] = sp;
    v.left[0] = -sy;
    v.left[1] = cy;
    v.left[2] = 0.0f;
    v.up[0] = -sp * cy;
    v.up[1] = -sp * sy;
    v.up[2] = cp;
    const float pivot[3] = {peek<float>(hero_at(OMNI_HERO_POS)), peek<float>(hero_at(OMNI_HERO_POS + 4)), hk.ls_eye_z};
    for (int i = 0; i < 3; ++i) {
        v.eye[i] = pivot[i] - v.forward[i] * hk.ls_wall;
    }
    lock_cam::set_view(&v);
}

// In the follow camera's update, before it reads the stick: in the strafe mode, the stick steps the
// held aim and the camera is told to leave the stick (its turn flags 1 and 2).
void held_aim_camera(gaddr cam) {
    // The game's camera has its own place back (the mod's view was shown last frame, even if it
    // was let go or refused since).
    if (hk.ls_eye_dirty) {
        hk.ls_eye_dirty = false;
        const gaddr eye = level_at(g_disc->game_camera) + 0x140;
        for (std::uint32_t i = 0; i < 3; ++i) {
            poke<float>(eye + 4 * i, hk.aim_game_eye[i]);
        }
    }
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    const bool on = in_lock_strafe() && playing() && valid(vars);
    hk.aim_cam = cam;
    hk.aim_cam_frame = hk.frame;
    if (!on) {
        if (hk.aim_on) {
            hk.aim_release = OMNI_AIM_RELEASE;
            hk.ls_handed_back = false;
        }
        hk.aim_on = false;
        return;
    }
    if (!hk.aim_on && !hk.ls_distance_saved) {
        hk.ls_saved_distance = peek<float>(vars + 0x15C);
        hk.ls_distance_saved = true;
    }
    if (!hk.aim_on) {
        // From where the view is now (the game's, or ours easing back).
        if (hk.aim_set) {
            hk.aim_yaw = std::atan2(hk.aim_view.forward[1], hk.aim_view.forward[0]);
            hk.aim_pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, hk.aim_view.forward[2])));
        } else {
            hk.aim_yaw = std::atan2(peek<float>(cam + 4), peek<float>(cam));
            hk.aim_pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, peek<float>(cam + 8))));
            hk.ls_blend = 0;
            hk.ls_w = 0.0f;
            hk.ls_eye_z = ls_eye_target(peek<float>(hero_at(OMNI_HERO_POS + 8)));
            hk.ls_eye_vz = 0.0f;
            hk.ls_wall = OMNI_LS_DISTANCE;
            hk.ls_wall_v = 0.0f;
        }
        hk.aim_pitch = std::fmax(OMNI_AIM_PITCH_DOWN, std::fmin(OMNI_AIM_PITCH_UP, hk.aim_pitch));
        hk.aim_yaw_rate = hk.aim_pitch_rate = 0.0f;
    }
    hk.aim_on = true;
    hk.aim_release = 0;

    const AimStep next = aim_after_stick();
    hk.aim_yaw_rate = next.yaw_rate;
    hk.aim_pitch_rate = next.pitch_rate;
    hk.aim_yaw = next.yaw;
    hk.aim_pitch = next.pitch;

    hk.aim_flags = peek<int32_t>(vars + OMNI_CAMERA_TURN_FLAGS);
    poke<int32_t>(vars + OMNI_CAMERA_TURN_FLAGS, hk.aim_flags | 3);
    hk.aim_flags_set = true;
}

// Letting go of the strafe button: the game camera's distance setting back as the game had it before the strafe (one
// camera kept it in step with the mod's view, and a last write while the game's follow point
// trailed far behind left the camera stuck far out).
void restore_game_distance() {
    if (!hk.ls_distance_saved) {
        return;
    }
    hk.ls_distance_saved = false;
    if (!valid(hk.aim_cam)) {
        return;
    }
    const gaddr vars = peek<std::uint32_t>(hk.aim_cam + OMNI_CAMERA_VARS);
    if (valid(vars) && std::isfinite(hk.ls_saved_distance)) {
        poke<float>(vars + 0x15C, hk.ls_saved_distance);
    }
}

void held_aim_let_go() {
    restore_game_distance();
    hk.ls_note.clear();
    hk.ls_pending_on = false;
    if (hk.aim_set) {
        g_mod->camera_release();
    }
    lock_cam::set_view(nullptr);
    hk.aim_set = false;
    hk.aim_release = 0;
}

// The camera's turn flags back as the game had them.
void held_aim_flags_back() {
    if (hk.aim_flags_set && valid(hk.aim_cam)) {
        const gaddr vars = peek<std::uint32_t>(hk.aim_cam + OMNI_CAMERA_VARS);
        if (valid(vars)) {
            poke<int32_t>(vars + OMNI_CAMERA_TURN_FLAGS, hk.aim_flags);
        }
    }
    hk.aim_flags_set = false;
}

// One camera (setting one_camera): the strafe view written into the game's follow camera itself, right
// after its update, instead of shown over it with camera_set. Its record (the view drawn: rows +0x00
// forward, +0x10 right, +0x20 up, the eye +0x30, the forward before +0x40), and its state, so that
// when the strafe button is let go it goes on from this view by itself (follow_camera_orbit: the eye is the pivot
// +0xA0, plus up x the height +0x160, plus the offset +0x140, which springs toward the orbit
// +0x130 by the turn, tilt and length springs whose speeds are +0x150, +0x154, +0x158): the offset
// is the view's, the orbit turned onto it at its own length, the springs' speeds 0.
bool ls_write_game(const openrac_camera& v) {
    const gaddr cam = hk.aim_cam;
    if (!valid(cam)) {
        return false;
    }
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    if (!valid(vars)) {
        return false;
    }
    const float flat = std::sqrt(v.forward[0] * v.forward[0] + v.forward[1] * v.forward[1]);
    if (!(flat > 1e-4f)) {
        return false;
    }
    const float right[3] = {v.forward[1] / flat, -v.forward[0] / flat, 0.0f};
    const float up[3] = {right[1] * v.forward[2] - right[2] * v.forward[1],
                         right[2] * v.forward[0] - right[0] * v.forward[2],
                         right[0] * v.forward[1] - right[1] * v.forward[0]};
    float off[3];
    const float height = peek<float>(vars + 0x160);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(cam + 4 * i, v.forward[i]);
        poke<float>(cam + 0x10 + 4 * i, right[i]);
        poke<float>(cam + 0x20 + 4 * i, up[i]);
        poke<float>(cam + 0x30 + 4 * i, v.eye[i]);
        poke<float>(cam + 0x40 + 4 * i, v.forward[i]);
        hk.aim_game_eye[i] = v.eye[i];  // (the eye given back before the camera's next update)
        off[i] = v.eye[i] - peek<float>(vars + 0xA0 + 4 * i) - (i == 2 && std::isfinite(height) ? height : 0.0f);
    }
    const float ol = std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
    float gl = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        gl += peek<float>(vars + 0x130 + 4 * i) * peek<float>(vars + 0x130 + 4 * i);
    }
    gl = std::sqrt(gl);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(vars + 0x140 + 4 * i, off[i]);
        if (ol > 1e-3f && gl > 1e-3f) {
            poke<float>(vars + 0x130 + 4 * i, off[i] / ol * gl);
        }
    }
    poke<float>(vars + 0x150, 0.0f);
    poke<float>(vars + 0x154, 0.0f);
    poke<float>(vars + 0x158, 0.0f);
    // Its length as the offset's, so its length spring has nothing to do (follow_camera_orbit: the
    // goal length is +0x15C less +0x200).
    if (ol > 1e-3f) {
        poke<float>(vars + 0x15C, ol + peek<float>(vars + 0x200));
    }
    return true;
}

// The level's tick done (its camera updated, the picture not yet drawn): the strafe view written into
// the game's camera.
// The level's tick done: the camera's direction in each place the game keeps it, for the next tick
// line (" | end ..."): the camera record's forward, player_camera_matrix's row 0, camera_yaw, and
// gCameraLvl's eye from his feet. To find which of them the picture follows.
void end_probe() {
    if (!opt.trace || !playing() || !valid(hk.aim_cam)) {
        hk.end_note.clear();
        return;
    }
    const gaddr mat = level_at(g_disc->cam_matrix);
    const gaddr g = level_at(g_disc->game_camera);
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS + 4));
    const float hz = peek<float>(hero_at(OMNI_HERO_POS + 8));
    char note[200];
    std::snprintf(note, sizeof note,
                  " | end rec %.2f mat %.2f yaw %.2f geye %+.2f %+.2f %+.2f reye %+.2f %+.2f %+.2f",
                  std::atan2(peek<float>(hk.aim_cam + 4), peek<float>(hk.aim_cam)) * 57.29578f,
                  std::atan2(peek<float>(mat + 4), peek<float>(mat)) * 57.29578f,
                  peek<float>(level_at(g_disc->camera_yaw)) * 57.29578f,
                  peek<float>(g + 0x140) - hx, peek<float>(g + 0x144) - hy, peek<float>(g + 0x148) - hz,
                  peek<float>(hk.aim_cam + 0x30) - hx, peek<float>(hk.aim_cam + 0x34) - hy, peek<float>(hk.aim_cam + 0x38) - hz);
    hk.end_note = note;
}

void ls_write_pending() {
    end_probe();
    if (hk.ls_pending_on) {
        hk.ls_pending_on = false;
        if (hk.aim_set && playing()) {
            ls_write_game(hk.ls_pending);
        }
    }
}

// After each tick: no follow camera update this tick (a scene, a vehicle, a scripted camera),
// the game's own camera.
void held_aim_frame() {
    held_aim_flags_back();
    if (hk.aim_cam_frame != hk.frame || !playing()) {
        hk.aim_on = false;
        held_aim_let_go();
    }
}

// Right after the follow camera's update, in the same tick (1.18.5: was after the tick, so the
// picture got the view a frame after Ratchet moved, which shook): the lock-strafe view, or easing
// between it and the game's camera.
void held_aim_view() {
    held_aim_flags_back();
    if (!playing()) {
        hk.aim_on = false;
        held_aim_let_go();
        return;
    }
    if (!hk.aim_on && hk.aim_release <= 0) {
        held_aim_let_go();
        return;
    }
    // The game's own camera as its update left it (its record: rows +0x00, place +0x30).
    float gf[3], ge[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        gf[i] = peek<float>(hk.aim_cam + 4 * i);
        ge[i] = peek<float>(hk.aim_cam + 0x30 + 4 * i);
        hk.aim_game_eye[i] = ge[i];
    }
    const float glen = std::sqrt(gf[0] * gf[0] + gf[1] * gf[1] + gf[2] * gf[2]);
    if (!(glen > 0.5f && glen < 2.0f)) {
        held_aim_let_go();
        return;
    }
    for (float& f : gf) {
        f /= glen;
    }
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS + 4));
    const float hz = peek<float>(hero_at(OMNI_HERO_POS + 8));

    // Letting go: the follow camera's own points turned onto the aim once, so it goes on from there.
    // (One camera: it was kept in step with the view each tick, so it is there already; the view
    // then eases to it, below.)
    if (!hk.aim_on) {
        restore_game_distance();
    }
    if (opt.one_camera && !hk.aim_on) {
        hk.ls_handed_back = true;
    }
    if (!hk.aim_on && !hk.ls_handed_back) {
        hk.ls_handed_back = true;
        const float d = std::remainder(hk.aim_yaw - std::atan2(gf[1], gf[0]), 6.2831853f);
        const gaddr vars = peek<std::uint32_t>(hk.aim_cam + OMNI_CAMERA_VARS);
        if (valid(vars)) {
            const float c = std::cos(d), sn = std::sin(d);
            for (std::uint32_t o : {0x0u, 0x40u, 0xA0u, 0xD0u}) {
                const float x = peek<float>(vars + o) - hx, y = peek<float>(vars + o + 4) - hy;
                poke<float>(vars + o, hx + x * c - y * sn);
                poke<float>(vars + o + 4, hy + x * sn + y * c);
            }
            const float x = peek<float>(vars + 0x130), y = peek<float>(vars + 0x134);
            poke<float>(vars + 0x130, x * c - y * sn);
            poke<float>(vars + 0x134, x * sn + y * c);
        }
    }

    // The lock-strafe camera: the eye over him, the view straight back from it along the aim.
    ls_eye_step(hz);
    const float pivot[3] = {hx, hy, hk.ls_eye_z};
    const float cp = std::cos(hk.aim_pitch);
    const float f[3] = {std::cos(hk.aim_yaw) * cp, std::sin(hk.aim_yaw) * cp, std::sin(hk.aim_pitch)};
    // Walls cut the distance at once; it eases back out.
    float room = OMNI_LS_DISTANCE;
    const float far[3] = {pivot[0] - f[0] * (OMNI_LS_DISTANCE + OMNI_LS_WALL_GAP),
                          pivot[1] - f[1] * (OMNI_LS_DISTANCE + OMNI_LS_WALL_GAP),
                          pivot[2] - f[2] * (OMNI_LS_DISTANCE + OMNI_LS_WALL_GAP)};
    openrac_line_hit hit{};
    if (g_mod->collision_line(pivot, far, hit, OPENRAC_LINE_LEVEL, -1) && hit.hit) {
        const float dx = hit.point[0] - pivot[0], dy = hit.point[1] - pivot[1], dz = hit.point[2] - pivot[2];
        room = std::fmax(0.3f, std::sqrt(dx * dx + dy * dy + dz * dz) - OMNI_LS_WALL_GAP);
    }
    if (room < hk.ls_wall) {
        hk.ls_wall = room;
        hk.ls_wall_v = 0.0f;
    } else {
        hk.ls_wall_v = std::fmin(OMNI_LS_OUT_TOP, hk.ls_wall_v + OMNI_LS_OUT_ACCEL);
        hk.ls_wall = std::fmin(room, hk.ls_wall + hk.ls_wall_v);
    }
    const float le[3] = {pivot[0] - f[0] * hk.ls_wall, pivot[1] - f[1] * hk.ls_wall, pivot[2] - f[2] * hk.ls_wall};

    // How much of it is shown: easing in on the strafe, out after it.
    // (In smooth steps every tick: 1.18.3's release moved in whole twelfths, every 2 or 3 ticks.)
    if (hk.aim_on) {
        hk.ls_blend = std::min(OMNI_LS_BLEND_IN, hk.ls_blend + 1);
        hk.ls_w = std::fmax(hk.ls_w, smoothstep01(static_cast<float>(hk.ls_blend) / OMNI_LS_BLEND_IN));
    } else {
        hk.aim_release = std::max(0, hk.aim_release - 1);
        hk.ls_blend = 0;  // a new strafe starts from where the view is
        hk.ls_w = std::fmin(hk.ls_w, smoothstep01(static_cast<float>(hk.aim_release) / OMNI_AIM_RELEASE));
    }
    const float w = hk.ls_w;

    // The view's way: the game camera's yaw and pitch eased to the aim's (as angles, so the rows
    // stay exactly at right angles: camera_set refused blended vectors, code -1).
    const double g_yaw = std::atan2(gf[1], gf[0]);
    const double g_pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, gf[2])));
    const double yaw = g_yaw + std::remainder(static_cast<double>(hk.aim_yaw) - g_yaw, 6.283185307179586) * w;
    const double pitch = g_pitch + (static_cast<double>(hk.aim_pitch) - g_pitch) * w;
    const double cy = std::cos(yaw), sy = std::sin(yaw), cpv = std::cos(pitch), spv = std::sin(pitch);
    openrac_camera out{};
    out.size = sizeof out;
    for (std::uint32_t i = 0; i < 3; ++i) {
        out.eye[i] = ge[i] + (le[i] - ge[i]) * w;
    }
    out.forward[0] = static_cast<float>(cy * cpv);
    out.forward[1] = static_cast<float>(sy * cpv);
    out.forward[2] = static_cast<float>(spv);
    out.left[0] = static_cast<float>(-sy);
    out.left[1] = static_cast<float>(cy);
    out.left[2] = 0.0f;
    out.up[0] = static_cast<float>(-spv * cy);
    out.up[1] = static_cast<float>(-spv * sy);
    out.up[2] = static_cast<float>(cpv);
    const bool was = hk.aim_set;
    // The table's own call, for its answer: a refused camera_set leaves the last one held, so the
    // view stood still while he ran on; it is let go at once instead, the game's camera shown.
    int code = OPENRAC_HOOK_UNKNOWN;
    // One camera: the picture is this view (camera_set: the game builds its picture inside its
    // camera update from its own trailing follow point, so a view written into it lagged him,
    // 1.24.0 and 1.24.1), and the game's camera is put in step with it when the level's tick ends
    // (ls_write_pending), so that letting go of the strafe button hands the picture back with no blend.
    if (opt.one_camera && hk.aim_on) {  // (only while held: letting go, the game's goes its own way)
        hk.ls_pending = out;
        hk.ls_pending_on = true;
    }
    if (g_mod->has_camera()) {
        code = g_mod->api().camera_set(g_mod->handle(), &out);
    }
    hk.aim_set = code == OPENRAC_HOOK_OK;
    if (!hk.aim_set && was) {
        g_mod->camera_release();
    }
    hk.ls_eye_dirty = hk.ls_eye_dirty || hk.aim_set;
    char note[240];
    std::snprintf(note, sizeof note,
                  " ls %s w %.2f rel %d aim %.1f/%.1f rate %.3f/%.3f eyez %+.2f vz %+.3f wall %.2f game %.1f %.1f %.1f%s",
                  hk.aim_on ? "held" : "out", w, hk.aim_release, hk.aim_yaw * 57.29578f, hk.aim_pitch * 57.29578f,
                  hk.aim_yaw_rate, hk.aim_pitch_rate, hk.ls_eye_z - hz, hk.ls_eye_vz, hk.ls_wall, ge[0] - hx, ge[1] - hy,
                  ge[2] - hz, hk.aim_set ? "" : (" REFUSED " + std::to_string(code)).c_str());
    hk.ls_note = note;
    hk.aim_view = out;
    lock_cam::set_view(hk.aim_set ? &hk.aim_view : nullptr);
    if (hk.aim_set && !was && opt.trace) {
        trace_event("lock strafe: the view is the mod's");
    }
    if (!hk.aim_set && was && opt.trace) {
        trace_event("lock strafe: camera_set refused, code " + std::to_string(code));
    }
}

// At the start of his tick, while the mod's view is shown: the game's logic gets that view's way
// (the camera's yaw, and the rows stick_target turns the stick by), so he moves, turns and swings
// the wrench by what is on the screen. The camera writes its own over them in its update.
void held_aim_hero() {
    if (!hk.aim_set) {
        return;
    }
    const openrac_camera& v = hk.aim_view;
    poke<float>(level_at(g_disc->camera_yaw), std::atan2(v.forward[1], v.forward[0]));
    const gaddr rows = level_at(g_disc->cam_matrix);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(rows + 4 * i, v.forward[i]);
        poke<float>(rows + 0x10 + 4 * i, v.left[i]);
        poke<float>(rows + 0x20 + 4 * i, v.up[i]);
    }
}

// Each camera update, with the trace on: the view shown (the mod's, or the follow camera's record)
// for the tick lines, and a jolt (its eye or its turn changing speed suddenly) writes the two
// seconds around it, as a mark does.
void cam_watch(gaddr cam) {
    if (!opt.trace || !playing()) {
        hk.cam_note.clear();
        hk.cw_have = false;
        return;
    }
    float eye[3], fwd[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        eye[i] = hk.aim_set ? hk.aim_view.eye[i] : peek<float>(cam + 0x30 + 4 * i);
        fwd[i] = hk.aim_set ? hk.aim_view.forward[i] : peek<float>(cam + 4 * i);
    }
    const float yaw = std::atan2(fwd[1], fwd[0]);
    const float pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, fwd[2])));
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS + 4));
    const float hz = peek<float>(hero_at(OMNI_HERO_POS + 8));
    const float rx = eye[0] - hx, ry = eye[1] - hy, rz = eye[2] - hz;
    float vel[3] = {0, 0, 0}, acc = 0.0f, yaw_v = 0.0f, pitch_v = 0.0f, turn_acc = 0.0f;
    if (hk.cw_have) {
        for (int i = 0; i < 3; ++i) {
            vel[i] = eye[i] - hk.cw_eye[i];
            const float a = vel[i] - hk.cw_vel[i];
            acc += a * a;
        }
        acc = std::sqrt(acc);
        yaw_v = std::remainder(yaw - hk.cw_yaw, 6.2831853f);
        pitch_v = pitch - hk.cw_pitch;
        turn_acc = std::fmax(std::fabs(yaw_v - hk.cw_yaw_v), std::fabs(pitch_v - hk.cw_pitch_v));
    }
    char note[200];
    std::snprintf(note, sizeof note,
                  " | cam %s yaw %.1f pitch %.1f eye %+.2f %+.2f %+.2f d %.2f turn %+.4f acc %.3f tacc %.4f rs %+.2f %+.2f",
                  hk.aim_set ? "mod" : "game", yaw * 57.29578f, pitch * 57.29578f, rx, ry, rz,
                  std::sqrt(rx * rx + ry * ry), yaw_v, acc, turn_acc, peek<float>(pad_at(OMNI_PAD_ANALOG)),
                  peek<float>(pad_at(OMNI_PAD_ANALOG + 4)));
    hk.cam_note = std::string(note) + (hk.ls_note.empty() ? "" : " |" + hk.ls_note);

    // A jolt: the eye's speed changing by more than 0.06 a tick, or the turn by more than 0.02 rad.
    if (hk.cw_cooldown > 0) {
        --hk.cw_cooldown;
    }
    if (hk.cw_have && hk.cw_cooldown == 0 && (acc > 0.06f || turn_acc > 0.02f)) {
        ++hk.jolts;
        char line[200];
        std::snprintf(line, sizeof line, "======== JOLT %d ======== eye change %.3f, turn change %.4f, %s camera%s",
                      hk.jolts, acc, turn_acc, hk.aim_set ? "the mod's" : "the game's", hk.ls_note.empty() ? "" : hk.ls_note.c_str());
        trace_event(line);
        trace_dump("jolt");
        hk.cw_cooldown = 180;
    }
    // The camera far from him (more than 10 units): written down at once, with the two seconds
    // around it, and the game camera's distance setting and default (orbit +0x2C, +0x58).
    if (hk.far_cooldown > 0) {
        --hk.far_cooldown;
    }
    const float dist = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (hk.cw_have && dist > 10.0f && hk.far_cooldown == 0) {
        const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
        char line[220];
        std::snprintf(line, sizeof line,
                      "======== CAMERA FAR ======== %.1f units from him, %s camera, L2 %s, distance setting %.2f "
                      "(default %.2f)",
                      dist, hk.aim_set ? "the mod's" : "the game's", hk.strafe_held ? "held" : "up",
                      valid(vars) ? peek<float>(vars + 0x15C) : -1.0f, valid(vars) ? peek<float>(vars + 0x188) : -1.0f);
        trace_event(line);
        trace_dump("camera far");
        hk.far_cooldown = 300;
    }
    for (int i = 0; i < 3; ++i) {
        hk.cw_eye[i] = eye[i];
        hk.cw_vel[i] = vel[i];
    }
    hk.cw_yaw = yaw;
    hk.cw_pitch = pitch;
    hk.cw_yaw_v = yaw_v;
    hk.cw_pitch_v = pitch_v;
    hk.cw_have = true;
}

template <class Original>
void follow_camera_hook(Original original, gaddr cam) {
    lock_cam::set_game_camera(level_at(g_disc->game_camera));
    held_aim_camera(cam);
    const float turn_scale = fix_hyperstrike_turn::turn_scale(cam);
    undo_cam_edits();
    const bool uya = uya_camera_on();
    if (uya) {
        uya_camera_values();
    }
    // Firing a weapon rac1 flags (item_defs +0x30: the Pyrocitor, the Suck Cannon), its camera
    // asks for the strafe camera (follow_camera_apply_overrides: hero +0x20AA): not with free_fire,
    // unless strafing.
    const gaddr flag = hero_at(OMNI_HERO_FIRE_CAM);
    const std::uint8_t fire_cam = peek<std::uint8_t>(flag);
    const bool hide = opt.free_fire && !hk.strafing && fire_cam != 0 && playing();
    if (hide) {
        poke<std::uint8_t>(flag, 0);
    }
    strafe_camera_requests(original, cam);
    if (hide) {
        poke<std::uint8_t>(flag, fire_cam);
    }
    if (uya) {
        uya_camera_drag();
    }
    if (opt.held_aim) {
        held_aim_view();
    }
    // Letting go of the strafe button, the follow camera's recentring (its turn-score timers) waits until the view
    // is its own again, so it doesn't swing round while the view eases back to it.
    if (opt.held_aim && !hk.aim_on && hk.aim_release > 0) {
        const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
        if (valid(vars)) {
            poke<int16_t>(vars + 0x12, 0);
            poke<int16_t>(vars + 0x14, 0);
            poke<int16_t>(vars + 0x16, 0);
        }
    }
    cam_watch(cam);

    if (opt.camera != OMNI_CAMERA_RAC1 || turn_scale < 1.0f) {
        set_camera_turn_speed(cam, turn_scale);
    }
}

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

// The launcher's settings as read_options reads them. A release build (OMNI_RELEASE) shows only
// the Vanilla Plus and Modern sections: every other setting reads its fixed value from
// release_fixed.h (tools/make_release.py: Modern's value, Debug off). The dev build reads all.
class SettingReader {
public:
    explicit SettingReader(openrac::Mod& mod) : m_mod(mod) {}

    template <class T>
    T setting(const char* key) const {
#ifdef OMNI_RELEASE
        for (const OmniFixedSetting& fixed : k_omni_release_fixed) {
            if (std::strcmp(fixed.key, key) == 0) {
                if constexpr (std::is_same_v<T, std::string>) {
                    return fixed.text;
                } else if constexpr (std::is_same_v<T, bool>) {
                    return fixed.number != 0;
                } else {
                    return static_cast<T>(fixed.number);
                }
            }
        }
#endif
        return m_mod.setting<T>(key);
    }

private:
    openrac::Mod& m_mod;
};

void read_options(openrac::Mod& game_mod, extras::Config& extra_cfg, bool& throw_swing, bool& ready_stance,
                  throw_swing::Amounts& pose_amounts) {
    const SettingReader mod{game_mod};
    // "UYA movement" (uya_movement)
    const bool uya_movement = mod.setting<bool>("uya_movement");
    opt.ground = uya_movement;               // was "ground": UYA running
    opt.air = uya_movement;                  // was "air": UYA air control
    extra_cfg.uya_stick = uya_movement;      // was "uya_stick": UYA stick push
    extra_cfg.uya_air_steer = uya_movement;  // was "uya_air_steer": UYA air steering

    // "Momentum kept in jumps" (keep_momentum) - the mod's own idea, not UYA's
    extra_cfg.keep_momentum = mod.setting<bool>("keep_momentum");
    extra_cfg.buttons = opt.buttons;
    opt.keep_momentum = extra_cfg.keep_momentum;

    // "Quick Select Time Freeze" (quick_select_time_freeze): every Quick Select change at once: he
    // keeps moving while the ring is up (the strafe button and his stick kept, his own stick again once Triangle is
    // let go) and the world is held while Triangle is held. Off: no Quick Select hook is taken.
    opt.qs_keep_moving = mod.setting<bool>("quick_select_time_freeze");
    opt.qs_pause = opt.qs_keep_moving;
    extra_cfg.qs_keep_moving = opt.qs_keep_moving;

    // "UYA strafing (L2)" (uya_strafe), with the hip twist (walking backwards too; no toggle).
    opt.strafe_on = mod.setting<bool>("uya_strafe");

    // "UYA strafe flips" (flips)
    opt.flips = mod.setting<bool>("flips");

    // "UYA lock-strafe camera" (uya_lock_strafe) - needs the strafe (the needs table below)
    // (Its radial aim stick and the eye held level through high jumps come with it; they were the
    // switches "radial_stick" and "ls_high_hold".)
    bool lock_strafe = mod.setting<bool>("uya_lock_strafe");

    // "Crosshairs when strafing" (lock_camera) - needs the strafe
    opt.lock_camera = mod.setting<bool>("lock_camera");
    // "Crosshair grow and shrink (L2)" (crosshair_grow) - a picture only
    opt.crosshair_grow = mod.setting<bool>("crosshair_grow");
    // "Crosshair turns red on enemies" (crosshair_enemy_colour) - a picture only
    opt.crosshair_enemy_colour = mod.setting<bool>("crosshair_enemy_colour");
    // "Crosshair browser" (crosshair_browser, Debug): each of the game's crosshairs, named on screen.
    opt.crosshair_browser = mod.setting<bool>("crosshair_browser");

    // "Target reticles" (target_reticles): shown / hidden (lock-on kept, no markers) / off (the
    // Blaster's, R.Y.N.O.'s and gold Devastator's target picks find nothing; Devastator missiles
    // lose theirs)
    const std::string reticles = mod.setting<std::string>("target_reticles");
    opt.reticles = 0;
    if (reticles == "hidden") {
        opt.reticles = 1;
    } else if (reticles == "off") {
        opt.reticles = 2;
    }
    // "Auto-aim on the crosshair's enemy" (crosshair_targeting): in the lock-strafe camera (the strafe button held, its
    // view up), the weapons marked so (data/weapons.h) target only the enemy the crosshair is on
    // (lock_cam). Needs the lock-strafe camera: the targeting is its, not the classic strafe's.
    opt.crosshair_targeting = mod.setting<bool>("crosshair_targeting");
    // "Modified Suck Cannon" (modified_suck_cannon, owner 1.2.193): its fired enemies ride the mod's own
    // shot, which bursts where it lands (suck_cannon.cpp). Off (or where suck_cannon::load can't run, NTSC): the game's own
    // Suck Cannon, and no Suck Cannon hook. The Suck Cannon settings below need it (the needs table).
    opt.suck_straight = mod.setting<bool>("modified_suck_cannon");
    // "Suck Cannon blast" (suck_cannon_blast), "...: fired enemies face the camera's way" (suck_cannon_face_camera),
    // "Suck Cannon pulls where the camera looks" (suck_cannon_pull_aim): parts of it (suck_cannon.cpp).
    opt.suck_blast = mod.setting<bool>("suck_cannon_blast");
    opt.suck_face_camera = mod.setting<bool>("suck_cannon_face_camera");
    opt.suck_pull_aim = mod.setting<bool>("suck_cannon_pull_aim");
    // Its shot (owner 1.2.282, each to be changed back later): "Modified Suck Cannon: fires in an arc"
    // (suck_cannon_arc; always 1.2.199-1.2.281), "...: shot speed (%)" (suck_cannon_speed; 150 always
    // 1.2.140-1.2.281), "...: bursts at its range" (suck_cannon_range_burst; none 1.2.199-1.2.281).
    opt.suck_shot.arc = mod.setting<bool>("suck_cannon_arc");
    opt.suck_shot.speed = static_cast<float>(mod.setting<int>("suck_cannon_speed")) / 100.0f;
    opt.suck_shot.range_burst = mod.setting<bool>("suck_cannon_range_burst");
    // "Modified Suck Cannon: direct hits hurt" (suck_cannon_direct_hit; always 1.2.150-1.2.283, off 1.2.284).
    opt.suck_shot.direct_hit = mod.setting<bool>("suck_cannon_direct_hit");
    // "Modified Suck Cannon: fired enemies leave in their flying pose" (suck_cannon_fired_pose, owner 1.2.288).
    opt.suck_shot.fired_pose = mod.setting<bool>("suck_cannon_fired_pose");
    // "Modified Suck Cannon: fired enemies roll forward (turns a second)" (suck_cannon_spin_speed, owner 1.2.290, a front
    // roll since 1.2.292; 0: none).
    opt.suck_shot.spin = static_cast<float>(mod.setting<int>("suck_cannon_spin_speed"));
    // "Modified Bomb Glove" (modified_bomb_glove, owner 1.2.207; 1.2.202-1.2.206 two settings): in the lock-strafe
    // camera the glove throws where the screen's middle points, snaps to a near enemy, and draws its arc line.
    opt.bomb_glove = mod.setting<bool>("modified_bomb_glove");
    // "Bomb Glove aim" (bomb_glove_aim, owner 2026-12-16): Floor (as before) or Crosshair; a part of the Modified
    // Bomb Glove, read by bomb_glove.cpp only (docs-archive/BOMB-GLOVE-MODES.md).
    opt.bomb_glove_crosshair = mod.setting<std::string>("bomb_glove_aim") == "crosshair";
    // The throwing gloves (gloves.cpp, owner 1.2.229): "Gloves throw instantly" (was the Bomb Glove's alone, 1.2.226)
    // and "Gloves aim with the aim camera" (needs the lock-strafe camera, in the needs table).
    opt.glove_at_once = mod.setting<bool>("gloves_throw_at_once");
    opt.glove_aim_camera = mod.setting<bool>("gloves_aim_camera");
    opt.glove_no_classic_lock = mod.setting<bool>("gloves_no_classic_lock");

    // "R2 shoots" (r2_shoot)
    opt.r2_shoot = mod.setting<bool>("r2_shoot");

    // "More responsive firing" (firing_fixes)
    const bool firing_fixes = mod.setting<bool>("firing_fixes");
    opt.free_fire = firing_fixes;               // was "free_fire": no camera lock or slow turn
    extra_cfg.fire_double_jump = firing_fixes;  // was "fire_double_jump": double jump while firing
    extra_cfg.double_jump_throw = firing_fixes;  // the Bomb Glove throws in the double jump (1.2.213)
    extra_cfg.throw_gives_way = firing_fixes;    // a standing throw ends for the pushed stick (1.2.213)

    // "UYA wrench" (uya_wrench): UYA's timing, the combo chaining a frame sooner (matched by hand
    // against the PS2 game), and the hyper-strike's timing with it.
    opt.wrench = mod.setting<bool>("uya_wrench");
    opt.combo_early = opt.wrench ? 1 : 0;
    extra_cfg.uya_slam = opt.wrench;

    // "UYA camera" (uya_camera)
    opt.camera = mod.setting<bool>("uya_camera") ? OMNI_CAMERA_UYA : OMNI_CAMERA_RAC1;
    opt.pause_classic_hyperstrike_turn = mod.setting<bool>("pause_classic_hyperstrike_turn");
    opt.fix_double_glove_throw_sound = mod.setting<bool>("fix_double_glove_throw_sound");
    opt.fix_glove_empty_sound = mod.setting<bool>("fix_glove_empty_sound");

    // "L2 + Square wrench throw" (quick_throw)
    extra_cfg.quick_throw = mod.setting<bool>("quick_throw");

    // "R1 button" (r1_button): crouch / pack_jump / combo
    const std::string r1 = mod.setting<std::string>("r1_button");
    extra_cfg.no_crouch = r1 == "pack_jump";  // was "no_crouch"
    extra_cfg.r1_combo = r1 == "combo";       // was "r1_combo"

    // The throw's upper-body swing animation (was "throw_swing") plays on any standing throw, so it
    // comes with either way of throwing: strafe + Square or the R1 combo button's R1 + Square.
    throw_swing = extra_cfg.quick_throw || extra_cfg.r1_combo;

    // "R1 crouch stance" (r1_ready_stance, testing): a share of the crouch blended onto him while R1
    // is held; needs R1 not to crouch (R1 button "Pack jump" or "Combo button"). A picture only.
    ready_stance = mod.setting<bool>("r1_ready_stance");

    // Its sliders, and the everyday face's: each 0 to 100 percent, how far that part goes toward
    // the full crouch: "R1 crouch: body / left arm / right arm / face / legs (%)"; "Everyday crouch
    // face (%)" (everyday_face: the crouch's face all the time standing, walking or running; any R1
    // button setting). (Each read is written out in full, so tests/manifest_check.py can find its
    // key.)
    auto percent = [](int value) { return static_cast<float>(std::clamp(value, 0, 100)) / 100.0f; };
    pose_amounts.stationary_crouch = percent(mod.setting<int>("r1_stationary_crouch"));
    pose_amounts.body = percent(mod.setting<int>("r1_crouch_body"));
    pose_amounts.left_arm = percent(mod.setting<int>("r1_crouch_left_arm"));
    pose_amounts.right_arm = percent(mod.setting<int>("r1_crouch_right_arm"));
    pose_amounts.head_follow = percent(mod.setting<int>("r1_crouch_head_follow"));  // "R1 crouch: head follows shoulders (%)"
    pose_amounts.ears = percent(mod.setting<int>("r1_crouch_ears"));            // "R1 crouch: ears droop (%)"
    pose_amounts.ears_perk = percent(mod.setting<int>("r1_crouch_ears_perk"));  // "R1 crouch: ears perk (%)"
    pose_amounts.face = percent(mod.setting<int>("r1_crouch_face"));
    pose_amounts.legs = percent(mod.setting<int>("r1_crouch_legs"));
    pose_amounts.everyday_face = percent(mod.setting<int>("everyday_face"));

    // "R1 sprint" (r1_sprint, testing): R1 held while running runs faster; needs R1 not to crouch.
    // "R1 sprint speed" (r1_sprint_speed): how much faster, 0 to 100 percent.
    opt.sprint = mod.setting<bool>("r1_sprint");
    const int sprint_percent = std::clamp(mod.setting<int>("r1_sprint_speed"), 0, 100);
    opt.sprint_speed = 1.0f + static_cast<float>(sprint_percent) / 100.0f;
    // "R1 sprint: arm swing (%)" (r1_sprint_arm_swing) and "R1 sprint: chest twist (%)"
    // (r1_sprint_chest_twist): his running movement while sprinting, 0 to 200 (100 = his own).
    pose_amounts.arm_swing = static_cast<float>(std::clamp(mod.setting<int>("r1_sprint_arm_swing"), 0, 200)) / 100.0f;
    pose_amounts.chest_twist = static_cast<float>(std::clamp(mod.setting<int>("r1_sprint_chest_twist"), 0, 200)) / 100.0f;
    // "R1 sprint: skate left arm / skate right arm (%)": each arm toward the ice skate's wide stance.
    pose_amounts.skate_left = static_cast<float>(std::clamp(mod.setting<int>("r1_sprint_skate_left_arm"), 0, 100)) / 100.0f;
    pose_amounts.skate_right = static_cast<float>(std::clamp(mod.setting<int>("r1_sprint_skate_right_arm"), 0, 100)) / 100.0f;

    // "R1 + Square: catch speed (%)" (r1_throw_catch_speed): the R1 + Square throw's catch, standing
    // (the game's crouch throw, extras.cpp) or moving (throw_swing.cpp), 100 its own speed to 300.
    extra_cfg.catch_speed = static_cast<float>(std::clamp(mod.setting<int>("r1_throw_catch_speed"), 100, 300)) / 100.0f;
    pose_amounts.catch_speed = extra_cfg.catch_speed;

    // The weapon demo idles (testing): standing still with such a weapon, its pause menu demo plays
    // as an idle (demo_idle.cpp). A picture only. One setting each.
    opt.demo_idles.blaster = mod.setting<bool>("blaster_demo_idle");
    opt.demo_idles.ryno = mod.setting<bool>("ryno_demo_idle");
    // "Demo browser" (demo_browser, Debug): [ and ] play each item demo on him, named on screen.
    opt.demo_idles.browser = mod.setting<bool>("demo_browser");

    // "UYA jump height" (uya_jump_height): off / always (from the start) / heli (once the Heli-Pack
    // is unlocked, the default)
    {
        const std::string jumps = mod.setting<std::string>("uya_jump_height");
        extra_cfg.uya_jumps = jumps == "always" || jumps == "heli";
        extra_cfg.uya_jumps_need_heli = jumps == "heli";
        extra_cfg.item_available = g_disc->item_available;
    }

    // Debug: the on-screen views (debug_view.cpp)
    opt.aim_laser = mod.setting<bool>("aim_laser");
    opt.info_panel = mod.setting<bool>("info_panel");
    opt.hit_spheres = mod.setting<bool>("hit_spheres");
    // "Suck Cannon shot ball" (suck_shot_ball): only with the mod's shot (suck_cannon.cpp).
    opt.shot_ball = mod.setting<bool>("suck_shot_ball");
    // "Gold weapon switch (Comma)" (gold_weapon_switch, Debug, testing): gold_switch.cpp.
    opt.gold_switch = mod.setting<bool>("gold_weapon_switch");
    opt.suck_cone = mod.setting<bool>("suck_cone");
    // "Suck Cannon distance crosshair" (suck_laser_marker, Experimental features since 1.2.293, off by default; owner 1.2.270): lock_cam.cpp.
    opt.suck_laser_marker = mod.setting<bool>("suck_laser_marker");
    // "Arc lines (Slash)" (arc_lines, Debug, owner 1.2.210): the arc a shot or throw would fly, for every lobbing
    // weapon (suck_cannon.cpp, bomb_glove.cpp); Slash shows and hides them all (lob::load_arc_key).
    opt.arc_line = mod.setting<bool>("arc_lines");
    // "Infinite Suck Cannon ammo (F9)" (suck_infinite_ammo, Debug, for testing): fired enemies go back into the gun.
    opt.suck_infinite = mod.setting<bool>("suck_infinite_ammo");

    // Debug: "trace", "trace_frames", or OPENRAC_UYA_MOVEMENT_TRACE
    const char* trace_env = env_var("OPENRAC_UYA_MOVEMENT_TRACE");
    const bool trace_env_on = trace_env != nullptr && std::strcmp(trace_env, "1") == 0;
    opt.trace = trace_env_on || mod.setting<bool>("trace");
    opt.trace_frames = opt.trace && (trace_env != nullptr || mod.setting<bool>("trace_frames"));
    extra_cfg.trace = opt.trace;

    // ==== What each feature needs: one line each (owner, 1.2.161) ====
    // A feature that only works with something else on says so here, not hidden in the line that reads
    // its setting. Whose need is off is switched off, in this order (a line may need one above it). To
    // let a feature work alone later, change its line; nothing else asks.
    const bool r1_not_crouch = extra_cfg.no_crouch || extra_cfg.r1_combo;  // R1 button "Pack jump" or "Combo button"
    const FeatureNeed needs[] = {
        {&lock_strafe, &opt.strafe_on},                // UYA lock-strafe camera: the strafe
        {&opt.lock_camera, &opt.strafe_on},            // Crosshairs when strafing: the strafe
        {&opt.crosshair_targeting, &lock_strafe},      // Crosshair targeting: the lock-strafe camera
        {&opt.suck_blast, &opt.suck_straight},         // Suck Cannon blast: the Modified Suck Cannon
        {&opt.suck_face_camera, &opt.suck_straight},   // fired enemies face the camera's way: the Modified Suck Cannon
        {&opt.suck_shot.fired_pose, &opt.suck_straight},  // fired enemies leave in their flying pose: the Modified Suck Cannon
        {&opt.suck_pull_aim, &opt.suck_straight},      // Suck Cannon pulls where the camera looks: the Modified Suck Cannon
        {&opt.suck_pull_aim, &lock_strafe},            // ...and the lock-strafe camera
        {&opt.shot_ball, &opt.suck_straight},          // Suck Cannon shot ball (Debug): the Modified Suck Cannon
        {&opt.bomb_glove, &lock_strafe},               // Modified Bomb Glove: the lock-strafe camera
        {&opt.bomb_glove_crosshair, &opt.bomb_glove},  // Bomb Glove aim "Crosshair": the Modified Bomb Glove
        {&opt.glove_aim_camera, &lock_strafe},         // Gloves aim with the aim camera: the lock-strafe camera
        {&opt.suck_infinite, &opt.suck_straight},      // Infinite Suck Cannon ammo (Debug): the Modified Suck Cannon
        {&opt.suck_laser_marker, &lock_strafe},        // Suck Cannon distance crosshair: the lock-strafe camera
        {&ready_stance, &r1_not_crouch},               // R1 crouch stance: R1 not crouching
        {&opt.sprint, &r1_not_crouch},                 // R1 sprint: R1 not crouching
    };
    for (const FeatureNeed& n : needs) {
        *n.on = *n.on && *n.needs;
    }
    opt.arc_line = opt.arc_line && (opt.suck_straight || opt.bomb_glove);  // Arc lines (Debug): a lobbing weapon's

    // What comes with a feature, once its needs are settled.
    opt.held_aim = lock_strafe;      // the lock-strafe camera itself
    opt.one_camera = lock_strafe;    // was "one_camera": written into the game's own camera
    pose_amounts.sprint = opt.sprint;
}

// ==== end of the setting groups ====

// ==== The tags this file owns (tags.h) ====
// Each answered by the function that decided it before tags existed, so asking the tag gives the
// same answer at the same moment.
void provide_tags() {
    using tags::Tag;
    tags::reset();
    tags::provide(Tag::Playing, playing);
    tags::provide(Tag::StrafeMode, in_strafe_mode);
    tags::provide(Tag::LockStrafe, in_lock_strafe);
    // The lock-strafe camera in use: the strafe button held, or its aim still held or easing back.
    tags::provide(Tag::LockStrafeCamera, [] {
        return opt.held_aim && (strafe_held() || hk.aim_on || hk.aim_set || hk.aim_release > 0);
    });
    tags::provide(Tag::Strafing, [] { return hk.strafing; });
    tags::provide(Tag::Backpedalling, [] { return hk.backpedal; });
    tags::provide(Tag::Sprinting, [] { return sprinting(state()); });
    // The sprint's body movement: whenever he sprints, but not strafing (on the side-step it rocks
    // him from side to side).
    tags::provide(Tag::SprintMoves, [] { return sprinting(state()) && !hk.strafing; });
}

}  // namespace

void load(openrac::Mod& mod) {
    g_mod = &mod;
    provide_tags();
    g_disc = omni_find_disc(std::string(mod.version()).c_str());
    if (!g_disc) {
        throw openrac::Error("Omni Controls supports the PAL v2.00 and NTSC-U v1.00 discs only; this one is "
                             + std::string(mod.version()));
    }
    game::bind(mod, *g_disc);

    opt = Options{};
    hk = Hooks{};
    extras::Config extra_cfg;
    bool throw_swing = false;
    bool ready_stance = false;
    throw_swing::Amounts pose_amounts;
    read_options(mod, extra_cfg, throw_swing, ready_stance, pose_amounts);

    const bool strafe = opt.strafe_on;
    const bool movement = strafe || opt.ground || opt.air || opt.wrench;
    const bool camera_turn = opt.camera != OMNI_CAMERA_RAC1;
    const bool extra = extras::load(mod, extra_cfg);
    opt.hook_update = movement;
    opt.hook_velocity = strafe || opt.ground;
    opt.hook_pad = strafe || opt.wrench || opt.r2_shoot || camera_turn;

    r2_shoot::load(opt.r2_shoot, opt.buttons.shoot);
    fix_hyperstrike_turn::load(opt.pause_classic_hyperstrike_turn);
    fix_glove_throw_sound::load(opt.fix_double_glove_throw_sound);
    fix_glove_empty_sound::load(opt.fix_glove_empty_sound);
    lock_cam::load(mod, opt.trace, *g_disc);
    if (opt.suck_cone) {
        suck_cone::load(mod, *g_disc);
    }
    lock_cam::set_reticles(opt.reticles);
    lock_cam::set_crosshair_targeting(opt.crosshair_targeting);
    lock_cam::set_laser_marker(opt.suck_laser_marker);
    crosshair::load(mod);
    // The Quick Select's ring: watched for "Keep moving in Quick Select", held for the pause. With both
    // off the mod takes no Quick Select hook (other mods may change the Quick Select).
    opt.qs_watch = opt.qs_keep_moving || opt.qs_pause;
    if (opt.qs_watch) {
        opt.qs_pause = quick_select::load(mod, opt.qs_pause, opt.trace, g_disc->hero);
    }

    // After the level's tick (its camera included), before the picture: write the strafe view into the
    // game's camera, and strip hidden/off target markers.
    std::string suck_why;  // why the Suck Cannon setting is off, for the summary
    if (opt.suck_straight) {
        opt.suck_straight = suck_cannon::load(mod, *g_disc, opt.trace, opt.suck_blast, opt.suck_face_camera, opt.suck_shot, opt.arc_line, opt.suck_infinite, opt.suck_pull_aim, suck_why);
    }
    std::string bomb_why;  // why the Bomb Glove setting is off, for the summary
    if (opt.bomb_glove) {
        opt.bomb_glove = bomb_glove::load(mod, opt.trace, opt.arc_line, opt.bomb_glove_crosshair, bomb_why);
    }
    if (opt.bomb_glove || opt.glove_at_once || opt.glove_aim_camera || opt.glove_no_classic_lock) {
        gloves::Settings gs;
        gs.at_once = opt.glove_at_once;
        gs.aim_camera = opt.glove_aim_camera;
        gs.no_classic_lock = opt.glove_no_classic_lock;
        gs.modified_bomb = opt.bomb_glove;
        opt.gloves = gloves::load(mod, gs, opt.trace, bomb_why);
        if (!opt.gloves) {
            opt.bomb_glove = false;  // its aim runs in the glove's update
            opt.glove_at_once = false;
            opt.glove_aim_camera = false;
            opt.glove_no_classic_lock = false;
        }
    }
    opt.arc_line = opt.arc_line && (opt.suck_straight || opt.bomb_glove);
    if (opt.arc_line) {
        lob::load_arc_key(mod);  // the Slash key: every arc line
    }
    if (opt.held_aim || opt.reticles != 0 || opt.qs_watch || opt.suck_straight || opt.hit_spheres || opt.shot_ball || opt.suck_cone || opt.arc_line) {
        try {
            mod.hook<hp::Level_UpdatePlay>([](auto original) {
                // Quick Select pause: the world held, only the ring runs (and the crosshair stays).
                if (opt.qs_watch && quick_select::hold(read_tick().fs)) {
                    quick_select::run_ring();
                    lock_cam::crosshair_held();
                    return;
                }
                original();
                if (opt.held_aim) {
                    ls_write_pending();
                }
                lock_cam::set_reticle_queue(level_at(g_disc->reticle_queue));
                lock_cam::after_level_tick();
                if (opt.suck_straight) {
                    suck_cannon::after_level_tick();
                }
                if (opt.hit_spheres || opt.shot_ball) {
                    debug_view::Sphere spheres[debug_view::kSphereMax];
                    int n = opt.shot_ball && opt.suck_straight ? suck_cannon::shot_balls(spheres, debug_view::kSphereMax) : 0;
                    n += opt.hit_spheres ? lock_cam::enemy_spheres(spheres + n, debug_view::kSphereMax - n) : 0;
                    debug_view::set_spheres(spheres, n);
                }
                if (opt.suck_cone || opt.arc_line) {
                    debug_view::Line lines[debug_view::kLineMax];
                    int n = opt.suck_cone ? suck_cone::lines(lines, debug_view::kLineMax) : 0;
                    n += opt.arc_line && opt.suck_straight ? suck_cannon::arc_lines(lines + n, debug_view::kLineMax - n) : 0;
                    n += opt.arc_line && opt.bomb_glove ? bomb_glove::arc_lines(lines + n, debug_view::kLineMax - n) : 0;
                    debug_view::set_lines(lines, n);
                }
            });
        } catch (const openrac::Error& e) {
            opt.one_camera = false;
            mod.warn(std::string("one camera and the end-of-tick probe are off: ") + e.what());
        }
    }

    // Around the item update (inside the hero's update, after his matrices): the gun aims at the
    // crosshair in the strafe mode, double-jump-while-firing puts the fire button back, and an empty glove's
    // fire press is used up (its transitions ran just before).
    if (opt.strafe_on || extra_cfg.fire_double_jump || extra_cfg.double_jump_throw || opt.fix_glove_empty_sound) {
        mod.hook<hp::Hero_UpdateEquippedItems>([](auto original) {
            fix_glove_empty_sound::after_transitions();
            extras::fire_jump_restore();
            held_aim_this_tick();
            lock_cam::aim_begin();
            original();
            lock_cam::aim_end();
        });
    }

    if (opt.held_aim) {
        mod.on_frame([] {
            held_aim_frame();
            lock_cam::throw_track();
        });
    }

    debug_view::load(mod, opt.aim_laser, opt.info_panel,
                     opt.demo_idles.browser || (opt.crosshair_browser && opt.lock_camera), opt.hit_spheres || opt.shot_ball || opt.suck_cone || opt.arc_line);

    skeleton::reset();
    const bool everyday_face = pose_amounts.everyday_face > 0.0f;
    const bool sprint_moves = opt.sprint && (pose_amounts.arm_swing != 1.0f || pose_amounts.chest_twist != 1.0f
                                             || pose_amounts.skate_left > 0.0f || pose_amounts.skate_right > 0.0f);
    if (throw_swing || ready_stance || everyday_face || sprint_moves) {
        throw_swing::load(mod, throw_swing, ready_stance, pose_amounts, opt.trace);
    }
    opt.demo_idle = demo_idle::load(mod, opt.demo_idles, opt.trace);

    // The gold switch and the crosshair browser both use the , key: the browser keeps it.
    std::string gold_why;
    if (opt.gold_switch && opt.crosshair_browser && opt.lock_camera) {
        opt.gold_switch = false;
        mod.warn("Gold weapon switch is off: the Crosshair browser uses the same key (,).");
    }
    if (opt.gold_switch) {
        opt.gold_switch = gold_switch::load(mod, *g_disc, gold_why);
    }

    // Each hook below is taken only for the settings that need it, so any one setting works alone.
    if (!movement && !camera_turn && !extra && !opt.r2_shoot && !opt.free_fire && opt.reticles == 0 && !opt.crosshair_targeting && !opt.suck_straight && !opt.bomb_glove && !opt.glove_at_once && !opt.glove_aim_camera && !opt.glove_no_classic_lock && !opt.qs_watch && !opt.hit_spheres && !opt.shot_ball && !opt.suck_cone && !opt.suck_laser_marker
        && !opt.pause_classic_hyperstrike_turn && !opt.fix_double_glove_throw_sound && !opt.fix_glove_empty_sound && !opt.demo_idle && !opt.gold_switch) {
        mod.info("All Omni Controls options are off: the game plays as normal.");
        return;
    }

    // Game functions only the strafe calls (its camera requests, and footsteps when backpedalling).
    if (strafe) {
        g_orbit_clamp = mod.required_function<ClampCall>(g_disc->orbit_clamp);
        g_start_slide = mod.required_function<NoArgCall>(g_disc->start_slide);
        g_lateral_spring = mod.required_function<TwoFloatCall>(g_disc->lateral_spring);
        g_play_sound = mod.function<SoundCall>(g_disc->play_sound);
    }

    // Every hook passes straight through to the game (or the next mod) when it has nothing to do.
    if (movement || extra) {
        mod.hook<hp::Hero_UpdateMotionInput>([](auto original) {
            if (opt.hook_update) {
                on_hero_motion(original);
            } else {
                original();
            }
            held_aim_this_tick();  // the strafe + Square throw is aimed in extras, next
            extras::after_motion_input();
            extras::fire_jump_hide();
            fix_glove_empty_sound::before_transitions();
        });
    } else if (opt.fix_glove_empty_sound) {
        mod.hook<hp::Hero_UpdateMotionInput>([](auto original) {
            original();
            fix_glove_empty_sound::before_transitions();
        });
    }
    if (movement || opt.fix_double_glove_throw_sound || extra_cfg.r1_combo) {
        mod.hook<hp::Hero_AdvanceAnimation>([](auto original) { on_advance_animation(original); });
    }
    if (strafe || opt.ground || opt.wrench || opt.free_fire) {
        mod.hook<hp::Hero_TurnToHeading>([](auto original, int32_t mode, float accel, float damp, float limit) {
            on_turn(original, mode, accel, damp, limit);
        });
    }
    if (extra || opt.hook_velocity) {
        mod.hook<hp::Hero_SetPlanarVelocity>([](auto original, float asked) {
            const float angle_out = extras::planar_angle(asked);  // landing while strafing
            if (opt.hook_velocity) {
                on_planar_velocity(original, angle_out);
            } else {
                original(angle_out);
            }
        });
    }

    std::string missing;

    missing += suck_why;
    missing += bomb_why;
    missing += gold_why;
    // Older OpenRAC builds lack this hook point; the rest of the mod still loads.
    if (opt.ground || opt.wrench || opt.sprint) {
        try {
            mod.hook<hp::Hero_ApproachSpeed>([](auto original, float rise, float fall) {
                on_approach_speed(original, rise, fall);
            });
        } catch (const openrac::Error& e) {
            missing = std::string(" No speed hook, so running speeds stay the original's (") + e.what() + ").";
        }
    }

    // Target reticles off: the weapons' target picks find nothing, so shots go along the aim and
    // the markers drawn on targets go too. Drones, the Glove of Doom's agents and the Tesla Claw's
    // arc still find their own targets.
    if (opt.reticles == 2) {
        try {
            mod.hook<hp::Weapon_Blaster_PickTarget>(
                [](auto, int32_t, std::uint32_t, std::uint32_t, std::uint32_t) -> std::uint32_t { return 0; });
            mod.hook<hp::Weapon_Ryno_PickTarget>(
                [](auto, std::uint32_t, std::uint32_t, std::uint32_t, float, float, float) -> std::uint32_t {
                    return 0;
                });
            mod.hook<hp::Weapon_GoldDevastator_PickTarget>([](auto, std::uint32_t, std::uint32_t, std::uint32_t) {});
        } catch (const openrac::Error& e) {
            missing += std::string(" Target reticles off: partly unavailable (") + e.what() + ").";
        }
    } else if (opt.crosshair_targeting) {
        // Auto-aim on the crosshair's enemy, and the homing rule (no green marker, no homing): the
        // Blaster's pick is the mod's in the lock-strafe mode or the reticles are hidden (lock_cam::crosshair_target),
        // and the gold Devastator's missiles never pick new targets of their own. The Devastator's lock
        // is set in lock_cam.
        try {
            mod.hook<hp::Weapon_Blaster_PickTarget>([](auto original, int32_t ignore, std::uint32_t from,
                                                       std::uint32_t yaw, std::uint32_t pitch) -> std::uint32_t {
                gaddr target = 0;
                if (lock_cam::crosshair_target(target)) {
                    return target;
                }
                return original(ignore, from, yaw, pitch);
            });
            mod.hook<hp::Weapon_GoldDevastator_PickTarget>(
                [](auto original, std::uint32_t missile, std::uint32_t data, std::uint32_t skip) {
                    if (!lock_cam::homing_rule_on()) {
                        original(missile, data, skip);
                    }
                });
        } catch (const openrac::Error& e) {
            missing += std::string(" Auto-aim on the crosshair's enemy: partly unavailable (") + e.what() + ").";
        }
    }

    if (extra || opt.hook_pad) {
        mod.hook<hp::Pad_ProcessReport>([](auto original, gaddr pad_address, gaddr report, int32_t size) {
            // extras undoes its edits before the poll and reads R1/R2 after the strafe took its buttons.
            const bool first_pad = pad_address == g_disc->pad;
            if (first_pad) {
                extras::pad_before();
            }
            if (opt.hook_pad) {
                on_pad_report(original, pad_address, report, size);
            } else {
                original(pad_address, report, size);
            }
            if (first_pad) {
                extras::pad_after();
            }
        });
    }

    if (strafe || camera_turn || opt.free_fire || opt.pause_classic_hyperstrike_turn) {
        mod.hook<hp::FollowCamera_ApplyOverrides>([](auto original, gaddr cam) { follow_camera_hook(original, cam); });
    }

    // One summary line in the log.
    std::string summary = "Disc: " + std::string(mod.version());
    summary += std::string(". Running: ") + (opt.ground ? "UYA" : "Original");
    summary += std::string(". Air control: ") + (opt.air ? "UYA" : "Original");
    summary += ". Strafe: ";
    if (!strafe) {
        summary += "Off";
    } else {
        summary += "L2 only";
        summary += opt.flips ? ", flips" : "";
        summary += ", hip twist";
    }
    if (opt.r2_shoot) {
        summary += ". R2 shoots";
    }
    summary += std::string(". Wrench: ") + (opt.wrench ? "UYA" : "Original");
    summary += std::string(". Camera: ") + (opt.camera == OMNI_CAMERA_UYA ? "UYA" : "Original");
    if (extra && !extras::describe().empty()) {
        summary += ". Omni Controls: " + extras::describe();
    }
    if (throw_swing) {
        summary += ", throw swing (head kept)";
    }
    if (ready_stance) {
        auto pc = [](float v) { return std::to_string(std::lround(v * 100.0f)) + "%"; };
        summary += ", R1 crouch stance (body " + pc(pose_amounts.body) + ", head follows shoulders " + pc(pose_amounts.head_follow) + ", left arm " + pc(pose_amounts.left_arm)
                   + ", right arm " + pc(pose_amounts.right_arm) + ", face " + pc(pose_amounts.face) + ", legs "
                   + pc(pose_amounts.legs) + ", ears droop " + pc(pose_amounts.ears) + ", perk "
                   + pc(pose_amounts.ears_perk) + ")";
    }
    summary += demo_idle::summary();
    if (opt.crosshair_targeting && opt.reticles != 2) {
        summary += ", auto-aim on the crosshair's enemy";
    }
    if (opt.suck_straight) {
        summary += ", Modified Suck Cannon";
        summary += opt.suck_blast ? " (its burst blasts, gold twice as strong)" : "";
        summary += opt.suck_face_camera ? " (fired enemies face the camera's way)" : "";
        summary += opt.suck_shot.fired_pose ? " (fired enemies leave in their flying pose)" : "";
        if (opt.suck_shot.spin > 0.0f) {
            summary += " (fired enemies roll forward " + std::to_string(static_cast<int>(opt.suck_shot.spin)) + " turns a second)";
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
    if (opt.glove_aim_camera) {
        summary += ", gloves aim with the aim camera";
    }
    if (opt.glove_no_classic_lock) {
        summary += ", gloves: no lock-on in the classic camera";
    }
    if (opt.gold_switch) {
        summary += ", gold weapon switch (,)";
    }
    if (everyday_face) {
        summary += ", everyday crouch face " + std::to_string(std::lround(pose_amounts.everyday_face * 100.0f)) + "%";
    }
    if (opt.sprint) {
        summary += ", R1 sprint +" + std::to_string(static_cast<int>(std::lround((opt.sprint_speed - 1.0f) * 100.0f))) + "%";
        if (sprint_moves) {
            summary += " (arm swing " + std::to_string(std::lround(pose_amounts.arm_swing * 100.0f)) + "%, chest twist "
                       + std::to_string(std::lround(pose_amounts.chest_twist * 100.0f)) + "%, skate arms "
                       + std::to_string(std::lround(pose_amounts.skate_left * 100.0f)) + "% / "
                       + std::to_string(std::lround(pose_amounts.skate_right * 100.0f)) + "%)";
        }
    }
    if (opt.trace) {
        summary += ". Trace: on";
    }
    summary += "." + missing;
    mod.info(summary);

    if (!missing.empty()) {
        mod.warn("This OpenRAC is too old for part of the mod: running speeds stay the original game's, and "
                 "the hyper-strike from high up doesn't drive forward. Update OpenRAC to get them.");
    }
}

}  // namespace omni_controls::rac1
