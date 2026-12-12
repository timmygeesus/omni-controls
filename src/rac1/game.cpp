// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls, first game: the hook layer. The movement decisions themselves are plain functions
// in move/ (run, air, strafe, camera, wrench) with no game memory; this file reads the game into
// them and writes back what they decide. Addresses: data/addresses.h; hero/pad offsets: data/memory.h.
//
// One tick, in hook order:
//   pad report        undo last tick's pad and camera edits; hide L2/R2 from the hero code while the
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

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "openrac/games/rac1.hpp"
#include "rac1/move/air.h"
#include "rac1/move/camera.h"
#include "rac1/data/addresses.h"
#include "rac1/debug_view.h"
#include "rac1/extras.h"
#include "rac1/move/run.h"
#include "rac1/data/memory.h"
#include "rac1/lock_cam.h"
#include "rac1/skeleton.h"
#include "rac1/move/strafe.h"
#include "rac1/throw_swing.h"
#include "rac1/wrench_ghost.h"
#include "rac1/uya.h"
#include "rac1/move/wrench.h"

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
    // Strafe
    std::uint32_t strafe = OMNI_PAD_L2 | OMNI_PAD_R2;  // the strafe's buttons; 0 = no strafe
    bool flips = true;
    bool twist = true;          // hips toward the stick, body toward the camera
    bool back_twist = false;    // ...walking backwards too
    // L2 camera and aiming (lock_cam.cpp)
    bool held_aim = false;      // UYA's lock-strafe camera
    bool one_camera = false;    // written into the game's own camera
    bool radial_stick = false;  // stick read radially
    bool ls_high_hold = false;  // stays level through high jumps
    bool lock_camera = false;   // crosshairs drawn while L2 strafes
    int reticles = 0;           // target reticles: 0 shown, 1 hidden, 2 off
    // Buttons and wrench
    bool r2_shoot = false;      // R2 is Circle, when it isn't a strafe button
    bool wrench = true;         // UYA wrench timing
    int combo_early = 0;        // the combo's next swing opens this many frames sooner
    // Camera turn speed: an OMNI_CAMERA_* (move/camera.h)
    int camera = OMNI_CAMERA_TUNED;
    // Debug
    bool trace = false;
    bool trace_frames = false;  // a line every tick, not only events and marks
    bool aim_laser = false;     // on-screen aim laser (debug_view.cpp)
    bool info_panel = false;    // on-screen info panel (debug_view.cpp)
    bool wrench_ghost = false;  // the thrown wrench flies through walls, drawn on top (wrench_ghost.cpp)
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
    bool l2_view = false;  // the L2 camera/crosshairs are on (strafing, or the long jump with L2)
    int sector = OMNI_STICK_FORWARD;
    int last_state = -1;
    std::string decided;     // what the mod did this tick (trace)

    // ---- Pad ----
    bool strafe_held = false;  // a strafe button is down (read before it's hidden from the game)
    bool l2_held = false;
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

    // ---- L2 lock-strafe camera ----
    bool aim_on = false;    // aim held this camera update
    bool aim_set = false;   // the mod's view is the one shown
    float aim_yaw = 0.0f, aim_pitch = 0.0f;
    float aim_yaw_rate = 0.0f, aim_pitch_rate = 0.0f;
    int aim_release = 0;    // frames of easing back after L2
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
    // The game camera's own distance setting (orbit +0x2C = vars +0x15C) from before L2: one camera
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

// ======== Reading and writing the game ========

template <class T>
T peek(gaddr at) {
    return g_mod->memory().read<T>(at);
}

template <class T>
void poke(gaddr at, T value) {
    g_mod->memory().write<T>(at, value);
}

// A pointer the game stored is usable if it's set and lands in the console's 32 MB of RAM.
bool valid(gaddr at) {
    return at != 0 && at < 0x02000000u;
}

gaddr hero_at(std::uint32_t field) { return g_disc->hero + field; }
gaddr pad_at(std::uint32_t field) { return g_disc->pad + field; }

// Level programs load to a different place per level, so level globals are relocated on each use.
gaddr level_at(std::uint32_t address) { return g_mod->relocate_level(0, address); }

float game_float(std::uint32_t address) { return peek<float>(g_mod->relocate(address)); }

// This tick's time units. Until the game has set them (a tick between 1/100 and 1/25 s, a scale near
// 1), NTSC's stand in.
omni_tick read_tick() {
    omni_tick t;
    t.ft = game_float(g_disc->frame_time);
    t.ft2 = game_float(g_disc->frame_time_sq);
    t.fs2 = game_float(g_disc->frame_scale_sq);
    t.fs = game_float(g_disc->frame_scale);
    const bool sane = t.ft > 0.01f && t.ft < 0.04f && t.ft2 > 0.0f && t.fs2 > 0.0f && t.fs > 0.5f
                      && t.fs < 2.0f;
    return sane ? t : omni_tick_ntsc();
}

int state() { return peek<int32_t>(hero_at(OMNI_HERO_STATE)); }

// The yaw the stick is read against: the held L2 aim if there is one, else the game camera's.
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

// The control modes where Ratchet is on his feet (standing, running, in the air, landing,
// swinging, waiting on an item, crouching): the strafe buttons only belong to the strafe there.
bool on_foot_mode(int mode) {
    static const int kFoot[] = {G1_MODE_IDLE, G1_MODE_RUN,    G1_MODE_FALL,              G1_MODE_JUMP,
                                G1_MODE_LAND, G1_MODE_ATTACK, G1_MODE_ITEM_RELEASE_WAIT, G1_MODE_CROUCH};
    for (int m : kFoot) {
        if (m == mode) {
            return true;
        }
    }
    return false;
}

// The strafe owns L2/R2 right now (the option is on, he's on foot, and not in the game's own
// strafe-like state 0x81).
bool strafe_owns_buttons() {
    if (opt.strafe == 0 || !playing()) {
        return false;
    }
    return on_foot_mode(peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE))) && state() != G1_STATE_OWN_STRAFE;
}

// A strafe button is down and owned, the follow camera is the one in use, and the gravity allows
// it. (Whether the strafe moves him is decided below.)
bool strafe_button_active() {
    if (!hk.strafe_held || !strafe_owns_buttons()) {
        return false;
    }
    const gaddr cam = peek<std::uint32_t>(level_at(g_disc->follow_cam));
    if (!valid(cam) || peek<int16_t>(cam + OMNI_CAMERA_KIND) != 0) {
        return false;
    }
    return omni_gravity_allows_strafe(peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)), state());
}

// This tick strafes (moves and turns as the strafe): not in the thruster-pack long jump, where UYA
// lets go of the strafe and the jump carries on as the game does it.
bool strafing_this_tick() {
    return strafe_button_active() && state() != G1_STATE_PACK_LONG_JUMP;
}

bool running_state(int st) { return st == G1_STATE_RUN || st == G1_STATE_RUN_WADING; }

// ======== The pad's history ========
// The game keeps the last OMNI_PAD_HIST_LEN polls in a ring: buttons pressed and the stick's angle.
// `back` = 1 is the newest poll.

int ring_slot(int back) {
    const int newest_next = peek<int16_t>(pad_at(OMNI_PAD_HIST_IDX));
    const int raw = (newest_next - back) % OMNI_PAD_HIST_LEN;
    return raw < 0 ? raw + OMNI_PAD_HIST_LEN : raw;
}

// How many polls the ring holds, up to `wanted`.
int ring_depth(int wanted) {
    const int held = peek<int32_t>(pad_at(OMNI_PAD_HIST_COUNT));
    return held < wanted ? held : wanted;
}

gaddr ring_buttons(int slot) { return pad_at(OMNI_PAD_HIST_BTN + 4 * slot); }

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
    const bool item_busy = peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)) == 2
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
    if (peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)) != G1_ITEM_WRENCH) {
        return false;
    }
    return peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)) == 2 && peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY)) != 0;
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
    v.square_age = press_age(OMNI_PAD_SQUARE);
    v.cross_age = press_age(OMNI_PAD_CROSS);
    // The game reads R2 together with R1 here.
    v.r1_held = (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & (OMNI_PAD_R1 | OMNI_PAD_R2)) != 0;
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
            ring_hide(OMNI_PAD_SQUARE, plan.hide_square);
        }
        if (plan.hide_cross > 0) {
            ring_hide(OMNI_PAD_CROSS, plan.hide_cross);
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

    const int square_age = press_age(OMNI_PAD_SQUARE);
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
            ring_hide(OMNI_PAD_SQUARE, late);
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
        ring_press(ring_slot(1), OMNI_PAD_SQUARE);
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
    if ((held & OMNI_PAD_R1) == 0) {
        poke<std::uint32_t>(held_at, held | OMNI_PAD_R1);
        hk.pad_r1 = OMNI_PAD_R1;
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
    const bool cross = polls_since_press(OMNI_PAD_CROSS, jump_window, &cross_slot) >= 0;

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
    if (opt.back_twist) {
        // back_twist: walking backwards, his back points where he goes (UYA keeps the hips straight
        // there), and the legs never turn past a quarter turn, where they'd spin round oddly.
        if (omni_backpedalling(hk.sector, peek<float>(hero_at(OMNI_HERO_STICK)))) {
            hips = omni_angle_sub(hips, OMNI_PI);
        }
        hips = std::fmax(-OMNI_HALF_PI, std::fmin(OMNI_HALF_PI, hips));
    }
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
void set_camera_turn_speed(gaddr cam) {
    const bool in_play = g_mod->loaded_level() >= 0 && peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0
                         && peek<int32_t>(level_at(g_disc->cinematic_mode)) == 0;
    if (!in_play) {
        return;
    }

    const gaddr gain_word = level_at(g_disc->cam_gain);
    const float game_gain = peek<float>(gain_word);
    const int speed_option = peek<int32_t>(g_mod->relocate(g_disc->cam_option));
    const float gain = omni_camera_gain(opt.camera, game_gain, speed_option);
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
    add(" square %d cross %d", press_age(OMNI_PAD_SQUARE), press_age(OMNI_PAD_CROSS));
    line += hk.decided;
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
    if (item == 0 || item >= 0x02000000u || peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)) != 2) {
        return -1;
    }
    return peek<std::int16_t>(item + 0xA6);
}

// Each tick with the trace on: his state, the item in hand and the level, written when they change;
// and the mark: L3 and R3 pressed together write "MARK n", a snapshot, the last two seconds' tick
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

    const std::uint32_t held = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD));
    const bool mark = (held & OMNI_PAD_MARK) == OMNI_PAD_MARK;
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
            peek<float>(hero_at(OMNI_HERO_STICK_Y)), hk.strafing ? 1 : 0, hk.l2_held ? 1 : 0, item,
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
    {
        if (!opt.trace_frames) {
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
    }
}

// R2 shoots: on foot in play, R2 becomes Circle, the fire button, in every copy the hero code reads
// (the menus read the _unmasked copies, which keep R2). Circle's press and release come from the
// remapped buttons (omni_remap_r2), and R2's pressure goes to Circle's.
void r2_fire() {
    // On foot, on the Swingshot's line (grapple 0xD, swing 0xE: it hangs on while the fire button
    // is held, so R2 let go there and he fell) and on a rail (grind 0xF: the hand item fires there
    // too, hero_wrench_and_grapple.c). Every other mode with the item input is a foot mode.
    const int mode = peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE));
    if (!opt.r2_shoot || !playing() || !(on_foot_mode(mode) || mode == 0xD || mode == 0xE || mode == 0xF)) {
        return;
    }

    const omni_pad_copies in{
        peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_PRESSED)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RELEASED)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RAW_HELD)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RAW_PRESSED)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RAW_RELEASED)),
    };
    const omni_pad_copies out = omni_remap_r2(
        in,
        peek<std::uint32_t>(pad_at(OMNI_PAD_PREV_HELD)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_PREV_RAW_HELD)),
        peek<int16_t>(pad_at(OMNI_PAD_PRESS_LOCK)) != 0 ? 1 : 0
    );
    poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), out.held);
    poke<std::uint32_t>(pad_at(OMNI_PAD_PRESSED), out.pressed);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RELEASED), out.released);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RAW_HELD), out.raw_held);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RAW_PRESSED), out.raw_pressed);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RAW_RELEASED), out.raw_released);
    // The latched copy is next poll's previous held.
    poke<std::uint32_t>(pad_at(OMNI_PAD_LATCHED), out.held);

    // The newest poll of the press history holds this poll's presses: an R2 press there becomes
    // Circle's, when Circle is pressed now.
    const gaddr slot = ring_buttons(ring_slot(1));
    const std::uint32_t pressed = peek<std::uint32_t>(slot);
    if (pressed & OMNI_PAD_R2) {
        poke<std::uint32_t>(slot, (pressed & ~OMNI_PAD_R2) | (out.pressed & OMNI_PAD_CIRCLE));
    }

    // R2's pressure (analog 15) goes to Circle's (analog 9).
    const float r2 = peek<float>(pad_at(OMNI_PAD_ANALOG + 4 * 15));
    if (r2 > peek<float>(pad_at(OMNI_PAD_ANALOG + 4 * 9))) {
        poke<float>(pad_at(OMNI_PAD_ANALOG + 4 * 9), r2);
    }
    poke<float>(pad_at(OMNI_PAD_ANALOG + 4 * 15), 0.0f);
}

// The pad words the hero code reads (the menus read separate unmasked copies, left alone).
const std::uint32_t kHeroPadWords[] = {OMNI_PAD_HELD,     OMNI_PAD_PRESSED,     OMNI_PAD_RELEASED, OMNI_PAD_RAW_HELD,
                                       OMNI_PAD_RAW_PRESSED, OMNI_PAD_RAW_RELEASED, OMNI_PAD_LATCHED};

gaddr analog_at(int button) { return pad_at(OMNI_PAD_ANALOG + 4 * button); }

// Hook: the first pad's report. Undo last tick's pad and camera edits, let the game read the pad,
// apply R2-shoots, then - on foot with the strafe on - keep the strafe buttons for the mod and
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
    r2_fire();

    const bool strafe_owns = strafe_owns_buttons();
    const std::uint32_t buttons = opt.strafe;
    const std::uint32_t held = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD));
    hk.strafe_held = strafe_owns && (held & buttons) != 0;
    hk.l2_held = strafe_owns && (held & OMNI_PAD_L2) != 0;
    if (!strafe_owns) {
        return;
    }

    for (std::uint32_t word : kHeroPadWords) {
        poke<std::uint32_t>(pad_at(word), without(peek<std::uint32_t>(pad_at(word)), buttons));
    }
    const gaddr newest = ring_buttons(ring_slot(1));
    poke<std::uint32_t>(newest, without(peek<std::uint32_t>(newest), buttons));

    // Their pressure too (L2 is analog button 14, R2 15).
    if (buttons & OMNI_PAD_L2) {
        poke<float>(analog_at(14), 0.0f);
    }
    if (buttons & OMNI_PAD_R2) {
        poke<float>(analog_at(15), 0.0f);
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

gaddr key_word(gaddr seq_record, int index) { return seq_record + OMNI_SEQ_FRAMES + 4 * index; }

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
    if (opt.wrench_ghost) {
        wrench_ghost::hero_starting();
    }
    undo_hero_edits();
    if (hk.idle_clamp) {
        hk.idle_clamp = false;
        cap_speed_after_stop();
    }
    uya_run_rate();
    if (!backpedal(original)) {
        original();
    }
}

// Hooks rac1.player.update_motion_input (hero_update). It sets the tick's context before the update
// and the steers for the transitions after it.
void held_aim_hero();  // (the L2 strafe camera's held aim, below)

// The mod keeps nothing from a tick out of play.
void forget_tick() {
    hk.active = false;
    hk.strafing = false;
    hk.l2_view = false;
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
    const bool moving_state =
        running_state(st) || omni_jump_state(st) || st == G1_STATE_FALL || st == G1_STATE_PACK_GLIDE;
    const int undo_ticks = omni_g1_ticks(OMNI_TWIST_UNDO_TICKS, &hk.tick);
    bool twisting = false;
    if (opt.twist && hk.strafing && moving_state) {
        // Unless back_twist is on, walking backwards keeps the hips straight.
        const int straight_back = !opt.back_twist && omni_backpedalling(hk.sector, stick);
        twisting = omni_hip_twist_on(push, st, straight_back) != 0;
    }

    hk.twisting = twisting;
    if (twisting) {
        twist();
        hk.untwist_ticks = undo_ticks;
    } else if (hk.untwist_ticks > 0) {
        untwist(hk.untwist_ticks == undo_ticks);
        hk.untwist_ticks -= 1;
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
                  hk.strafing ? "on" : "off", hk.l2_view ? "on" : "off", peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)),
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
    if (opt.wrench_ghost) {
        wrench_ghost::hero_starting();
    }
    lock_cam::set_frame_scale(hk.tick.fs);

    const int st = state();
    const bool new_state = hk.last_state != st || peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) == 0;
    hk.last_state = st;
    hk.strafing = strafing_this_tick();
    hk.sector = OMNI_STICK_FORWARD;
    if (hk.strafing) {
        hk.sector = omni_stick_sector(peek<float>(hero_at(OMNI_HERO_STICK_X)), peek<float>(hero_at(OMNI_HERO_STICK_Y)));
    }

    // The aim at screen centre comes with the lock-strafe camera or the crosshairs; with neither
    // (the classic strafe) guns aim as the game does.
    // The L2 view (lock-strafe camera, crosshairs, aim) stays on through the long jump too, though
    // the strafe itself lets go there: only the view, not the movement.
    hk.l2_view = hk.strafing || (st == G1_STATE_PACK_LONG_JUMP && strafe_button_active());
    lock_cam::set_on(hk.l2_view && hk.l2_held && (opt.held_aim || opt.lock_camera));
    lock_cam::set_draw(opt.lock_camera);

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

    if (!opt.ground) {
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
    const float uya_target = step.target * scale;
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

// ---- UYA style lock strafe (L2) ----
//
// While L2 strafes, the view is a lock-strafe camera of the mod's own, as UYA builds its own: an
// eye point over Ratchet (his x and y; a height that springs to 2.0 over him, holding still
// through jumps under 3 units), the stick turning and tilting the aim directly, and the view 6
// units straight back from the eye along the aim, cut short at once by walls and eased back out.
// The game's follow camera goes on under it (the stick taken from it by its turn flags 1 and 2),
// and the view eases from it on L2 and back to it after L2, so it feels like one camera changing
// its settings. Only the view changes (camera_set); the game's camera gets its own place back
// before its next update.
constexpr float OMNI_AIM_YAW_TOP = 0.05f;      // radians a tick at full stick
constexpr float OMNI_AIM_PITCH_TOP = 0.03f;    // radians a tick at full stick
constexpr float OMNI_AIM_SPEED_UP = 0.006f;    // the speeds ease up by this a tick (and drop at once)
// The stick: nothing inside 48/127, full at 124/127, straight between. A thumbstick let go springs
// back past the middle; read through 1.23's 0.1 dead zone and a speed that eased down, that turned
// the view back a little as it stopped (an overshoot and a ping back, both ways).
constexpr float OMNI_AIM_DEAD = 48.0f / 127.0f;
constexpr float OMNI_AIM_SPAN = 76.0f / 127.0f;
constexpr float OMNI_AIM_PITCH_DOWN = -1.2217f;  // UYA lock-strafe's limits: 70 down, 60 up
constexpr float OMNI_AIM_PITCH_UP = 1.0472f;
constexpr float OMNI_LS_EYE_HEIGHT = 2.0f;     // the eye over his feet
constexpr float OMNI_LS_JUMP_HOLD = 3.0f;      // jumps under this keep the eye's height
constexpr float OMNI_LS_HIGH_HOLD = 7.0f;      // with ls_high_hold: the packs' high jumps and UYA's
                                             // jump height too; above it the eye follows smoothly
constexpr float OMNI_LS_EYE_ACCEL = 0.00444f;  // the eye height's spring (UYA's)
constexpr float OMNI_LS_EYE_TOP = 0.533f;
constexpr float OMNI_LS_DISTANCE = 6.0f;       // the view this far back from the eye
constexpr float OMNI_LS_WALL_GAP = 0.3f;       // kept off walls
constexpr float OMNI_LS_OUT_ACCEL = 0.00556f;  // easing back out after a wall (UYA's)
constexpr float OMNI_LS_OUT_TOP = 0.333f;
constexpr int OMNI_LS_BLEND_IN = 12;           // ticks from the game's camera to this one
constexpr int OMNI_AIM_RELEASE = 30;           // and back after L2

float aim_shape(float u) {
    const float r = std::fabs(u);
    return r <= OMNI_AIM_DEAD ? 0.0f : std::copysign(std::fmin((r - OMNI_AIM_DEAD) / OMNI_AIM_SPAN, 1.0f), u);
}

// The stick, Modern (setting radial_stick): a radial dead zone, as modern third-person shooters
// read the aim stick. How far the stick is pushed in any direction counts, not each axis on its own
// (each axis's own dead zone, above, snapped small pushes onto the axes: a cross), and the direction
// is kept exactly. Nothing inside 0.15 of its travel, full at 0.95, and between them a gentle curve
// (to the power 1.5) so that small pushes turn slowly, for fine aim.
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
        if (opt.ls_high_hold && std::isfinite(base) && hz >= base) {
            // Level up to the hold, then up with him from there (no step at the hold).
            return base + OMNI_LS_EYE_HEIGHT + std::fmax(0.0f, hz - (base + OMNI_LS_HIGH_HOLD));
        }
        if (std::isfinite(base) && hz >= base && hz < base + OMNI_LS_JUMP_HOLD) {
            return base + OMNI_LS_EYE_HEIGHT;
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
    if (opt.radial_stick) {
        aim_shape_radial(x, y);
    } else {
        x = aim_shape(x);
        y = aim_shape(y);
    }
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
    if (!opt.held_aim || !hk.aim_on || !hk.aim_set || !hk.l2_held || !hk.l2_view || hk.ls_w < 0.999f) {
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

// In the follow camera's update, before it reads the stick: while L2 strafes, the stick steps the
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
    const bool on = opt.held_aim && playing() && hk.l2_view && hk.l2_held && valid(vars);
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

// Letting go of L2: the game camera's distance setting back as the game had it before L2 (one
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

// One camera (setting one_camera): the L2 view written into the game's follow camera itself, right
// after its update, instead of shown over it with camera_set. Its record (the view drawn: rows +0x00
// forward, +0x10 right, +0x20 up, the eye +0x30, the forward before +0x40), and its state, so that
// when L2 lets go it goes on from this view by itself (follow_camera_orbit: the eye is the pivot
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

// The level's tick done (its camera updated, the picture not yet drawn): the L2 view written into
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

    // How much of it is shown: easing in on L2, out after it.
    // (In smooth steps every tick: 1.18.3's release moved in whole twelfths, every 2 or 3 ticks.)
    if (hk.aim_on) {
        hk.ls_blend = std::min(OMNI_LS_BLEND_IN, hk.ls_blend + 1);
        hk.ls_w = std::fmax(hk.ls_w, smoothstep01(static_cast<float>(hk.ls_blend) / OMNI_LS_BLEND_IN));
    } else {
        hk.aim_release = std::max(0, hk.aim_release - 1);
        hk.ls_blend = 0;  // a new L2 starts from where the view is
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
    // (ls_write_pending), so that letting go of L2 hands the picture back with no blend.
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
                      dist, hk.aim_set ? "the mod's" : "the game's", hk.l2_held ? "held" : "up",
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
    // Letting go of L2, the follow camera's recentring (its turn-score timers) waits until the view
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

    // The `rac1` camera choice leaves the turn speed alone.
    if (opt.camera != OMNI_CAMERA_RAC1) {
        set_camera_turn_speed(cam);
    }
}

// Test builds only: the old strafe button choices (OPENRAC_UYA_MOVEMENT_TEST_STRAFE). Unknown
// values mean L2.
std::uint32_t test_strafe_buttons(const std::string& value) {
    struct Choice {
        const char* name;
        std::uint32_t buttons;
    };
    static const Choice kChoices[] = {{"both", OMNI_PAD_L2 | OMNI_PAD_R2}, {"r2", OMNI_PAD_R2}, {"off", 0}};
    for (const Choice& c : kChoices) {
        if (value == c.name) {
            return c.buttons;
        }
    }
    return OMNI_PAD_L2;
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

// Test builds only: the camera variants (OPENRAC_UYA_MOVEMENT_TEST_CAMERA). Unknown values mean UYA's.
int test_camera_variant(const std::string& value) {
    struct Choice {
        const char* name;
        int camera;
    };
    static const Choice kChoices[] = {{"rac1", OMNI_CAMERA_RAC1}, {"rac2", OMNI_CAMERA_RAC2}, {"tuned", OMNI_CAMERA_TUNED}};
    for (const Choice& c : kChoices) {
        if (value == c.name) {
            return c.camera;
        }
    }
    return OMNI_CAMERA_UYA;
}

const char* camera_name(int camera) {
    switch (camera) {
        case OMNI_CAMERA_UYA: return "Up Your Arsenal";
        case OMNI_CAMERA_TUNED: return "Tuned";
        case OMNI_CAMERA_RAC2: return "Going Commando";
        default: return "Original";
    }
}

// This disc's addresses, or nullptr if the mod doesn't know the disc (addresses are never guessed).
const omni_disc* find_disc(const std::string& version) {
    const omni_disc* found = nullptr;
    for (const omni_disc& d : k_omni_discs) {
        if (version == d.version) {
            found = &d;
        }
    }
    return found;
}

// Test builds only: OPENRAC_UYA_MOVEMENT_TEST_SWITCHES ("air=0,keep_momentum=1,...") sets the
// grouped switches one at a time by their old keys.
void apply_test_switches(const char* list, extras::Config& extra_cfg, bool& throw_swing) {
    std::string rest = list;
    while (!rest.empty()) {
        const std::size_t comma = rest.find(',');
        const std::string item = rest.substr(0, comma);
        rest = comma == std::string::npos ? std::string() : rest.substr(comma + 1);

        const std::size_t eq = item.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = item.substr(0, eq);
        const bool on = item.compare(eq + 1, std::string::npos, "1") == 0;

        if (key == "ground") {
            opt.ground = on;
        } else if (key == "air") {
            opt.air = on;
        } else if (key == "uya_stick") {
            extra_cfg.uya_stick = on;
        } else if (key == "uya_air_steer") {
            extra_cfg.uya_air_steer = on;
        } else if (key == "keep_momentum") {
            opt.keep_momentum = on;
            extra_cfg.keep_momentum = on;
        } else if (key == "back_twist") {
            opt.back_twist = on;
        } else if (key == "one_camera") {
            opt.one_camera = on;
        } else if (key == "radial_stick") {
            opt.radial_stick = on;
        } else if (key == "ls_high_hold") {
            opt.ls_high_hold = on;
        } else if (key == "free_fire") {
            opt.free_fire = on;
        } else if (key == "fire_double_jump") {
            extra_cfg.fire_double_jump = on;
        } else if (key == "throw_swing") {
            throw_swing = on && (extra_cfg.quick_throw || extra_cfg.r1_combo);
        }
    }
}

// ==== Setting groups ====
// Several launcher toggles each switch on a few of the mod's internal switches (opt.*, extra_cfg.*).
// Every feature reads only its own switch, never a launcher key, so splitting a group back into
// separate toggles is: give the switch its own mod.setting line (its old key is in the comment) and
// put that key back in openrac-mod.json. HANDOFF.md has the same map (1.34.0).
void read_options(openrac::Mod& mod, extras::Config& extra_cfg, bool& throw_swing) {
    // "UYA movement" (uya_movement)
    const bool uya_movement = mod.setting<bool>("uya_movement");
    opt.ground = uya_movement;               // was "ground": UYA running
    opt.air = uya_movement;                  // was "air": UYA air control
    extra_cfg.uya_stick = uya_movement;      // was "uya_stick": UYA stick push
    extra_cfg.uya_air_steer = uya_movement;  // was "uya_air_steer": UYA air steering

    // "Momentum kept in jumps" (keep_momentum) - the mod's own idea, not UYA's
    extra_cfg.keep_momentum = mod.setting<bool>("keep_momentum");
    opt.keep_momentum = extra_cfg.keep_momentum;

    // "UYA strafing (L2)" (uya_strafe). Before 1.36.0 the strafe was a button choice;
    // test_strafe_buttons() still reads those for the tests.
    opt.strafe = mod.setting<bool>("uya_strafe") ? OMNI_PAD_L2 : 0;
    if (const char* v = env_var("OPENRAC_UYA_MOVEMENT_TEST_STRAFE")) {
        opt.strafe = test_strafe_buttons(v);
    }
    const bool l2_strafes = (opt.strafe & OMNI_PAD_L2) != 0;
    opt.back_twist = opt.strafe != 0;  // was "back_twist": hips twist walking backwards too
    opt.twist = true;                  // the hip twist has no toggle

    // "UYA strafe flips" (flips)
    opt.flips = mod.setting<bool>("flips");

    // "UYA lock-strafe camera" (uya_lock_strafe) - only with L2 strafing
    const bool lock_strafe = l2_strafes && mod.setting<bool>("uya_lock_strafe");
    opt.held_aim = lock_strafe;      // the lock-strafe camera itself
    opt.one_camera = lock_strafe;    // was "one_camera": written into the game's own camera
    opt.radial_stick = lock_strafe;  // was "radial_stick": the modern radial stick
    opt.ls_high_hold = lock_strafe;  // was "ls_high_hold": stays level through high jumps

    // "Crosshairs when strafing" (lock_camera) - only with L2 strafing
    opt.lock_camera = l2_strafes && mod.setting<bool>("lock_camera");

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

    // "R2 shoots" (r2_shoot) - not while R2 strafes
    opt.r2_shoot = (opt.strafe & OMNI_PAD_R2) == 0 && mod.setting<bool>("r2_shoot");

    // "More responsive firing" (firing_fixes)
    const bool firing_fixes = mod.setting<bool>("firing_fixes");
    opt.free_fire = firing_fixes;               // was "free_fire": no camera lock or slow turn
    extra_cfg.fire_double_jump = firing_fixes;  // was "fire_double_jump": double jump while firing

    // "UYA wrench" (uya_wrench): UYA's timing, the combo chaining a frame sooner (matched by hand
    // against the PS2 game), and the hyper-strike's timing with it.
    opt.wrench = mod.setting<bool>("uya_wrench");
    opt.combo_early = opt.wrench ? 1 : 0;
    extra_cfg.uya_slam = opt.wrench;

    // "UYA camera" (uya_camera); the tests can pick the other variants
    opt.camera = mod.setting<bool>("uya_camera") ? OMNI_CAMERA_UYA : OMNI_CAMERA_RAC1;
    if (const char* v = env_var("OPENRAC_UYA_MOVEMENT_TEST_CAMERA")) {
        opt.camera = test_camera_variant(v);
    }

    // "L2 + Square wrench throw" (quick_throw)
    extra_cfg.quick_throw = mod.setting<bool>("quick_throw");

    // "R1 button" (r1_button): crouch / pack_jump / combo
    const std::string r1 = mod.setting<std::string>("r1_button");
    extra_cfg.no_crouch = r1 == "pack_jump";  // was "no_crouch"
    extra_cfg.r1_combo = r1 == "combo";       // was "r1_combo"

    // The throw's upper-body swing animation (was "throw_swing") plays on any standing throw, so it
    // comes with either way of throwing: L2 + Square or the R1 combo button's R1 + Square.
    throw_swing = extra_cfg.quick_throw || extra_cfg.r1_combo;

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
    opt.wrench_ghost = mod.setting<bool>("wrench_ghost");

    // Debug: "trace", "trace_frames", or OPENRAC_UYA_MOVEMENT_TRACE
    const char* trace_env = env_var("OPENRAC_UYA_MOVEMENT_TRACE");
    const bool trace_env_on = trace_env != nullptr && std::strcmp(trace_env, "1") == 0;
    opt.trace = trace_env_on || mod.setting<bool>("trace");
    opt.trace_frames = opt.trace && (trace_env != nullptr || mod.setting<bool>("trace_frames"));
    extra_cfg.trace = opt.trace;

    if (const char* v = env_var("OPENRAC_UYA_MOVEMENT_TEST_SWITCHES")) {
        apply_test_switches(v, extra_cfg, throw_swing);
    }
}
// ==== end of the setting groups ====

}  // namespace

void load(openrac::Mod& mod) {
    g_mod = &mod;
    g_disc = find_disc(std::string(mod.version()));
    if (!g_disc) {
        throw openrac::Error("Omni Controls supports the PAL v2.00 and NTSC-U v1.00 discs only; this one is "
                             + std::string(mod.version()));
    }

    opt = Options{};
    hk = Hooks{};
    extras::Config extra_cfg;
    bool throw_swing = false;
    read_options(mod, extra_cfg, throw_swing);
    const bool keep_head = true;

    const bool strafe = opt.strafe != 0;
    const bool movement = strafe || opt.ground || opt.air || opt.wrench;
    const bool camera_turn = opt.camera != OMNI_CAMERA_RAC1;
    const bool extra = extras::load(mod, extra_cfg);
    opt.hook_update = movement;
    opt.hook_velocity = strafe || opt.ground;
    opt.hook_pad = strafe || opt.wrench || opt.r2_shoot || camera_turn;

    lock_cam::load(mod, opt.trace, g_disc->hero, g_disc->moby_point);

    // After the level's tick (its camera included), before the picture: write the L2 view into the
    // game's camera, and strip hidden/off target markers.
    if (opt.held_aim || opt.reticles != 0 || opt.wrench_ghost) {
        try {
            mod.hook<hp::Level_UpdatePlay>([](auto original) {
                original();
                if (opt.wrench_ghost) {
                    wrench_ghost::end_of_tick();
                }
                if (opt.held_aim) {
                    ls_write_pending();
                }
                lock_cam::set_reticle_queue(level_at(g_disc->reticle_queue));
                lock_cam::after_level_tick();
            });
        } catch (const openrac::Error& e) {
            opt.one_camera = false;
            mod.warn(std::string("one camera and the end-of-tick probe are off: ") + e.what());
        }
    }

    // Around the item update (inside the hero's update, after his matrices): the gun aims at the
    // crosshair while L2 strafes, and double-jump-while-firing puts the fire button back.
    if ((opt.strafe & OMNI_PAD_L2) || extra_cfg.fire_double_jump) {
        mod.hook<hp::Hero_UpdateEquippedItems>([](auto original) {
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

    if (opt.wrench_ghost) {
        wrench_ghost::load(mod, g_disc->hero, opt.trace);
    }
    debug_view::load(mod, opt.aim_laser, opt.info_panel, opt.wrench_ghost);

    skeleton::reset();
    if (throw_swing) {
        throw_swing::load(mod, keep_head, opt.trace);
    }

    if (!movement && !camera_turn && !extra && !opt.r2_shoot) {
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
            held_aim_this_tick();  // the L2 + Square throw is aimed in extras, next
            extras::after_motion_input();
            extras::fire_jump_hide();
        });
    }
    if (movement) {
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
    // Older OpenRAC builds lack this hook point; the rest of the mod still loads.
    if (opt.ground || opt.wrench) {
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
    }
    lock_cam::set_reticles(opt.reticles);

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

    if (strafe || camera_turn || opt.free_fire) {
        mod.hook<hp::FollowCamera_ApplyOverrides>([](auto original, gaddr cam) { follow_camera_hook(original, cam); });
    }

    // One summary line in the log.
    std::string summary = "Disc: " + std::string(mod.version());
    summary += std::string(". Running: ") + (opt.ground ? "Up Your Arsenal" : "Original");
    summary += std::string(". Air control: ") + (opt.air ? "Up Your Arsenal" : "Original");
    summary += ". Strafe: ";
    if (!strafe) {
        summary += "Off";
    } else {
        summary += opt.strafe == (OMNI_PAD_L2 | OMNI_PAD_R2) ? "L2 or R2" : opt.strafe == OMNI_PAD_L2 ? "L2 only" : "R2 only";
        summary += opt.flips ? ", flips" : "";
        summary += opt.twist ? ", hip twist" : "";
    }
    if (opt.r2_shoot) {
        summary += ". R2 shoots";
    }
    summary += std::string(". Wrench: ") + (opt.wrench ? "Up Your Arsenal" : "Original");
    summary += std::string(". Camera: ") + camera_name(opt.camera);
    if (extra) {
        summary += ". Omni Controls: " + extras::describe();
    }
    if (throw_swing) {
        summary += std::string(", throw swing") + (keep_head ? " (head kept)" : "");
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
