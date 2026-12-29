// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: enhanced moves (enhanced_moves.h), by part.
#include "rac1/enhanced_moves.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "openrac/games/rac1.hpp"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/move/air.h"
#include "rac1/move/angles.h"
#include "rac1/move/wrench.h"
#include "rac1/steer.h"
#include "rac1/stick_response.h"
#include "rac1/uya.h"

namespace omni_controls::rac1::enhanced_moves {

namespace {

using game::hero_at;
using game::pad_at;
using game::peek;
using game::poke;
using openrac::gaddr;
namespace hp = openrac::rac1;

Config s_cfg;

void say(const std::string& text) {
    if (s_cfg.trace) {
        game::mod().info(text);
    }
}

// A button of `mask` pressed in the newest n polls of the press history, as the game's pad_pressed_within.
bool pressed_within(std::uint32_t mask, int n) {
    for (int i = 1; i <= n && i <= OMNI_PAD_HIST_LEN; ++i) {
        if (peek<std::uint32_t>(game::ring_buttons(game::ring_slot(i))) & mask) {
            return true;
        }
    }
    return false;
}

// Whether he is on foot under normal gravity, where UYA's jump numbers apply.
bool normal_ground() {
    return peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0 && peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) == 0
           && peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) == 0;
}

float flat(float x, float y) {
    return std::sqrt(x * x + y * y);
}

// ======== Running (Responsive movement) ========

omni_run_memory s_flags{};  // the run's two flags, kept from tick to tick
float s_k = 1.0f;           // the run's acceleration share, from the turn
bool s_idle_clamp = false;  // a stop made here: cap the speed next tick

// Show the game a ground speed just below the one where it would skid to a stop.
void hide_skid_speed(const omni_tick& t) {
    const float skid_from = G1_EXIT_STOP_SPEED * t.ft;
    if (peek<float>(hero_at(OMNI_HERO_SPEED_XY)) >= skid_from) {
        steer::edit_float(hero_at(OMNI_HERO_SPEED_XY), skid_from * 0.99f);
    }
}

// After a stop made here, UYA caps the leftover speed as he stands (the game has already handed the
// run's momentum to the idle state by now).
void cap_speed_after_stop(const omni_tick& t) {
    if (game::state() != G1_STATE_IDLE || peek<int32_t>(hero_at(OMNI_HERO_PREV_STATE)) != G1_STATE_RUN) {
        return;
    }
    const float cap = omni_stop_speed_cap(&t);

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

// ======== Stick (Responsive movement) ========

// UYA CHANGE (setting uya_stick): how far the stick counts as pushed. rac1 takes the stick's length
// (hero_switch_item.c, get_capped_hero_stick_magnitude); UYA takes the mean of the biggest axis and
// the length, capped at 1, so a diagonal reaches full sooner and a part push counts for more. Not with
// the modern stick response: its push is already the player's at every angle (stick_response.h).
void stick_push() {
    if (!s_cfg.stick_push || peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) != 0 || stick_response::shaping()) {
        return;
    }
    const float stick = peek<float>(hero_at(OMNI_HERO_STICK));
    if (!(stick > 0.0f)) {
        return;  // the dead zone, or the d-pad's own push, stays the game's
    }
    const float x = std::fabs(peek<float>(hero_at(OMNI_HERO_STICK_X))), y = std::fabs(peek<float>(hero_at(OMNI_HERO_STICK_Y)));
    const float len = std::sqrt(x * x + y * y);
    if (!(len > 0.0f) || std::fabs(len - stick) > 0.05f) {
        return;  // not the analog stick's length (the d-pad, or another mod's value)
    }
    poke<float>(hero_at(OMNI_HERO_STICK), std::fmin(1.0f, (std::fmax(x, y) + len) * 0.5f));
}

// ======== Air (Responsive movement) ========

// The jump group of hero_update_movement (move/air.h's omni_jump_state), where the air steering runs.
bool air_steer_state(int st) {
    switch (st) {
        case 0x07: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F:
        case 0x10: case 0x11: case 0x12: case 0x1C: case 0x3C: case 0x49: case 0x4C: case 0x5E:
        case 0x69:
            return true;
        default:
            return false;
    }
}
bool s_air_steer_on = false;  // this movement steers as UYA does

// ======== Jumps (Jump height; take-off, edge, ceiling: Responsive movement) ========

// The Heli-Pack is his: the game's unlocked-items bytes, the same the glide checks.
bool heli_unlocked() {
    return s_cfg.item_available != 0
           && peek<std::uint8_t>(game::mod().relocate(s_cfg.item_available) + G1_ITEM_HELI_PACK) != 0;
}

// UYA's jump heights apply now: Jump height is UYA (from the start; until 1.2.642 a choice waited for the Heli-Pack).
// Else the heights and the double jump's push are vanilla's, the Thruster-Pack's stronger push included.
bool uya_jumps_now() {
    return s_cfg.jumps;
}

// On a jump's first tick, before any physics: UYA's heights and ramp (Jump height: UYA) and its takeoff (Responsive
// movement), where the game set its usual ones (other jumps that share the state keep theirs).
void jump_entry(int st, bool first, const omni_tick& t) {
    const bool heights = uya_jumps_now();
    if (!first || !uya_has_jump(st) || !normal_ground() || !(heights || s_cfg.takeoff)) {
        return;
    }
    const float start = peek<float>(hero_at(OMNI_HERO_JUMP_HEIGHT_START));
    const float usual = st == G1_STATE_JUMP ? 1.47f : 1.0f;
    if (std::fabs(start - usual) > 1e-3f) {
        return;
    }
    const uya_jump j = uya_jump_values(&t);
    if (heights) {
        poke<float>(hero_at(OMNI_HERO_JUMP_HEIGHT), j.height);
        poke<float>(hero_at(OMNI_HERO_JUMP_HEIGHT_START), j.height);
        poke<float>(hero_at(OMNI_HERO_JUMP_HEIGHT_HELD), j.height_held);
        poke<int16_t>(hero_at(OMNI_HERO_JUMP_RAMP), static_cast<int16_t>(j.ramp));
    }
    if (s_cfg.takeoff) {
        poke<int32_t>(hero_at(OMNI_HERO_TAKEOFF_FRAME), j.takeoff);
    }
}

// The jump out of the water (uya.h): on its first tick, before any physics, UYA's jump in the place of the game's
// curve (deep water) or its slow jump (shallow).
void water_jump_entry(int st, bool first, const omni_tick& t) {
    if (!s_cfg.water_jump || !first || st != G1_STATE_WATER_JUMP || !normal_ground()) {
        return;
    }
    const uya_jump j = uya_water_jump_values(&t);
    poke<float>(hero_at(OMNI_HERO_JUMP_HEIGHT), j.height);
    poke<float>(hero_at(OMNI_HERO_JUMP_HEIGHT_START), j.height);
    poke<float>(hero_at(OMNI_HERO_JUMP_HEIGHT_HELD), j.height_held);
    poke<int16_t>(hero_at(OMNI_HERO_JUMP_RAMP), static_cast<int16_t>(j.ramp));
    poke<int32_t>(hero_at(OMNI_HERO_TAKEOFF_FRAME), j.takeoff);
    poke<int16_t>(hero_at(OMNI_HERO_VELOCITY_KEYS_ON), 0);
    poke<float>(hero_at(OMNI_HERO_VELOCITY + 8), 0.0f);
    poke<std::uint8_t>(hero_at(OMNI_HERO_CAN_DOUBLE_JUMP), 1);
    say("UYA's jump out of the water");
}

// Whether rac1 already pushes the double jump at UYA's speed: with the pack the game checks in
// slot 3 (hero_integrate_velocity's hero_slot_item_id(3) == 3) and not disabled.
bool rac1_full_push() {
    return peek<int32_t>(hero_at(OMNI_HERO_PACK_STATE)) == G1_PACK_ON && peek<int32_t>(hero_at(OMNI_HERO_PACK_ID)) == G1_ITEM_THRUSTER_PACK
           && peek<int16_t>(hero_at(OMNI_HERO_PACK_DISABLED)) == 0;
}

// UYA's ceiling test for the double jump: a line straight up from 1.0 to 2.7 units over him hits something.
bool ceiling_overhead() {
    const float x = peek<float>(hero_at(OMNI_HERO_POS)), y = peek<float>(hero_at(OMNI_HERO_POS + 4));
    const float z = peek<float>(hero_at(OMNI_HERO_POS_Z));
    const float from[3] = {x, y, z + UYA_CEILING_FROM};
    const float to[3] = {x, y, z + UYA_CEILING_TO};
    openrac_line_hit hit{};
    const int self = game::mod().moby_slot_of(peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)));
    return game::mod().collision_line(from, to, hit, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, self) && hit.hit != 0;
}

bool s_push_pending = false;  // the double jump's push to change after this movement
bool s_push_uya = false;      // ...to UYA's (Jump height: UYA), else rac1's own (cut sooner under a ceiling only)
bool s_push_late = false;     // ...past UYA's window: rac1's push taken away
bool s_push_full = false;     // rac1 pushes with the pack
bool s_push_ceiling = false;  // something over his head (UYA cuts the push sooner)
float s_push_vz = 0.0f;       // his upward speed before it (the hyper-strike's too)
float s_push_d = 0.0f;        // his height above the takeoff

// ======== Momentum (Jump momentum) ========

constexpr float LAND_SPEED_CUT = 0.4f;  // the game's cut of his ground speed from the 2nd landing tick

float s_jump_air_speed = 0.0f;  // the jump's air speed, for the double jump
int s_land_fixed = 0;           // smooth landing calls this tick, for the trace
float s_land_boost = 0.0f;
int s_trace_ticks = 0, s_land_tick = 0;

// The double jump keeps the jump's air speed (air_stick_speed): noted each tick of a jump, and
// raised to each tick of the double jump.
void double_jump_speed(int st) {
    if (!s_cfg.momentum) {
        return;
    }
    if (st == G1_STATE_JUMP || st == G1_STATE_RUN_JUMP) {
        s_jump_air_speed = peek<float>(hero_at(OMNI_HERO_AIR_STICK_SPEED));
    } else if (st == G1_STATE_DOUBLE_JUMP) {
        if (s_jump_air_speed > peek<float>(hero_at(OMNI_HERO_AIR_STICK_SPEED))) {
            poke<float>(hero_at(OMNI_HERO_AIR_STICK_SPEED), s_jump_air_speed);
        }
    } else {
        s_jump_air_speed = 0.0f;
    }
}

// The first landing tick while strafing, before his movement reads it: his ground speed is his speed in the air.
void land_tick(bool strafe_landing) {
    if (!s_cfg.momentum || !strafe_landing) {
        return;
    }
    const float air = flat(peek<float>(hero_at(OMNI_HERO_VELOCITY)), peek<float>(hero_at(OMNI_HERO_VELOCITY + 4)));
    if (air > peek<float>(hero_at(OMNI_HERO_GROUND_SPEED))) {
        poke<float>(hero_at(OMNI_HERO_GROUND_SPEED), air);
        s_land_boost = air;
    }
}

// ======== Wrench (Responsive wrench) ========

bool s_slam_pending = false;  // the hyper-strike's rise and fall to correct after this movement
int s_slam_timer = 0;
float s_slam_ground = 0.0f;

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
    v.square_age = steer::press_age(G1_BUTTON_WRENCH);
    v.cross_age = steer::press_age(G1_BUTTON_JUMP);
    // The game reads both its crouch buttons here.
    v.crouch_held = (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & G1_BUTTONS_CROUCH) != 0;
    v.magnet_ground = peek<int16_t>(hero_at(OMNI_HERO_UNK308));
    v.slip = on_slippery_ground();
    v.wrench_out = wrench_thrown();
    v.open_early = s_cfg.wrench ? 1 : 0;  // the combo's next swing opens a frame sooner (matched by hand against the PS2)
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
void follow_swing_plan(int st, const omni_tick& t) {
    const omni_swing_view view = read_swing(st);
    const omni_swing_plan plan = omni_swing_plan_for(&view, &t);

    if (plan.nudge == OMNI_NUDGE_HOLD) {
        steer::edit_int(hero_at(OMNI_HERO_ANIM_CHANGING), 1, true);
    } else if (plan.nudge == OMNI_NUDGE_FRAME) {
        steer::edit_float(hero_at(OMNI_HERO_ANIM_FRAME), plan.frame, true);
        // Presses the new frame's wider window would pick up, but UYA wouldn't.
        if (plan.hide_square > 0) {
            steer::hide_presses(G1_BUTTON_WRENCH, plan.hide_square);
        }
        if (plan.hide_cross > 0) {
            steer::hide_presses(G1_BUTTON_JUMP, plan.hide_cross);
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
    steer::note(note);
}

// ======== While firing (Responsive weapons) ========

// The double jump's other tests (hero_item_input_and_hud.c), but for the item animation: in a
// jump (7, 9, 0xD, 0xF), firing, still allowed one, 14 ticks into it, and not yet past the top
// (or well off the ground).
bool fire_double_jump_ok(const omni_tick& t) {
    const int st = peek<int32_t>(hero_at(OMNI_HERO_STATE));
    if (st != G1_STATE_JUMP && st != G1_STATE_RUN_JUMP && st != G1_STATE_THRUSTER_HIGH_JUMP && st != G1_STATE_HELI_HIGH_JUMP) {
        return false;
    }
    if (peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM)) == 0 || peek<std::uint8_t>(hero_at(OMNI_HERO_CAN_DOUBLE_JUMP)) == 0) {
        return false;
    }
    if (static_cast<float>(peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER))) <= 14.0f / std::fmax(t.fs, 0.5f)) {
        return false;
    }
    if (peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) != 0
        || (peek<std::uint8_t>(hero_at(OMNI_HERO_ON_SLIP)) != 0 && peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE)) < 0.4f)) {
        return false;
    }
    return peek<int16_t>(hero_at(OMNI_HERO_PAST_APEX)) == 0 || peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE)) > 0.7f;
}

// X pressed in the newest n polls of the press history.
bool x_pressed_within(int n) { return pressed_within(G1_BUTTON_JUMP, n); }

// The game's slowed firing turn (0.003 accel, 0.04 damp, 4.36 rad/s), recognised by its numbers.
bool is_firing_turn(const omni_spring& s, const omni_tick& t) {
    const float ft = t.ft;
    const float fs2 = t.fs2;
    if (!(ft > 0.0f && fs2 > 0.0f)) {
        return false;
    }
    return std::fabs(s.limit / ft - 4.3633232f) < 0.01f && std::fabs(s.damp / fs2 - 0.04f) < 1e-4f
           && std::fabs(s.accel / fs2 - 0.003f) < 1e-5f;
}

// The game's own entry for state changes, its hooks included (hook_entry), for a change the game wouldn't make itself.
hp::Hero_EnterMoveState::fn s_enter_state = nullptr;

// A standing throw gives way to the stick (owner 1.2.213). The game holds him in the standing throw (state
// 0x23) until its animation ends, the stick ignored, and a fire press from standing starts another: tapping
// fire kept him still. Once the bomb has left the hand (G1_STAND_THROW_RELEASE), with the stick pushed and fire
// not pressed in the game's own window, he is put in the idle state before his transitions, which then run him
// off as from standing. Through the game's own entry (hook_entry: every mod's hook on it runs too).
constexpr float kGiveWayStick = 0.3f;  // the stick pushed this far ends the throw

// Double jump while firing: between his state machine and his transitions (hero_update_transitions, where the double
// jump is picked): X pressed in this jump (the game's window, state_timer - 4 polls, 2 to 30) and the double jump
// refused only because he is firing: the firing flag (item_anim_active) is hidden for those transitions alone and put
// back before his items update, so the gun never sees it. (1.28.7 called the game's enter-state from outside its hook
// instead: that crashed the game.) The fire button is hidden with it: the item input runs first in those transitions
// (process_hero_equipped_item_input) and, seeing the gun idle with fire held, starts its animation again
// (start_equipped_item_animation: the gun jerked to its start and the double jump was still refused, 1.28.8).
bool s_anim_hidden = false;
std::uint8_t s_anim_saved = 0;
std::uint32_t s_fire_held_hidden = 0, s_fire_pressed_hidden = 0;

}  // namespace

void set(const Config& config) {
    s_cfg = config;
}

const Config& config() {
    return s_cfg;
}

bool movement_on() {
    return s_cfg.momentum || s_cfg.jumps || s_cfg.wrench || s_cfg.stick_push || s_cfg.air_steer || s_cfg.takeoff
           || s_cfg.jump_ceiling || s_cfg.push_time || s_cfg.water_jump || s_cfg.long_jump_steer > 0.0f;
}

void reset() {
    s_jump_air_speed = 0.0f;
    s_push_pending = false;
    s_slam_pending = false;
    s_land_fixed = 0;
    s_land_boost = 0.0f;
    s_trace_ticks = s_land_tick = 0;
    s_flags = omni_run_memory{};
    s_k = 1.0f;
    s_idle_clamp = false;
}

void connect(openrac::Mod& mod) {
    s_enter_state = nullptr;
    if (mod.has_hook_entry() && mod.api().hook_entry != nullptr) {
        s_enter_state = mod.hook_entry<hp::Hero_EnterMoveState>();
    }
    if (s_cfg.throw_gives_way && s_enter_state == nullptr) {
        mod.warn("A standing throw giving way to the stick needs a newer OpenRAC (hook entries): it stays off.");
    }
    if (s_cfg.water_jump && s_enter_state == nullptr) {
        mod.warn("The double jump out of the water needs a newer OpenRAC (hook entries): it stays off.");
    }
    if ((s_cfg.long_jump_strike || s_cfg.high_jump_strike) && s_enter_state == nullptr) {
        mod.warn("The hyper-strike out of a long jump or high jump needs a newer OpenRAC (hook entries): it stays off.");
    }
}

namespace {
// The packs' long jumps (move/wrench.h's table: the Heli-Pack's, the Thruster-Pack's) steered a little by the stick: up
// to the limit (long_jump_steer, 30 degrees) to either side of the way he left the ground (1.2.576; back in 1.2.705 at
// the owner's word: "you can only steer it slightly"). The game turns him toward the stick on the take-off ticks only,
// then holds: the Heli-Pack's his velocity, the Thruster-Pack's his facing. So he and his velocity are turned together
// before the game's own movement. The camera doesn't steer (owner, 1.2.705; it turned the take-off way 1.2.637-1.2.698):
// the take-off way stays where it was. The stick is read against the camera, so with it held, turning the camera
// moves where it asks, inside the limit.
float s_long_kept = 1.0f;             // the share of the jump's speed the brake has left it
float s_long_way = 0.0f;              // the way he took off
omni_long_jump_stick s_long_stick{};  // where the stick asked him to be
float s_long_rate = 0.0f;             // how fast he turns off it now, radians a second
bool s_long_flies = false;            // he has left the ground (until then the game turns him to the stick)

// The stick pulled back slows a pack's long jump (long_jump_brake; owner, 1.2.709: "not cancel the long jump, but slow
// down ... past the maximum degree of steering. The closer [the stick] is to straight back, it should slow it down").
// From `brake_within` of straight back (against the way he flies now) the brake grows evenly to its most with the stick
// straight back, by how far the stick is pushed (move/air.h omni_long_jump_back). His speed over the ground falls by a share a second, never under kBrakeLeast of the jump's own,
// so the jump carries on. His velocity and his ground speed both (the Heli-Pack's jump holds the first;
// whichever the Thruster-Pack's is made from).
constexpr float kBrakeMost = 5.0f;    // the slider at 100, the stick straight back: this share of his speed a second
constexpr float kBrakeLeast = 0.2f;   // never slower than this share of the jump's own speed
constexpr float kBrakePush = 0.2f;    // a push under this isn't one

// `brake`: the share of the stick that is a pull back, times its push (long_jump_steer).
void long_jump_brakes(float brake, float dt) {
    if (s_cfg.long_jump_brake <= 0.0f || brake <= 0.0f) {
        return;
    }
    // One share of the jump's speed kept, the same rule for both packs (1.2.714): it only falls, to kBrakeLeast. Each
    // tick everything the game makes his speed from is scaled by the fall: his velocity (the Heli-Pack's jump holds
    // it), his ground speed, and the long jump's own speed (hero +0x3F4: the Thruster-Pack's jump drives his ground
    // speed back up to it at 44 a second squared, which undid 1.2.709's brake there).
    const float kept = std::fmax(kBrakeLeast, s_long_kept * (1.0f - kBrakeMost * s_cfg.long_jump_brake * brake * dt));
    const float keep = kept / s_long_kept;
    s_long_kept = kept;
    if (keep >= 1.0f) {
        return;
    }
    const std::uint32_t speeds[] = {OMNI_HERO_VELOCITY, OMNI_HERO_VELOCITY + 4u, OMNI_HERO_GROUND_SPEED, OMNI_HERO_LONG_JUMP_SPEED};
    for (const std::uint32_t at : speeds) {
        poke<float>(hero_at(at), peek<float>(hero_at(at)) * keep);
    }
}

void long_jump_steer(int st, bool first, const omni_tick& t) {
    const float limit = s_cfg.long_jump_steer;
    if (limit <= 0.0f || omni_long_jump_for(st) == nullptr || !normal_ground() || first
        || peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) < peek<int32_t>(hero_at(OMNI_HERO_TAKEOFF_FRAME))) {
        s_long_flies = false;
        return;
    }
    const float facing = peek<float>(hero_at(OMNI_HERO_FACING));
    if (!s_long_flies) {
        s_long_flies = true;
        s_long_way = facing;
        s_long_rate = 0.0f;
        s_long_stick = {};
        s_long_kept = 1.0f;
    }
    if (peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) != 0) {
        return;  // landing: the game's own
    }
    const float view = peek<float>(game::level_at(game::disc().camera_yaw));
    const float off = omni_wrap_angle(facing - s_long_way);
    const float stick_way = peek<float>(hero_at(OMNI_HERO_MOVE_YAW));
    const float pushed = peek<float>(hero_at(OMNI_HERO_STICK));
    // The stick is split once (1.2.715, owner: pulled back "it shouldn't veer off to the side as well ... it should
    // just slow down ... a way which is really tidy to have this all coexist"): its share that is a pull back, against
    // the way he flies now, brakes; the rest of its push steers.
    const float back = pushed > kBrakePush ? omni_long_jump_back(omni_wrap_angle(stick_way - facing), s_cfg.long_jump_brake_within) : 0.0f;
    long_jump_brakes(back * std::fmin(pushed, 1.0f), t.ft);
    const float push = pushed * (1.0f - back);
    const float asks = omni_long_jump_asks(&s_long_stick, omni_wrap_angle(view - s_long_way), omni_wrap_angle(stick_way - view), pushed);
    s_long_rate = omni_long_jump_turn(s_long_rate, off, asks, push, limit, t.ft);
    const float turn = omni_long_jump_stiffens(s_long_rate, off, limit, s_cfg.long_jump_stiff) * t.ft;
    if (turn == 0.0f) {
        return;
    }
    poke<float>(hero_at(OMNI_HERO_FACING), omni_wrap_angle(facing + turn));
    const float vx = peek<float>(hero_at(OMNI_HERO_VELOCITY)), vy = peek<float>(hero_at(OMNI_HERO_VELOCITY + 4));
    const float c = std::cos(turn), s = std::sin(turn);
    poke<float>(hero_at(OMNI_HERO_VELOCITY), vx * c - vy * s);
    poke<float>(hero_at(OMNI_HERO_VELOCITY + 4), vx * s + vy * c);
}
}  // namespace

void before_movement(int st, bool on, bool first, bool strafe_landing, const omni_tick& t) {
    s_push_pending = false;
    s_slam_pending = false;
    if (!on) {
        return;
    }
    stick_push();
    double_jump_speed(st);
    land_tick(strafe_landing);
    jump_entry(st, first, t);
    water_jump_entry(st, first, t);
    long_jump_steer(st, first, t);
    s_air_steer_on = s_cfg.air_steer && air_steer_state(st) && normal_ground();

    // The double jump's push, in rac1's window: his speed before rac1's push, his height above the takeoff, and
    // what the push should be instead (uya.h): UYA's (Jump height: UYA) or rac1's, with the pack or without, cut sooner
    // under a ceiling, over past UYA's window (as long on every disc) (Responsive movement).
    const bool push_uya = uya_jumps_now();
    if (st == G1_STATE_DOUBLE_JUMP && (push_uya || s_cfg.jump_ceiling || s_cfg.push_time) && normal_ground()) {
        const int32_t timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
        if (timer < omni_g1_ticks(G1_DOUBLE_JUMP_PUSH_TICKS, &t)) {
            s_push_pending = true;
            s_push_uya = push_uya;
            s_push_late = (push_uya || s_cfg.push_time) && timer >= omni_g2_ticks(UYA_DOUBLE_JUMP_PUSH_TICKS, &t);
            s_push_full = rac1_full_push();
            s_push_ceiling = s_cfg.jump_ceiling && !s_push_late && ceiling_overhead();
            s_push_vz = peek<float>(hero_at(OMNI_HERO_VELOCITY + 8));
            s_push_d = peek<float>(hero_at(OMNI_HERO_POS_Z)) - peek<float>(hero_at(OMNI_HERO_TAKEOFF_Z));
        }
    }

    // The hyper-strike: its speed and tick now, for Up Your Arsenal's tick counts.
    if (s_cfg.wrench && st == G1_STATE_WRENCH_SLAM && normal_ground()) {
        s_slam_pending = true;
        s_push_vz = peek<float>(hero_at(OMNI_HERO_VELOCITY + 8));
        s_slam_timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
        s_slam_ground = peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE));
    }
}

// UYA's time to jump after running off an edge (uya.h): rac1's run transitions read his ticks off the ground; past
// rac1's last jumping tick, while UYA would still let him jump and not yet fall, they read that tick.
void edge_jump(int st, const omni_tick& t) {
    if (!s_cfg.edge_jump || st != G1_STATE_RUN || !normal_ground()) {
        return;
    }
    const int air = peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES));
    const int shown = uya_edge_air_ticks(air, peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE)), &t);
    if (shown != air) {
        steer::edit_short(hero_at(OMNI_HERO_AIR_FRAMES), static_cast<std::int16_t>(shown), true);
        steer::note(" edge-jump");
    }
}

void after_movement(const omni_tick& t) {
    s_air_steer_on = false;

    if (s_push_pending && peek<int32_t>(hero_at(OMNI_HERO_STATE)) == G1_STATE_DOUBLE_JUMP) {
        const float extra = omni_double_jump_change(s_push_vz, s_push_d, s_push_full ? 1 : 0, s_push_uya ? 1 : 0,
                                                    s_push_ceiling ? 1 : 0, s_push_late ? 1 : 0, &t);
        if (extra != 0.0f) {
            poke<float>(hero_at(OMNI_HERO_VELOCITY + 8), peek<float>(hero_at(OMNI_HERO_VELOCITY + 8)) + extra);
        }
    }
    s_push_pending = false;

    if (s_slam_pending && peek<int32_t>(hero_at(OMNI_HERO_STATE)) == G1_STATE_WRENCH_SLAM) {
        const float extra = uya_slam_extra(s_push_vz, s_slam_timer, s_slam_ground, &t);
        if (extra != 0.0f) {
            poke<float>(hero_at(OMNI_HERO_VELOCITY + 8), peek<float>(hero_at(OMNI_HERO_VELOCITY + 8)) + extra);
        }
    }
    s_slam_pending = false;
}

// UYA CHANGE (setting uya_air_steer): in the air with the stick near let go, rac1 steers his speed
// at 2 u/s^2 (hero_move_impulse.c); UYA at 0.0032 per PAL frame^2 = 8 u/s^2 (L01_004EF3A8.c). The
// pushed rate (20 u/s^2) is the same in both. Hook: rac1.player.steer_planar_velocity.
float air_steer_step(float step, const omni_tick& t) {
    const float ft2 = t.ft * t.ft;
    if (s_air_steer_on && ft2 > 0.0f && std::fabs(step - ft2 * 2.0f) < ft2 * 0.01f) {
        step = ft2 * 8.0f;
    }
    return step;
}

bool landing_jump(int st) {
    return st == G1_STATE_JUMP || st == G1_STATE_RUN_JUMP || st == G1_STATE_THRUSTER_HIGH_JUMP || st == G1_STATE_DOUBLE_JUMP
           || st == G1_STATE_HELI_HIGH_JUMP;
}

void landing_keeps_speed() {
    // Up Your Arsenal lands him at the cut speed, as both games; with momentum kept at his whole ground speed (the
    // game puts its cut speed back itself after the call).
    if (!s_cfg.momentum) {
        return;
    }
    if (peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) > 1) {
        poke<float>(hero_at(OMNI_HERO_GROUND_SPEED), peek<float>(hero_at(OMNI_HERO_GROUND_SPEED)) / LAND_SPEED_CUT);
    }
    ++s_land_fixed;
}

void trace_landing(bool strafe_held, const omni_tick& t) {
    if (s_cfg.trace) {
        const int st = peek<int32_t>(hero_at(OMNI_HERO_STATE));
        const int rail = peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND));
        if (rail != 0 && landing_jump(st) && s_trace_ticks == 0) {
            s_trace_ticks = 30;
            s_land_tick = 0;
        }
        if (s_trace_ticks > 0) {
            --s_trace_ticks;
            ++s_land_tick;
            const float ft = t.ft;
            const float vx = peek<float>(hero_at(OMNI_HERO_VELOCITY)), vy = peek<float>(hero_at(OMNI_HERO_VELOCITY + 4));
            char line[320];
            std::snprintf(
                line, sizeof line,
                "land t%02d state %#x prev %#x rail %d strafe %d | ground %.2f flat %.2f target %.2f | "
                "move %4.0f face %4.0f stick %4.0f (%.2f) | fixed %d boost %.2f",
                s_land_tick, st, peek<int32_t>(hero_at(OMNI_HERO_PREV_STATE)), rail, strafe_held ? 1 : 0,
                peek<float>(hero_at(OMNI_HERO_GROUND_SPEED)) / ft, peek<float>(hero_at(OMNI_HERO_FLAT_SPEED)) / ft,
                peek<float>(hero_at(OMNI_HERO_TARGET_SPEED)) / ft, std::atan2(vy, vx) * OMNI_DEG_PER_RAD,
                peek<float>(hero_at(OMNI_HERO_FACING)) * OMNI_DEG_PER_RAD, peek<float>(hero_at(OMNI_HERO_MOVE_YAW)) * OMNI_DEG_PER_RAD,
                peek<float>(hero_at(OMNI_HERO_STICK)), s_land_fixed, s_land_boost / ft
            );
            game::mod().info(line);
        }
    }
    s_land_fixed = 0;
    s_land_boost = 0.0f;
}

// Double jump while firing: in a jump, rac1 takes X for the double jump only with no item
// animation running (hero_item_input_and_hud.c: item_anim_active == 0); holding fire (the
// Blaster's repeat) it falls through to the next choice, the heli's glide (state 8, asked only
// with X held and over 0.6 above the ground). Asked for that glide while firing, where the
// double jump's other tests pass, he double jumps instead. The firing itself is left alone.
bool double_jump_instead(int32_t asked, const omni_tick& t) {
    return s_cfg.fire_double_jump && asked == G1_STATE_PACK_GLIDE && fire_double_jump_ok(t);
}

// Landing from a jump with the stick let go, rac1 skids (STOP, animation 5) when he lands
// faster than 3 u/s (update_hero_locomotion_state); with momentum kept he always does. He
// stands instead, his slide cut to 1.5 u/s as when he stops running.
bool stands_on_landing(int32_t asked) {
    return s_cfg.momentum && asked == G1_STATE_STOP && landing_jump(peek<int32_t>(hero_at(OMNI_HERO_STATE)))
           && peek<float>(hero_at(OMNI_HERO_STICK)) <= 0.3f;
}

namespace {
// His slide capped at `cut` (a tick's): his momentum and his ground speed.
void cap_slide(float cut) {
    float m[3], len = 0.0f;
    for (int i = 0; i < 3; ++i) {
        m[i] = peek<float>(hero_at(OMNI_HERO_MOMENTUM + 4 * i));
        len += m[i] * m[i];
    }
    len = std::sqrt(len);
    if (len > cut) {
        for (int i = 0; i < 3; ++i) {
            poke<float>(hero_at(OMNI_HERO_MOMENTUM + 4 * i), m[i] * cut / len);
        }
    }
    if (peek<float>(hero_at(OMNI_HERO_GROUND_SPEED)) > cut) {
        poke<float>(hero_at(OMNI_HERO_GROUND_SPEED), cut);
    }
}
}  // namespace

void cut_landing_slide(const omni_tick& t) {
    cap_slide(1.5f * t.ft);
    say("landing: no skid, standing");
}

// ======== Crouching (Responsive movement: UYA's crouch) ========
// The game's crouch has UYA's rules (L00 0x22CC34, 0x229E30: let go past scale_ticks(11), stands; a pack jump past
// scale_ticks(6); the same pack tests); UYA's is quicker in three ways, all here: the speed carried in (below), its
// braking (game.cpp on_approach_speed, run.h omni_brake_factor), its waits on PAL (below), the throw's ways out
// (guide_wrench).

void enter_crouch(const omni_tick& t) {
    if (!s_cfg.crouch_entry || peek<int32_t>(hero_at(OMNI_HERO_STATE)) != G1_STATE_CROUCH || !normal_ground()) {
        return;
    }
    cap_slide(G2_CROUCH_SPEED_CAP * t.ft);
}

int32_t throw_instead(int32_t asked) {
    if (!s_cfg.throw_start) {
        return asked;
    }
    const bool held = (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & G1_BUTTONS_CROUCH) != 0;
    const bool instead = omni_uya_throw_instead(asked, peek<int32_t>(hero_at(OMNI_HERO_STATE)),
                                                peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)), held ? 1 : 0,
                                                peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES)),
                                                peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)), wrench_thrown() ? 1 : 0);
    if (!instead) {
        return asked;
    }
    say("UYA's crouch: the throw, not a swing");
    return G1_STATE_CROUCH_SWING;
}

// The game starts the throw's animation with a blend of n of its ticks (the hero's animation rate 1 / n); UYA's lasts
// its own 60ths of a second.
void throw_started(int32_t asked, const omni_tick& t) {
    if (!s_cfg.throw_start || asked != G1_STATE_CROUCH_SWING
        || peek<int32_t>(hero_at(OMNI_HERO_STATE)) != G1_STATE_CROUCH_SWING) {
        return;
    }
    const gaddr rate_at = hero_at(OMNI_HERO_ANIM_RATE);
    const float rate = peek<float>(rate_at);
    if (!(rate > 0.0f && rate <= 1.0f && t.ft > 0.0f)) {
        return;
    }
    const int frames = omni_uya_throw_blend(static_cast<int>(std::lround(1.0f / rate)), &t);
    if (frames <= 0) {
        return;
    }
    const float uya = std::fmin(1.0f, 60.0f * t.ft / static_cast<float>(frames));
    if (uya != rate) {
        poke<float>(rate_at, uya);
        char line[96];
        std::snprintf(line, sizeof line, "UYA's crouch: the throw blends in over %d frames (rate %.3f, was %.3f)", frames,
                      static_cast<double>(uya), static_cast<double>(rate));
        say(line);
    }
}

// The game counts the crouch's waits in scale_ticks (1.2 times the ticks on PAL, each 1.2 times as long at 50 a
// second); UYA's last as long on every disc. For its transitions he is shown the time he has crouched in the game's
// stretched ticks (put back next tick; left if the state changes).
void crouch_waits(int st, const omni_tick& t) {
    if (!s_cfg.crouch_waits || st != G1_STATE_CROUCH || !normal_ground()) {
        return;
    }
    const float stretch = t.fs * 60.0f * t.ft;  // 1 at 60 a second; 1.44 on PAL at 50
    if (stretch <= 1.001f) {
        return;
    }
    const int32_t timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
    const int32_t shown = static_cast<int32_t>(static_cast<float>(timer) * stretch);
    if (shown != timer) {
        steer::edit_int(hero_at(OMNI_HERO_STATE_TIMER), shown);
        steer::note(" crouch-time");
    }
}

void throw_gives_way() {
    if (!s_cfg.throw_gives_way || s_enter_state == nullptr
        || peek<int32_t>(hero_at(OMNI_HERO_STATE)) != G1_STATE_STANDING_GLOVE_THROW
        || peek<float>(hero_at(OMNI_HERO_ANIM_FRAME)) < G1_STAND_THROW_RELEASE
        || peek<float>(hero_at(OMNI_HERO_STICK)) < kGiveWayStick
        || pressed_within(peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MASK)), G1_ITEM_FIRE_POLLS)) {
        return;
    }
    s_enter_state(G1_STATE_IDLE, 1);
    say("standing throw ends: the stick moves him");
}

void water_jump_moves(const omni_tick& t) {
    if (!s_cfg.water_jump || s_enter_state == nullptr || peek<int32_t>(hero_at(OMNI_HERO_STATE)) != G1_STATE_WATER_JUMP
        || !normal_ground()) {
        return;
    }
    uya_air_view v{};
    v.timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
    if (!x_pressed_within(uya_air_press_polls(v.timer))) {
        return;
    }
    v.landed = peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) != 0;
    v.item_busy = peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM)) != 0;
    v.slip = on_slippery_ground();
    v.double_allowed = peek<std::uint8_t>(hero_at(OMNI_HERO_CAN_DOUBLE_JUMP)) != 0;
    v.past_apex = peek<int16_t>(hero_at(OMNI_HERO_PAST_APEX)) != 0;
    v.ground = peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE));
    v.vz = peek<float>(hero_at(OMNI_HERO_VELOCITY + 8));
    v.heli = heli_unlocked() && peek<int32_t>(hero_at(OMNI_HERO_PACK_ID)) != G1_ITEM_HYDRO_PACK
             && peek<int16_t>(hero_at(OMNI_HERO_PACK_DISABLED)) == 0;
    v.held = (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & G1_BUTTON_JUMP) != 0;
    v.glide_min = peek<int16_t>(hero_at(OMNI_HERO_GLIDE_MIN_FRAMES));
    const int move = uya_air_move(&v, &t);
    if (move < 0) {
        return;
    }
    s_enter_state(move, 1);
    say(move == G1_STATE_DOUBLE_JUMP ? "double jump out of the water" : "glide out of the water");
}

void long_jump_strike(const omni_tick& t) {
    const int st = peek<int32_t>(hero_at(OMNI_HERO_STATE));
    const omni_long_jump* jump = omni_long_jump_for(st);
    if (jump == nullptr || !(jump->high ? s_cfg.high_jump_strike : s_cfg.long_jump_strike) || s_enter_state == nullptr
        || !normal_ground()) {
        return;
    }
    omni_strike_view v{};
    v.state = st;
    v.timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
    v.square_age = steer::press_age(G1_BUTTON_WRENCH);  // (hidden from here on while Strafe or Ready is held: a throw)
    v.wrench = wrench_ready() && !wrench_thrown();
    v.locked = peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_USE_LOCKED)) != 0;
    v.landed = peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) != 0;
    v.rail = peek<int32_t>(hero_at(OMNI_HERO_GRAB_RAIL)) != 0;
    v.past_apex = peek<int16_t>(hero_at(OMNI_HERO_PAST_APEX)) != 0;
    v.ground = peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE));
    if (!omni_long_jump_strikes(&v, &t)) {
        return;
    }
    s_enter_state(G1_STATE_WRENCH_SLAM, 1);
    say(jump->high ? "hyper-strike out of the high jump" : "hyper-strike out of the long jump");
}

void hide_firing_for_double_jump(const omni_tick& t) {
    if (!s_cfg.fire_double_jump || s_anim_hidden || !fire_double_jump_ok(t)) {
        return;
    }
    const int n = uya_air_press_polls(peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)));
    if (!x_pressed_within(n)) {
        return;
    }
    s_anim_saved = peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM));
    poke<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM), 0);
    const std::uint32_t mask = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MASK));
    const std::uint32_t held = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD));
    const std::uint32_t pressed = peek<std::uint32_t>(pad_at(OMNI_PAD_PRESSED));
    s_fire_held_hidden = held & mask;
    s_fire_pressed_hidden = pressed & mask;
    poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), held & ~mask);
    poke<std::uint32_t>(pad_at(OMNI_PAD_PRESSED), pressed & ~mask);
    s_anim_hidden = true;
}

void restore_firing() {
    if (!s_anim_hidden) {
        return;
    }
    s_anim_hidden = false;
    poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) | s_fire_held_hidden);
    poke<std::uint32_t>(pad_at(OMNI_PAD_PRESSED), peek<std::uint32_t>(pad_at(OMNI_PAD_PRESSED)) | s_fire_pressed_hidden);
    s_fire_held_hidden = s_fire_pressed_hidden = 0;
    if (peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM)) == 0) {
        poke<std::uint8_t>(hero_at(OMNI_HERO_ITEM_ANIM), s_anim_saved);
    }
    if (peek<int32_t>(hero_at(OMNI_HERO_STATE)) == G1_STATE_DOUBLE_JUMP) {
        say("double jump while firing (X)");
    }
}

// ======== Running (Responsive movement) ========

const omni_run_memory& run_memory() {
    return s_flags;
}

float run_share() {
    return s_k;
}

void begin_motion() {
    s_k = 1.0f;
}

void run_forget() {
    s_flags = omni_run_memory{0, 0};
}

void run_remember(const omni_run_view& v, const omni_tick& t) {
    omni_run_remember(&s_flags, &v, &t);
    poke<int16_t>(hero_at(OMNI_HERO_TURNAROUND), static_cast<int16_t>(s_flags.turning_round));
}

omni_spring run_turn(const omni_run_view& v, const omni_tick& t) {
    // UYA's run turn; its share k is taken from the heading error before the turn.
    omni_spring uya_turn = omni_run_spring(&v, &s_flags, &t);
    s_k = omni_run_share(&v, &s_flags);
    // Tighter turns (run_turn_tightness; owner, 1.2.712: "if I spin the stick faster, I want him to make tighter
    // turns"): the spring pulls harder toward the stick's way and may turn faster, its damping kept. Walking, running
    // and turning round; not while a weapon fires (its slower turn is a rule of its own).
    if (!v.firing) {
        uya_turn.accel *= s_cfg.turn_tight;
        uya_turn.limit *= s_cfg.turn_tight;
    }
    return uya_turn;
}

// His slowest walk (move_slowest_walk; owner, 1.2.708: "make the gradual transition smoother ... better reflects the
// position of the stick", the stick's place where he starts moving kept). UYA's run speed is top speed x push, and no
// speed under a push of G2_STICK_RELEASE: so he starts at a fifth of his top speed, a step. Here the speed at that push
// is `walk_start` of the top and grows in a straight line to the top at a full push; this is the share of UYA's speed
// that makes it so (1 with the slider at UYA's fifth). Only the speed: every rule that asks the stick reads it as ever.
float walk_start_share(float stick) {
    const float start = s_cfg.walk_start;
    if (start >= G2_STICK_RELEASE || stick < G2_STICK_RELEASE) {
        return 1.0f;
    }
    const float along = std::fmin(1.0f, (stick - G2_STICK_RELEASE) / (1.0f - G2_STICK_RELEASE));
    return (start + (1.0f - start) * along) / stick;
}

omni_speed_step run_speed(omni_run_view v, bool strafing, float down, const omni_tick& t) {
    // If something else (another mod) scaled the game's braking, scale UYA's numbers the same way.
    const float game_brake = omni_rac1_run_brake(peek<int16_t>(hero_at(OMNI_HERO_TURNAROUND)) != 0, &t);
    float scale = 1.0f;
    if (game_brake > 0.0f) {
        scale = down / game_brake;
    }
    if (!(std::isfinite(scale) && scale >= 0.0f)) {
        scale = 1.0f;
    }
    float share = s_k;
    if (strafing) {
        // Strafing, UYA uses no heading error and the full share.
        v.heading_error = 0.0f;
        share = 1.0f;
    }
    omni_speed_step step = omni_run_speed(&v, &s_flags, share, &t);
    step.target = step.target * scale * walk_start_share(v.stick);
    step.up = step.up * scale;
    step.down = step.down * scale;
    return step;
}

float run_way() {
    // UYA's run: along the move yaw while slow and turned away from the stick, else along his facing.
    return s_flags.along ? peek<float>(hero_at(OMNI_HERO_MOVE_YAW)) : 99999.0f;
}

bool plain_jump(float stick, bool strafing) {
    // UYA does the plain jump while strafing or under 0.85 stick; a target speed of 0 keeps
    // the game from choosing its running jump.
    if (!(s_cfg.running || strafing) || omni_running_jump(stick, strafing)) {
        return false;
    }
    steer::edit_float(hero_at(OMNI_HERO_TARGET_SPEED), 0.0f);
    steer::note(" plain-jump");
    return true;
}

bool run_stop(float stick, bool strafing, float facing_gap, const omni_tick& t) {
    if (!s_cfg.running) {
        return false;
    }
    // Where UYA stops running, stop straight away - no skid: a speed under the skid test and
    // a timer past the game's minimum run time.
    if (omni_run_should_stop(stick, strafing, facing_gap)) {
        hide_skid_speed(t);
        const int min_run = omni_g1_ticks(G1_EXIT_IDLE_TICKS, &t);
        if (peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) <= min_run) {
            steer::edit_int(hero_at(OMNI_HERO_STATE_TIMER), min_run + 1);
        }
        s_idle_clamp = true;
        steer::note(" exit");
        return true;
    }
    // Strafing, stick released, still turning to the camera: UYA keeps running; don't skid.
    if (strafing && stick < G2_EXIT_STICK) {
        hide_skid_speed(t);
        steer::note(" no-skid");
        return true;
    }
    return false;
}

void after_stop(const omni_tick& t) {
    if (s_idle_clamp) {
        s_idle_clamp = false;
        cap_speed_after_stop(t);
    }
}

void run_animation_rate(bool playing) {
    // UYA plays the run animation at its own rate for his speed.
    const int st = game::state();
    const bool applies = s_cfg.running && playing && game::running_state(st)
                         && peek<int32_t>(hero_at(OMNI_HERO_STEP)) == 1
                         && peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) == 0;
    if (!applies) {
        return;
    }
    const gaddr rate = hero_at(OMNI_HERO_ANIM_SPEED);
    poke<float>(rate, uya_run_anim_speed(peek<float>(rate), peek<float>(hero_at(OMNI_HERO_GROUND_SPEED))));
}

// ======== Air (Responsive movement) ========

void jump_air_speed(int st, bool new_state, const omni_tick& t) {
    if (s_cfg.air && new_state && omni_jump_state(st)) {
        const gaddr air = hero_at(OMNI_HERO_AIR_STICK_SPEED);
        poke<float>(air, omni_air_speed(st, peek<float>(air), &t));
    }
}

// ======== Momentum (Jump momentum) ========

// A jump pressed on the very tick he touches down starts again from the jump (the owner's 1.2.348 log: state
// 7 stays 7), and its take-off moves him at his ground speed (+0x194), which runs down to 0 in the air and is
// only put back the tick after landing: the hop's speed went to 0. So before take-off his ground speed is at
// least his flat speed (a jump from the run or from standing has them equal already). As land_tick, which does
// the same on an ordinary landing's first tick.
void hop_keeps_speed() {
    if (!s_cfg.momentum) {
        return;
    }
    const float vx = peek<float>(hero_at(OMNI_HERO_VELOCITY));
    const float vy = peek<float>(hero_at(OMNI_HERO_VELOCITY + 4));
    const float flat_speed = std::sqrt(vx * vx + vy * vy);
    const gaddr ground = hero_at(OMNI_HERO_GROUND_SPEED);
    if (std::isfinite(flat_speed) && flat_speed > peek<float>(ground)) {
        poke<float>(ground, flat_speed);
        steer::note(" hop-keeps-speed");
    }
}

// ======== Wrench (Responsive wrench) ========

bool guide_wrench(int st, const omni_tick& t) {
    if (!wrench_ready()) {
        return false;
    }

    const int square_age = steer::press_age(G1_BUTTON_WRENCH);
    const omni_square_view sv = read_square_view(st);
    const omni_square_windows windows = omni_square_windows_for(&sv, &t);
    const bool standing_or_running = sv.control_mode < 2;
    const bool game_takes_square = standing_or_running && omni_press_within(square_age, windows.rac1);

    // The throw's ways out are UYA's crouch's (Responsive movement), the combo's UYA's wrench's (Responsive wrench).
    const bool uya_throw = s_cfg.throw_exits && st == G1_STATE_CROUCH_SWING;
    if (!s_cfg.wrench && !uya_throw) {
        return game_takes_square;
    }

    // With the wrench out UYA ignores Square, where the game would slam or crouch-throw.
    const bool out = wrench_thrown();
    if (s_cfg.wrench && out) {
        const int late = omni_g1_ticks(G1_WRENCH_AIR_LATE_WINDOW, &t);
        if (omni_press_within(square_age, late)) {
            steer::hide_presses(G1_BUTTON_WRENCH, late);
            steer::note(" wrench-out");
        }
    }

    if (uya_throw || (s_cfg.wrench && st == G1_STATE_WRENCH_COMBO)) {
        follow_swing_plan(st, t);
        return false;
    }
    if (!s_cfg.wrench) {
        return game_takes_square;
    }
    if (out || st == G1_STATE_CROUCH_SWING) {
        return false;
    }

    // UYA still remembers this Square; the game has forgotten it, so press it again in the newest poll.
    if (omni_square_buffered(windows, square_age)) {
        steer::add_press(game::ring_slot(1), G1_BUTTON_WRENCH);
        steer::note(" square-buffer");
        return standing_or_running;
    }
    return game_takes_square;
}

bool wrench_turn(int st, omni_spring& s, const omni_tick& t) {
    // Swinging, slamming or throwing: UYA's lock-on spring.
    const bool wrench_state = st == G1_STATE_WRENCH_COMBO || st == G1_STATE_WRENCH_SLAM || st == G1_STATE_CROUCH_SWING;
    if (!s_cfg.wrench || !wrench_state) {
        return false;
    }
    omni_spring uya{};
    if (omni_wrench_lockon_turn(st, s, &t, &uya)) {
        s = uya;
    }
    return true;
}

bool slam_drives(int st, bool on_ice, float& drive, const omni_tick& t) {
    if (!s_cfg.wrench || st != G1_STATE_WRENCH_SLAM || on_ice) {
        return false;
    }
    const bool drives = omni_slam_drives(peek<float>(hero_at(OMNI_HERO_GROUND_DISTANCE)),
                                         peek<std::uint32_t>(hero_at(OMNI_HERO_MELEE_TARGET)) != 0,
                                         peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)), &t);
    if (!drives) {
        return false;
    }
    drive = omni_slam_drive_speed(&t);
    return true;
}

// ======== The combo carries on (Responsive wrench) ========
// The game's swing entry (L00 0x22682C) continues the combo, (record +1) % 3, only when the previous control mode is
// an attack's and the hero's animation frame is under the last swing's record limit: straight from a swing. UYA also
// continues when the swing was the state before last and the state since has lasted under 27 frames. For that, the
// entry is shown the attack's mode (copied into the previous mode) and frame 0; the real previous mode is put back
// after it, or both if the game refused the swing.
struct Carry {
    bool on = false;
    std::int32_t mode = 0;
    float frame = 0.0f;
};
Carry s_carry;

void carry_on_before(int32_t asked, const omni_tick& t) {
    s_carry.on = false;
    if (!s_cfg.wrench
        || !omni_uya_combo_carries_on(asked, peek<int32_t>(hero_at(OMNI_HERO_STATE)),
                                      peek<int32_t>(hero_at(OMNI_HERO_PREV_STATE)),
                                      peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)), &t)) {
        return;
    }
    s_carry.on = true;
    s_carry.mode = peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE));
    s_carry.frame = peek<float>(hero_at(OMNI_HERO_ANIM_FRAME));
    poke<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE), G1_MODE_ATTACK);
    poke<float>(hero_at(OMNI_HERO_ANIM_FRAME), 0.0f);
}

void carry_on_after() {
    if (!s_carry.on) {
        return;
    }
    s_carry.on = false;
    if (peek<int32_t>(hero_at(OMNI_HERO_STATE)) == G1_STATE_WRENCH_COMBO) {
        if (peek<int32_t>(hero_at(OMNI_HERO_PREV_MODE)) == G1_MODE_ATTACK) {
            poke<int32_t>(hero_at(OMNI_HERO_PREV_MODE), s_carry.mode);
        }
        char line[80];
        std::snprintf(line, sizeof line, "Responsive wrench: the combo carries on (swing %d)",
                      peek<int32_t>(hero_at(OMNI_HERO_ATTACK_RECORD)) + 1);
        say(line);
        return;
    }
    if (peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)) == G1_MODE_ATTACK) {
        poke<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE), s_carry.mode);
    }
    if (peek<float>(hero_at(OMNI_HERO_ANIM_FRAME)) == 0.0f) {
        poke<float>(hero_at(OMNI_HERO_ANIM_FRAME), s_carry.frame);
    }
}

// ======== While firing (Responsive weapons) ========

bool firing_turn(omni_spring& s, bool strafing, const omni_tick& t) {
    // Firing turns at the normal running rate, not the slowed one (0.019 x k accel, 0.1 damp, 9.95 x k rad/s with
    // k = (stick + 1) / 2).
    if (!s_cfg.firing_turn || strafing || !is_firing_turn(s, t)) {
        return false;
    }
    const float k = (peek<float>(hero_at(OMNI_HERO_STICK)) + 1.0f) * 0.5f;
    // (Multiplied in this order on purpose: float results depend on it.)
    s.accel = t.fs2 * 0.019f * k;
    s.damp = t.fs2 * 0.1f;
    s.limit = t.ft * 9.948377f * k;
    steer::note(" free-fire-turn");
    return true;
}

}  // namespace omni_controls::rac1::enhanced_moves
