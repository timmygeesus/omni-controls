// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls's own parts (extras.h): the no-crouch, throw, landing, double-jump and stick parts.
//
// Each tick, after Ratchet's motion update and before the game picks his next state:
//   * R1/R2 are taken out of the pad's held buttons, so the game never picks the crouch.
//   * R1 just pressed: an X press is shown to the game for that tick, and the jump it then asks for
//     (enter_move_state) becomes the pack's long or high jump.
//   * strafe + Square with the wrench ready: the game is shown Ratchet in its look state (L1's first
//     person) for that tick. Its item code then throws the wrench as it does in first person
//     (launch_hero_wrench), which starts no state of its own, so he keeps running, strafing or
//     jumping. In a jump he is also shown standing (control mode 0), the only place its item code
//     takes the look state's throw. His real state goes back as soon as the game asks for another
//     state, or after his update. In a swing he is shown in the look state's release (0x1E)
//     instead, with L1/L2 hidden: after the throw the game's own code there sends him to idle,
//     which ends the swing.
//   * Before the next pad poll, every button change is put back.
// On magnetic ground with the Magneboots, R1 crouches as before.
//
// Before his movement (hero_update_movement):
//   * UYA's stick push (uya_stick);
//   * with momentum kept, the double jump keeps the jump's air speed, and the first landing tick
//     while strafing starts from his real speed in the air;
//   * on a jump's first tick, Up Your Arsenal's heights and takeoff (uya.h).
// After it, the double jump's push is raised to Up Your Arsenal's.
#include "rac1/extras.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "openrac/games/rac1.hpp"
#include "rac1/data/addresses.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/lock_cam.h"
#include "rac1/quick_select.h"
#include "rac1/tags.h"
#include "rac1/move/pad.h"
#include "rac1/move/wrench.h"
#include "rac1/uya.h"

namespace omni_controls::rac1::extras {

namespace {

using openrac::gaddr;
namespace hp = openrac::rac1;

// (Where things sit in game memory, his states and his control modes: data/memory.h and
// data/rac1_numbers.h, shared by every file.)

constexpr int HELI_PACK = 2, THRUSTER_PACK = 3;
constexpr int NOTHING = -2;          // no state starts
constexpr int NO_PACK = -1;          // no pack in hand
constexpr int THROW_WAIT = 45;       // ticks an strafe + Square waits for the wrench to come out
constexpr int L2_LATE = 6;           // ticks the strafe's button may come after Square and still throw
constexpr int FLIGHT_WAIT = 20;      // ticks a press made while the wrench flies back waits for it
constexpr int SQUARE_HIDE_POLLS = 16;  // polls of Square hidden from the game while the strafe button is held
constexpr float THROW_RELEASE_FRAME = 33.0f;  // the crouch throw lets go of the wrench here
constexpr float LAND_SPEED_CUT = 0.4f;  // the game's cut of his ground speed from the 2nd landing tick

// The raw pad report (on_pad): a bit is clear while its button is held.

// The jumps whose landing ticks are smoothed: the jump, the running jump, the double jump and the
// packs' high jumps.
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
bool s_air_steer_on = false;

bool landing_jump(int st) {
    return st == 0x7 || st == 0x9 || st == 0xD || st == 0xE || st == 0xF;
}

// The swings strafe + Square cuts short with the throw.
bool swing_state(int st) {
    return st == G1_STATE_WRENCH_COMBO || st == G1_STATE_CROUCH_SWING;
}

// The air states strafe + Square throws in: the jumps where Square would hyper-strike
// (process_hero_equipped_item_input), and the long and high jumps.
bool air_throw_state(int st) {
    switch (st) {
        case 0x6:   // fall
        case 0x7:   // jump
        case 0x8:   // landing
        case 0x9:   // running jump
        case 0xE:   // double jump
        case 0x11:
        case 0x2D:  // falling with an item released
        case G1_STATE_PACK_JUMP:
        case G1_STATE_HIGH_JUMP:
        case G1_STATE_THRUSTER_HIGH_JUMP:
        case G1_STATE_HELI_HIGH_JUMP:
        case G1_STATE_PACK_LONG_JUMP:
            return true;
        default:
            return false;
    }
}

bool foot_mode(int mode) {
    switch (mode) {
        case G1_MODE_IDLE:
        case G1_MODE_RUN:
        case G1_MODE_FALL:
        case G1_MODE_JUMP:
        case G1_MODE_LAND:
        case G1_MODE_ATTACK:
        case G1_MODE_ITEM_RELEASE_WAIT:
        case G1_MODE_CROUCH:
            return true;
        default:
            return false;
    }
}

// ---- The mod's state ----

openrac::Mod* s_mod = nullptr;
const omni_disc* D = nullptr;  // this disc's addresses
Config s_cfg;
bool s_any = false;             // any part is on
bool s_landing_steers = false;  // planar_angle's landing: with any button or movement part on
omni_tick s_tick{};

// What the mod changed this tick, to put back.
std::uint32_t s_real = 0;    // R1/R2 the player holds, read after each poll
std::uint32_t s_hidden = 0;  // R1/R2 taken out of pad_held
int s_jump_slot = -1;        // the history slot an X was added to for R1's jump
int s_square_slot = -1;      // the history slot Square was added to for the throw
std::uint32_t s_square_bits = 0;
struct Hidden {
    int slot;
    std::uint32_t bits;
};
std::vector<Hidden> s_square_hidden;  // Square presses hidden while the strafe button is held
bool s_r1_jump = false;               // the jump the game asks for this tick is R1's
bool s_entering = false;
std::uint32_t s_look_hidden = 0;      // L1/L2 hidden for a swing's throw

// The real state while the game is shown the look state.
struct Fake {
    bool on = false;
    int shown = 0, state = 0, timer = 0, mode = 0;
    std::uint8_t flag = 0, unk = 0;
};
Fake s_fake;

// Buttons seen in the raw reports, and when (in ticks).
int s_now = 0;
bool s_strafe_held = false, s_strafe_was = false;  // the strafe's button (s_cfg.buttons.strafe), raw
int s_strafe_down = -1000;
bool s_r1_was = false, s_r1_pressed = false;
bool s_r1_held = false;     // R1 held on the pad (raw)
bool s_raw_triangle = false;              // Triangle held on the pad (raw)
bool s_raw_stick_ok = false;              // the report has the sticks
float s_raw_stick[2] = {0.0f, 0.0f};      // its left stick, -1 to 1 (x right, y down)
int s_r1_down = -1000;      // the tick R1 last went down
bool s_throw_r1 = false;    // the throw waiting is R1 + Square's (aimed along his facing)
int s_r1_throw_tick = -1;
R1Throw s_r1_throw_pose = R1Throw::none;
bool s_game_throw = false;  // the game's crouch throw plays a standing R1 + Square throw
bool s_throw_anim_new = false;  // its animation has just been asked for: start it at the release
bool s_movement_on = false; // the movement parts are on (update_movement's own work)
bool s_square_was = false;
int s_square_down = -1000;  // the tick Square last went down
int s_square_used = -1000;  // the Square press that already threw

// Movement.
float s_jump_air_speed = 0.0f;  // the jump's air speed, for the double jump
int s_last_state = -1;          // the state of the last movement tick
bool s_push_pending = false;    // the double jump's push to raise after this movement
bool s_slam_pending = false;    // the hyper-strike's rise and fall to correct after it
int s_slam_timer = 0;
float s_slam_ground = 0.0f;
float s_push_vz = 0.0f;         // his upward speed before it
float s_push_d = 0.0f;          // his height above the takeoff
int s_land_fixed = 0;           // smooth landing calls this tick, for the trace
float s_land_boost = 0.0f;
int s_trace_ticks = 0, s_land_tick = 0;

// ---- Game memory ----

template <class T>
T get(gaddr address) {
    return s_mod->memory().read<T>(address);
}

template <class T>
void put(gaddr address, T value) {
    s_mod->memory().write<T>(address, value);  // straight into the game's RAM
}

gaddr hero(std::uint32_t offset) {
    return D->hero + offset;
}

// The tick the game runs at, as set_video_timing set it. OpenRAC plays the PAL disc at 60 Hz, so
// the disc doesn't say: it is read from the game, as game.cpp reads it, with NTSC's when a value
// is out of range (the game hasn't set it yet).
omni_tick read_tick() {
    omni_tick t;
    t.ft = get<float>(s_mod->relocate(D->frame_time));
    t.ft2 = get<float>(s_mod->relocate(D->frame_time_sq));
    t.fs2 = get<float>(s_mod->relocate(D->frame_scale_sq));
    t.fs = get<float>(s_mod->relocate(D->frame_scale));
    if (!(t.ft > 0.01f && t.ft < 0.04f) || !(t.ft2 > 0.0f) || !(t.fs2 > 0.0f)
        || !(t.fs > 0.5f && t.fs < 2.0f)) {
        return omni_tick_ntsc();
    }
    return t;
}

gaddr pad(std::uint32_t offset) {
    return D->pad + offset;
}

// The press history's buttons ack polls before the next one the game writes (1 = the newest).
int ring_buttons(int back) {
    return static_cast<int>(OMNI_PAD_HIST_BTN) + 4 * omni_pad_ring_slot(get<int16_t>(pad(OMNI_PAD_HIST_IDX)), back);
}

int newest_slot() {
    return ring_buttons(1);
}

void say(const std::string& text) {
    if (s_cfg.trace) {
        s_mod->info(text);
    }
}

// ---- The pack jumps ----

// The pack's jump for R1 now, or NO_PACK with no pack in hand. The game's hero_handle_jump_press
// gives the long jump only when he is already moving forward (over 0.9 a second) with room ahead
// (no wall within 2.5, or a sloped wall for the Heli-Pack, a moving object for the Thruster-Pack),
// so running into a wall or stuck on an edge gave the pack's high jump. Here the left stick pushed
// is enough, wall or not (the player's choice): he long-jumps the way he's pushing.
int pack_jump() {
    const int pack = get<int32_t>(hero(OMNI_HERO_PACK_STATE)) == 2 ? get<int32_t>(hero(OMNI_HERO_PACK_ID)) : -1;
    const bool disabled = get<int16_t>(hero(OMNI_HERO_PACK_DISABLED)) != 0;
    const bool heli = pack == HELI_PACK && !disabled && get<std::uint8_t>(D->item_available + HELI_PACK) != 0;
    const bool thruster = pack == THRUSTER_PACK && !disabled;
    const bool pushing = get<float>(hero(OMNI_HERO_STICK)) > 0.7f;

    // The Heli-Pack's long jump: the stick pushed.
    if (heli && pushing) {
        return G1_STATE_PACK_JUMP;
    }

    // The Thruster-Pack's long jump, held back by its lockout.
    if (thruster && pushing) {
        return get<int32_t>(hero(OMNI_HERO_LONG_JUMP_LOCKOUT)) != 0 ? NOTHING : G1_STATE_PACK_LONG_JUMP;
    }

    // Otherwise each pack's high jump.
    if (thruster) {
        return G1_STATE_THRUSTER_HIGH_JUMP;
    }
    if (heli) {
        return G1_STATE_HELI_HIGH_JUMP;
    }
    return NO_PACK;
}

// ---- Putting back what was changed ----

// Gives Ratchet his real state back after the look state was shown. A state the game has entered
// since stays.
void unfake() {
    lock_cam::throw_aim_end();
    if (!s_fake.on) {
        return;
    }
    s_fake.on = false;
    if (get<int32_t>(hero(OMNI_HERO_STATE)) == s_fake.shown) {
        put<int32_t>(hero(OMNI_HERO_STATE), s_fake.state);
        put<int32_t>(hero(OMNI_HERO_STATE_TIMER), s_fake.timer);
        put<int32_t>(hero(OMNI_HERO_CONTROL_MODE), s_fake.mode);
    }
    put<std::uint8_t>(hero(OMNI_HERO_ITEM_FLAG), s_fake.flag);
    put<std::uint8_t>(hero(OMNI_HERO_UNK20A5), s_fake.unk);
}

// Takes out of the press history what the mod added to it, and puts back what it hid.
void unpress() {
    if (s_jump_slot >= 0) {
        const gaddr a = D->pad + static_cast<std::uint32_t>(s_jump_slot);
        put<std::uint32_t>(a, get<std::uint32_t>(a) & ~G1_BUTTON_JUMP);
        s_jump_slot = -1;
    }
    if (s_square_slot >= 0) {
        const gaddr a = D->pad + static_cast<std::uint32_t>(s_square_slot);
        put<std::uint32_t>(a, get<std::uint32_t>(a) & ~s_square_bits);
        s_square_slot = -1;
    }
    for (auto it = s_square_hidden.rbegin(); it != s_square_hidden.rend(); ++it) {
        const gaddr a = D->pad + static_cast<std::uint32_t>(it->slot);
        put<std::uint32_t>(a, get<std::uint32_t>(a) | it->bits);
    }
    s_square_hidden.clear();
    s_r1_jump = false;
}

// Puts the hidden R1/R2 (and a swing throw's L1/L2) back, in pad_held and its last copy.
void unhide() {
    const std::uint32_t bits = s_hidden | s_look_hidden;
    if (bits == 0) {
        return;
    }
    put<std::uint32_t>(pad(OMNI_PAD_HELD), get<std::uint32_t>(pad(OMNI_PAD_HELD)) | bits);
    put<std::uint32_t>(pad(OMNI_PAD_PREV_HELD), get<std::uint32_t>(pad(OMNI_PAD_PREV_HELD)) | bits);
    s_hidden = 0;
    s_look_hidden = 0;
}

// ---- The throw ----

// Whether the wrench is coming out (Square with a gun out): an strafe + Square waits for it.
bool wrench_coming() {
    return !omni_wrench_in_hand(get<int32_t>(hero(OMNI_HERO_ITEM_ID)), get<int32_t>(hero(OMNI_HERO_ITEM_STATE)),
                                get<std::uint32_t>(hero(OMNI_HERO_ITEM_MOBY)));
}

// Whether the wrench is out of his hand, flying back.
bool wrench_flying() {
    const std::uint32_t moby = get<std::uint32_t>(hero(OMNI_HERO_ITEM_MOBY));
    return !wrench_coming() && moby != 0 && get<std::uint8_t>(moby + OMNI_MOBY_STATE) != 0;
}

// Hides Square from the newest polls of the press history, so the game's own swing, hyper-strike
// and Square buffers don't take it while the strafe button is held. Only Square: the item in hand's own button
// (Circle for a gun) stays, since the guns that fire on a press (the Bomb Glove) read it from this
// history too. (No Crouch hid the item's button as well, which stopped them firing while strafing.)
void hide_square() {
    const std::uint32_t mask = G1_BUTTON_WRENCH;
    for (int i = 1; i <= SQUARE_HIDE_POLLS; ++i) {
        const int slot = ring_buttons(i);
        const gaddr a = D->pad + static_cast<std::uint32_t>(slot);
        const std::uint32_t bits = get<std::uint32_t>(a) & mask;
        if (bits != 0) {
            put<std::uint32_t>(a, get<std::uint32_t>(a) & ~bits);
            s_square_hidden.push_back({slot, bits});
        }
    }
}

// Whether an strafe + Square throw is waiting.
// strafe + Square (quick_throw) or R1 + Square (r1_combo), Square newly pressed and not yet used.
bool throw_waiting() {
    if (s_square_down == s_square_used || s_now - s_square_down > THROW_WAIT) {
        return false;
    }
    if (s_cfg.quick_throw && s_strafe_held && s_strafe_down <= s_square_down + L2_LATE) {
        s_throw_r1 = false;
        return true;
    }
    if (s_cfg.r1_combo && s_r1_held && s_r1_down <= s_square_down + L2_LATE) {
        s_throw_r1 = true;
        return true;
    }
    return false;
}

// Whether the game's item code would take Square for the wrench now, with him standing, running,
// or shown standing in a jump or a swing.
bool wrench_ready(int mode, int st) {
    const std::uint32_t moby = get<std::uint32_t>(hero(OMNI_HERO_ITEM_MOBY));
    return omni_wrench_in_hand(get<int32_t>(hero(OMNI_HERO_ITEM_ID)), get<int32_t>(hero(OMNI_HERO_ITEM_STATE)), moby)
           && get<std::uint8_t>(moby + OMNI_MOBY_STATE) == 0
           && (mode == G1_MODE_IDLE || mode == G1_MODE_RUN || air_throw_state(st) || swing_state(st))
           && get<std::uint8_t>(hero(OMNI_HERO_ON_SLIP)) == 0
           && get<std::uint8_t>(hero(OMNI_HERO_ITEM_USE_LOCKED)) == 0;
}

// ---- The smooth strafe landing ----

// Whether he is on a jump's landing ticks while strafing, on normal ground and on foot.
bool strafe_landing() {
    return s_strafe_held && landing_jump(get<int32_t>(hero(OMNI_HERO_STATE)))
           && get<int32_t>(hero(OMNI_HERO_RAIL_LAND)) != 0 && get<std::uint32_t>(hero(OMNI_HERO_MOBY)) != 0
           && get<std::uint8_t>(hero(OMNI_HERO_VEHICLE_MODE)) == 0 && get<int16_t>(hero(OMNI_HERO_UNK308)) != 1
           && get<std::uint8_t>(hero(OMNI_HERO_GRAVITY_MODE)) == 0;
}

float flat(float x, float y) {
    return std::sqrt(x * x + y * y);
}

// The first landing tick, before his movement reads it: his ground speed is his speed in the air.
void land_tick() {
    if (!s_cfg.keep_momentum || !strafe_landing()) {
        return;
    }
    const float air = flat(get<float>(hero(OMNI_HERO_VELOCITY)), get<float>(hero(OMNI_HERO_VELOCITY + 4)));
    if (air > get<float>(hero(OMNI_HERO_GROUND_SPEED))) {
        put<float>(hero(OMNI_HERO_GROUND_SPEED), air);
        s_land_boost = air;
    }
}

// ---- Movement ----

// The double jump keeps the jump's air speed (air_stick_speed): noted each tick of a jump, and
// raised to each tick of the double jump.
void double_jump_speed(int st) {
    if (!s_cfg.keep_momentum) {
        return;
    }
    if (st == G1_STATE_JUMP || st == G1_STATE_RUN_JUMP) {
        s_jump_air_speed = get<float>(hero(OMNI_HERO_AIR_STICK_SPEED));
    } else if (st == G1_STATE_DOUBLE_JUMP) {
        if (s_jump_air_speed > get<float>(hero(OMNI_HERO_AIR_STICK_SPEED))) {
            put<float>(hero(OMNI_HERO_AIR_STICK_SPEED), s_jump_air_speed);
        }
    } else {
        s_jump_air_speed = 0.0f;
    }
}

// UYA CHANGE (setting uya_stick): how far the stick counts as pushed. rac1 takes the stick's length
// (hero_switch_item.c, get_capped_hero_stick_magnitude); UYA takes the mean of the biggest axis and
// the length, capped at 1, so a diagonal reaches full sooner and a part push counts for more.
void uya_stick() {
    if (!s_cfg.uya_stick || get<std::uint8_t>(hero(OMNI_HERO_VEHICLE_MODE)) != 0) {
        return;
    }
    const float stick = get<float>(hero(OMNI_HERO_STICK));
    if (!(stick > 0.0f)) {
        return;  // the dead zone, or the d-pad's own push, stays the game's
    }
    const float x = std::fabs(get<float>(hero(OMNI_HERO_STICK_X))), y = std::fabs(get<float>(hero(OMNI_HERO_STICK_Y)));
    const float len = std::sqrt(x * x + y * y);
    if (!(len > 0.0f) || std::fabs(len - stick) > 0.05f) {
        return;  // not the analog stick's length (the d-pad, or another mod's value)
    }
    put<float>(hero(OMNI_HERO_STICK), std::fmin(1.0f, (std::fmax(x, y) + len) * 0.5f));
}

// Whether he is on foot under normal gravity, where UYA's jump numbers apply.
bool normal_ground() {
    return get<std::uint32_t>(hero(OMNI_HERO_MOBY)) != 0 && get<std::uint8_t>(hero(OMNI_HERO_VEHICLE_MODE)) == 0
           && get<std::uint8_t>(hero(OMNI_HERO_GRAVITY_MODE)) == 0;
}

// UYA's jump heights apply now: the setting's "from the start", or "after the Heli-Pack" once the
// game has it unlocked (item 2 of its unlocked-items bytes, the same the glide checks).
bool uya_jumps_now() {
    if (!s_cfg.uya_jumps) {
        return false;
    }
    if (!s_cfg.uya_jumps_need_heli) {
        return true;
    }
    return s_cfg.item_available != 0 && get<std::uint8_t>(s_mod->relocate(s_cfg.item_available) + 2) != 0;
}

// On a jump's first tick, before any physics: UYA's heights, ramp and takeoff, where the game set
// its usual ones (other jumps that share the state keep theirs).
void uya_jump_entry(int st, bool first) {
    if (!first || !uya_has_jump(st) || !normal_ground() || !uya_jumps_now()) {
        return;
    }
    const float start = get<float>(hero(OMNI_HERO_JUMP_HEIGHT_START));
    const float usual = st == G1_STATE_JUMP ? 1.47f : 1.0f;
    if (std::fabs(start - usual) > 1e-3f) {
        return;
    }
    const uya_jump j = uya_jump_values(&s_tick);
    put<float>(hero(OMNI_HERO_JUMP_HEIGHT), j.height);
    put<float>(hero(OMNI_HERO_JUMP_HEIGHT_START), j.height);
    put<float>(hero(OMNI_HERO_JUMP_HEIGHT_HELD), j.height_held);
    put<int16_t>(hero(OMNI_HERO_JUMP_RAMP), static_cast<int16_t>(j.ramp));
    put<int32_t>(hero(OMNI_HERO_TAKEOFF_FRAME), j.takeoff);
}

// UYA CHANGE (setting uya_air_steer): in the air with the stick near let go, rac1 steers his speed
// at 2 u/s^2 (hero_move_impulse.c); UYA at 0.0032 per PAL frame^2 = 8 u/s^2 (L01_004EF3A8.c). The
// pushed rate (20 u/s^2) is the same in both. Hook: rac1.player.steer_planar_velocity.
template <class Original>
void steer_planar(Original original, float step) {
    const float ft2 = s_tick.ft * s_tick.ft;
    if (s_air_steer_on && ft2 > 0.0f && std::fabs(step - ft2 * 2.0f) < ft2 * 0.01f) {
        step = ft2 * 8.0f;
    }
    original(step);
}

// Whether rac1 already pushes the double jump at UYA's speed: with the pack the game checks in
// slot 3 (hero_integrate_velocity's hero_slot_item_id(3) == 3) and not disabled.
bool rac1_full_push() {
    return get<int32_t>(hero(OMNI_HERO_PACK_STATE)) == 2 && get<int32_t>(hero(OMNI_HERO_PACK_ID)) == 3
           && get<int16_t>(hero(OMNI_HERO_PACK_DISABLED)) == 0;
}

// The landing trace: from each landing, a line a tick for 30 ticks.
void trace_landing() {
    if (s_cfg.trace) {
        const int st = get<int32_t>(hero(OMNI_HERO_STATE));
        const int rail = get<int32_t>(hero(OMNI_HERO_RAIL_LAND));
        if (rail != 0 && landing_jump(st) && s_trace_ticks == 0) {
            s_trace_ticks = 30;
            s_land_tick = 0;
        }
        if (s_trace_ticks > 0) {
            --s_trace_ticks;
            ++s_land_tick;
            const float ft = s_tick.ft;
            const float vx = get<float>(hero(OMNI_HERO_VELOCITY)), vy = get<float>(hero(OMNI_HERO_VELOCITY + 4));
            char line[320];
            std::snprintf(
                line, sizeof line,
                "land t%02d state %#x prev %#x rail %d L2 %d | ground %.2f flat %.2f target %.2f | "
                "move %4.0f face %4.0f stick %4.0f (%.2f) | fixed %d boost %.2f",
                s_land_tick, st, get<int32_t>(hero(OMNI_HERO_PREV_STATE)), rail, s_strafe_held ? 1 : 0,
                get<float>(hero(OMNI_HERO_GROUND_SPEED)) / ft, get<float>(hero(OMNI_HERO_FLAT_SPEED)) / ft,
                get<float>(hero(OMNI_HERO_TARGET_SPEED)) / ft, std::atan2(vy, vx) * 57.29578f,
                get<float>(hero(OMNI_HERO_FACING)) * 57.29578f, get<float>(hero(OMNI_HERO_MOVE_YAW)) * 57.29578f,
                get<float>(hero(OMNI_HERO_STICK)), s_land_fixed, s_land_boost / ft
            );
            s_mod->info(line);
        }
    }
    s_land_fixed = 0;
    s_land_boost = 0.0f;
}

// "Keep moving in Quick Select": with Triangle held (the quick select open) and while the ring
// closes, he keeps the stick he had as Triangle went down, so his run (or strafe) carries on while
// the stick picks the weapon. (While the ring is up the game blanks the stick for him, pad mode 2:
// L00 0x238590 sets it, Pad_ProcessReport zeroes it.) Off: the Quick Select is left as the game has
// it, for other mods that change it.
//
// Once Triangle is let go the ring still takes a moment to close, the stick blanked: then his own
// stick is read from the pad's report (1.2.95). Let go, he stops at once; pushed about the same way
// as before, he runs on with the stick he had; pushed another way, he goes that way.
float s_qs_stick[3] = {0.0f, 0.0f, 0.0f};
float s_stick_sign[2] = {1.0f, 1.0f};  // the report's stick axes against his (learnt as he moves)
bool s_qs_own = false;                 // the ring closing: his own stick from now on
constexpr float RAW_STICK_DEAD = 0.2f; // the report's stick: let go inside this length
constexpr float SAME_WAY_COS = 0.7071f; // "about the same way": within 45 degrees

void quick_select_still() {
    if (!s_cfg.qs_keep_moving) {
        return;
    }
    if (get<std::uint8_t>(hero(OMNI_HERO_VEHICLE_MODE)) != 0) {
        s_qs_stick[0] = s_qs_stick[1] = s_qs_stick[2] = 0.0f;
        return;
    }
    if (!quick_select_busy()) {
        s_qs_stick[0] = get<float>(hero(OMNI_HERO_STICK));
        s_qs_stick[1] = get<float>(hero(OMNI_HERO_STICK_X));
        s_qs_stick[2] = get<float>(hero(OMNI_HERO_STICK_Y));
        s_qs_own = false;
        // Which way each of the report's axes runs against his (both pushed well on one axis).
        for (int a = 0; a < 2 && s_raw_stick_ok; ++a) {
            const float his = s_qs_stick[1 + a];
            if (std::fabs(s_raw_stick[a]) > 0.5f && std::fabs(his) > 0.3f) {
                s_stick_sign[a] = (s_raw_stick[a] > 0.0f) == (his > 0.0f) ? 1.0f : -1.0f;
            }
        }
        return;
    }
    if (!s_raw_triangle && s_raw_stick_ok) {
        // Triangle let go, the ring closing: his own stick.
        const float x = s_raw_stick[0] * s_stick_sign[0], y = s_raw_stick[1] * s_stick_sign[1];
        const float len = std::hypot(x, y);
        const float kept = std::hypot(s_qs_stick[1], s_qs_stick[2]);
        const bool was_own = s_qs_own;
        if (len < RAW_STICK_DEAD) {
            s_qs_stick[0] = s_qs_stick[1] = s_qs_stick[2] = 0.0f;
            s_qs_own = true;
        } else if (s_qs_own || kept <= 0.0f || (x * s_qs_stick[1] + y * s_qs_stick[2]) / (len * kept) < SAME_WAY_COS) {
            s_qs_own = true;  // from now until the ring is gone, his stick as it is
            s_qs_stick[0] = std::fmin(1.0f, len);
            s_qs_stick[1] = std::fmax(-1.0f, std::fmin(1.0f, x));
            s_qs_stick[2] = std::fmax(-1.0f, std::fmin(1.0f, y));
        }
        if (s_qs_own && !was_own && s_cfg.trace) {
            char line[96];
            std::snprintf(line, sizeof line, "Quick Select closing: his own stick (%.2f, %.2f)%s",
                          static_cast<double>(x), static_cast<double>(y), len < RAW_STICK_DEAD ? ": stops" : "");
            say(line);
        }
    }
    put<float>(hero(OMNI_HERO_STICK), s_qs_stick[0]);
    put<float>(hero(OMNI_HERO_STICK_X), s_qs_stick[1]);
    put<float>(hero(OMNI_HERO_STICK_Y), s_qs_stick[2]);
}

// The hook point of his movement: the parts before it, and the double jump's push after it.
template <class Original>
void update_movement(Original original) {
    s_tick = read_tick();
    const int st = get<int32_t>(hero(OMNI_HERO_STATE));
    const bool first = st != s_last_state || get<int32_t>(hero(OMNI_HERO_STATE_TIMER)) == 0;
    s_last_state = st;
    s_push_pending = false;
    s_slam_pending = false;

    if (s_movement_on && get<std::uint32_t>(hero(OMNI_HERO_MOBY)) != 0) {
        quick_select_still();
        uya_stick();
        double_jump_speed(st);
        land_tick();
        uya_jump_entry(st, first);
        s_air_steer_on = s_cfg.uya_air_steer && air_steer_state(st) && normal_ground();

        // The double jump's push: his speed before rac1's, and his height above the takeoff.
        if (st == G1_STATE_DOUBLE_JUMP && uya_jumps_now() && normal_ground() && !rac1_full_push()
            && get<int32_t>(hero(OMNI_HERO_STATE_TIMER))
                   < omni_g1_ticks(G1_DOUBLE_JUMP_PUSH_TICKS, &s_tick)) {
            s_push_pending = true;
            s_push_vz = get<float>(hero(OMNI_HERO_VELOCITY + 8));
            s_push_d = get<float>(hero(OMNI_HERO_POS_Z)) - get<float>(hero(OMNI_HERO_TAKEOFF_Z));
        }

        // The hyper-strike (0x14): its speed and tick now, for Up Your Arsenal's tick counts.
        if (s_cfg.uya_slam && st == 0x14 && normal_ground()) {
            s_slam_pending = true;
            s_push_vz = get<float>(hero(OMNI_HERO_VELOCITY + 8));
            s_slam_timer = get<int32_t>(hero(OMNI_HERO_STATE_TIMER));
            s_slam_ground = get<float>(hero(OMNI_HERO_GROUND_DISTANCE));
        }
    }

    // The game's crouch throw for a standing R1 + Square (see after_motion_input): the wrench is
    // already out, so the throw's own launch, at animation frame 33, must not throw it again. The
    // crouch throw's movement launches it on the tick the frame passes 33 (frame > 33 and
    // frame - 33 <= this tick's frame step, hero +0xAAC). On that tick alone the step is shown as
    // none to the movement code, and put back after.
    bool step_hidden = false;
    float step = 0.0f;
    if (s_game_throw) {
        if (st != G1_STATE_CROUCH_SWING) {
            s_game_throw = st == G1_STATE_CROUCH || st == G1_STATE_IDLE;  // (until the game enters it)
            s_game_throw = s_game_throw && s_now - s_r1_throw_tick <= 2;
        } else {
            const float frame = get<float>(hero(OMNI_HERO_ANIM_FRAME));
            step = get<float>(hero(OMNI_HERO_ANIM_STEP));
            if (frame > THROW_RELEASE_FRAME && frame - THROW_RELEASE_FRAME <= step) {
                put<float>(hero(OMNI_HERO_ANIM_STEP), -1.0f);
                step_hidden = true;
                say("R1 + Square: the crouch throw's own release skipped (the wrench is out)");
            }
        }
    }

    original();
    s_air_steer_on = false;
    if (step_hidden && get<float>(hero(OMNI_HERO_ANIM_STEP)) == -1.0f) {
        put<float>(hero(OMNI_HERO_ANIM_STEP), step);
    }

    if (s_push_pending && get<int32_t>(hero(OMNI_HERO_STATE)) == G1_STATE_DOUBLE_JUMP) {
        const float extra = uya_double_jump_extra(s_push_vz, s_push_d, &s_tick);
        if (extra != 0.0f) {
            put<float>(hero(OMNI_HERO_VELOCITY + 8), get<float>(hero(OMNI_HERO_VELOCITY + 8)) + extra);
        }
    }
    s_push_pending = false;

    if (s_slam_pending && get<int32_t>(hero(OMNI_HERO_STATE)) == 0x14) {
        const float extra = uya_slam_extra(s_push_vz, s_slam_timer, s_slam_ground, &s_tick);
        if (extra != 0.0f) {
            put<float>(hero(OMNI_HERO_VELOCITY + 8), get<float>(hero(OMNI_HERO_VELOCITY + 8)) + extra);
        }
    }
    s_slam_pending = false;
}

// The double jump's other tests (hero_item_input_and_hud.c), but for the item animation: in a
// jump (7, 9, 0xD, 0xF), firing, still allowed one, 14 ticks into it, and not yet past the top
// (or well off the ground).
bool fire_double_jump_ok() {
    const int st = get<int32_t>(hero(OMNI_HERO_STATE));
    if (st != 0x7 && st != 0x9 && st != 0xD && st != 0xF) {
        return false;
    }
    if (get<std::uint8_t>(hero(OMNI_HERO_ITEM_ANIM)) == 0 || get<std::uint8_t>(hero(OMNI_HERO_CAN_DOUBLE_JUMP)) == 0) {
        return false;
    }
    if (static_cast<float>(get<int32_t>(hero(OMNI_HERO_STATE_TIMER))) <= 14.0f / std::fmax(s_tick.fs, 0.5f)) {
        return false;
    }
    if (get<int32_t>(hero(OMNI_HERO_RAIL_LAND)) != 0
        || (get<std::uint8_t>(hero(OMNI_HERO_ON_SLIP)) != 0 && get<float>(hero(OMNI_HERO_GROUND_DISTANCE)) < 0.4f)) {
        return false;
    }
    return get<int16_t>(hero(OMNI_HERO_PAST_APEX)) == 0 || get<float>(hero(OMNI_HERO_GROUND_DISTANCE)) > 0.7f;
}

// A button of `mask` pressed in the newest n polls of the press history, as the game's pad_pressed_within.
bool pressed_within(std::uint32_t mask, int n) {
    for (int i = 1; i <= n && i <= OMNI_PAD_HIST_LEN; ++i) {
        if (get<std::uint32_t>(pad(static_cast<std::uint32_t>(ring_buttons(i)))) & mask) {
            return true;
        }
    }
    return false;
}

// X pressed in the newest n polls of the press history.
bool x_pressed_within(int n) { return pressed_within(0x40u, n); }

// The Bomb Glove throws in the double jump (owner 1.2.213-1.2.214). The glove's fire refuses in the air (mode 4)
// unless hero +0x4AC is set (L00 0x228FF4), which the double jump leaves 0; it is shown as 1 for his transitions
// alone (where the item input runs) and put back after, unless the game changed it. Nothing else reads it.
bool s_air_throw_hidden = false;
std::int16_t s_air_throw_saved = 0;

void hide_air_throw_block() {
    if (!s_cfg.double_jump_throw || s_air_throw_hidden
        || get<int32_t>(hero(OMNI_HERO_STATE)) != G1_STATE_DOUBLE_JUMP) {
        return;
    }
    s_air_throw_saved = get<std::int16_t>(hero(OMNI_HERO_AIR_THROW_OK));
    if (s_air_throw_saved != 0) {
        return;
    }
    put<std::int16_t>(hero(OMNI_HERO_AIR_THROW_OK), 1);
    s_air_throw_hidden = true;
}

void restore_air_throw_block() {
    if (!s_air_throw_hidden) {
        return;
    }
    s_air_throw_hidden = false;
    if (get<std::int16_t>(hero(OMNI_HERO_AIR_THROW_OK)) == 1) {
        put<std::int16_t>(hero(OMNI_HERO_AIR_THROW_OK), s_air_throw_saved);
    }
}

// A standing throw gives way to the stick (owner 1.2.213). The game holds him in the standing throw (state
// 0x23) until its animation ends, the stick ignored, and a fire press from standing starts another: tapping
// fire kept him still. Once the bomb has left the hand (G1_STAND_THROW_RELEASE), with the stick pushed and fire
// not pressed in the game's own window, he is put in the idle state before his transitions, which then run him
// off as from standing. Through the game's own entry (hook_entry: every mod's hook on it runs too).
constexpr float kGiveWayStick = 0.3f;  // the stick pushed this far ends the throw
hp::Hero_EnterMoveState::fn s_enter_state = nullptr;

void stand_throw_gives_way() {
    if (!s_cfg.throw_gives_way || s_enter_state == nullptr
        || get<int32_t>(hero(OMNI_HERO_STATE)) != G1_STATE_STAND_THROW
        || get<float>(hero(OMNI_HERO_ANIM_FRAME)) < G1_STAND_THROW_RELEASE
        || get<float>(hero(OMNI_HERO_STICK)) < kGiveWayStick
        || pressed_within(get<std::uint32_t>(hero(OMNI_HERO_ITEM_MASK)), G1_ITEM_FIRE_POLLS)) {
        return;
    }
    s_enter_state(G1_STATE_IDLE, 1);
    say("standing throw ends: the stick moves him");
}

// Between his state machine and his transitions (hero_update_transitions, where the double jump
// is picked): X pressed in this jump (the game's window, state_timer - 4 polls, 2 to 30) and the
// double jump refused only because he is firing: the firing flag (item_anim_active) is hidden for
// those transitions alone and put back before his items update, so the gun never sees it. (1.28.7
// called the game's enter-state from outside its hook instead: that crashed the game.)
// The fire button is hidden with it: the item input runs first in those transitions
// (process_hero_equipped_item_input) and, seeing the gun idle with fire held, starts its animation
// again (start_equipped_item_animation: the gun jerked to its start and the double jump was still
// refused, 1.28.8).
bool s_anim_hidden = false;
std::uint8_t s_anim_saved = 0;
std::uint32_t s_fire_held_hidden = 0, s_fire_pressed_hidden = 0;

}  // namespace

void fire_jump_hide() {
    if (!s_any) {
        return;
    }
    stand_throw_gives_way();
    hide_air_throw_block();
    if (!s_cfg.fire_double_jump || s_anim_hidden || !fire_double_jump_ok()) {
        return;
    }
    const int n = std::clamp(get<int32_t>(hero(OMNI_HERO_STATE_TIMER)) - 4, 2, 30);
    if (!x_pressed_within(n)) {
        return;
    }
    s_anim_saved = get<std::uint8_t>(hero(OMNI_HERO_ITEM_ANIM));
    put<std::uint8_t>(hero(OMNI_HERO_ITEM_ANIM), 0);
    const std::uint32_t mask = get<std::uint32_t>(hero(OMNI_HERO_ITEM_MASK));
    const std::uint32_t held = get<std::uint32_t>(pad(OMNI_PAD_HELD));
    const std::uint32_t pressed = get<std::uint32_t>(pad(OMNI_PAD_PRESSED));
    s_fire_held_hidden = held & mask;
    s_fire_pressed_hidden = pressed & mask;
    put<std::uint32_t>(pad(OMNI_PAD_HELD), held & ~mask);
    put<std::uint32_t>(pad(OMNI_PAD_PRESSED), pressed & ~mask);
    s_anim_hidden = true;
}

void fire_jump_restore() {
    restore_air_throw_block();
    if (!s_anim_hidden) {
        return;
    }
    s_anim_hidden = false;
    put<std::uint32_t>(pad(OMNI_PAD_HELD), get<std::uint32_t>(pad(OMNI_PAD_HELD)) | s_fire_held_hidden);
    put<std::uint32_t>(pad(OMNI_PAD_PRESSED), get<std::uint32_t>(pad(OMNI_PAD_PRESSED)) | s_fire_pressed_hidden);
    s_fire_held_hidden = s_fire_pressed_hidden = 0;
    if (get<std::uint8_t>(hero(OMNI_HERO_ITEM_ANIM)) == 0) {
        put<std::uint8_t>(hero(OMNI_HERO_ITEM_ANIM), s_anim_saved);
    }
    if (get<int32_t>(hero(OMNI_HERO_STATE)) == G1_STATE_DOUBLE_JUMP) {
        say("double jump while firing (X)");
    }
}

namespace {

// The game's state changes: R1's jump becomes the pack's, and R1 never crouches.
template <class Original>
int32_t enter_move_state(Original original, int32_t asked, int32_t force) {
    if (s_entering) {
        return original(asked, force);
    }

    // While shown the look state, the game is given his real state first.
    unfake();

    // Double jump while firing: in a jump, rac1 takes X for the double jump only with no item
    // animation running (hero_item_input_and_hud.c: item_anim_active == 0); holding fire (the
    // Blaster's repeat) it falls through to the next choice, the heli's glide (state 8, asked only
    // with X held and over 0.6 above the ground). Asked for that glide while firing, where the
    // double jump's other tests pass, he double jumps instead. The firing itself is left alone.
    if (s_cfg.fire_double_jump && asked == G1_STATE_PACK_GLIDE && fire_double_jump_ok()) {
        s_entering = true;
        const int32_t r = original(G1_STATE_DOUBLE_JUMP, force);
        s_entering = false;
        say("double jump while firing");
        return r;
    }

    // R1 never crouches.
    if (asked == G1_STATE_CROUCH && s_hidden != 0) {
        return 0;
    }

    // Landing from a jump with the stick let go, rac1 skids (STOP, animation 5) when he lands
    // faster than 3 u/s (update_hero_locomotion_state); with momentum kept he always does. He
    // stands instead, his slide cut to 1.5 u/s as when he stops running. 0 back tells the caller
    // the stop didn't happen, so it sets no skid animation.
    if (s_cfg.keep_momentum && asked == G1_STATE_STOP && landing_jump(get<int32_t>(hero(OMNI_HERO_STATE)))
        && get<float>(hero(OMNI_HERO_STICK)) <= 0.3f) {
        s_entering = true;
        original(G1_STATE_IDLE, 1);
        s_entering = false;
        const float cut = 1.5f * s_tick.ft;
        float m[3], len = 0.0f;
        for (int i = 0; i < 3; ++i) {
            m[i] = get<float>(hero(OMNI_HERO_MOMENTUM + 4 * i));
            len += m[i] * m[i];
        }
        len = std::sqrt(len);
        if (len > cut) {
            for (int i = 0; i < 3; ++i) {
                put<float>(hero(OMNI_HERO_MOMENTUM + 4 * i), m[i] * cut / len);
            }
        }
        if (get<float>(hero(OMNI_HERO_GROUND_SPEED)) > cut) {
            put<float>(hero(OMNI_HERO_GROUND_SPEED), cut);
        }
        say("landing: no skid, standing");
        return 0;
    }

    // The jump R1 asked for is the pack's.
    if (s_r1_jump && (asked == G1_STATE_JUMP || asked == G1_STATE_RUN_JUMP)) {
        s_r1_jump = false;
        const int to = pack_jump();
        if (to == NO_PACK) {
            return original(asked, force);
        }
        char line[64];
        std::snprintf(line, sizeof line, "R1: state %#x for %#x", to, asked);
        say(line);
        if (to == NOTHING) {
            return 0;
        }
        s_entering = true;
        struct Reset {
            ~Reset() { s_entering = false; }
        } reset;
        return original(to, force);
    }

    return original(asked, force);
}

}  // namespace

bool load(openrac::Mod& mod, const Config& config) {
    s_mod = &mod;
    D = omni_find_disc(std::string(mod.version()).c_str());
    s_cfg = config;
    // The tags this file owns (tags.h).
    tags::provide(tags::Tag::InQuickSelect, quick_select_busy);
    tags::provide(tags::Tag::R1Moves, r1_moves);

    // Every piece of state is reset, since the load test loads the mod several times.
    s_real = s_hidden = s_look_hidden = 0;
    s_jump_slot = s_square_slot = -1;
    s_square_bits = 0;
    s_square_hidden.clear();
    s_r1_jump = s_entering = false;
    s_fake = Fake{};
    s_now = 0;
    s_strafe_held = s_strafe_was = s_r1_was = s_r1_pressed = s_square_was = false;
    s_r1_held = s_throw_r1 = false;
    s_r1_throw_tick = -1;
    s_r1_throw_pose = R1Throw::none;
    s_game_throw = false;
    s_throw_anim_new = false;
    s_raw_triangle = s_raw_stick_ok = s_qs_own = false;
    s_qs_stick[0] = s_qs_stick[1] = s_qs_stick[2] = 0.0f;
    s_r1_down = -1000;
    s_strafe_down = s_square_down = s_square_used = -1000;
    s_jump_air_speed = 0.0f;
    s_last_state = -1;
    s_push_pending = false;
    s_slam_pending = false;
    s_land_fixed = 0;
    s_land_boost = 0.0f;
    s_trace_ticks = s_land_tick = 0;

    const bool buttons = s_cfg.no_crouch || s_cfg.quick_throw || s_cfg.r1_combo;
    const bool movement = s_cfg.keep_momentum || s_cfg.uya_jumps
                          || s_cfg.uya_slam || s_cfg.uya_stick || s_cfg.uya_air_steer;
    // Every part counts, so each setting works with all the others off.
    const bool firing = s_cfg.fire_double_jump || s_cfg.double_jump_throw || s_cfg.throw_gives_way;
    s_any = D != nullptr && (buttons || movement || firing || s_cfg.qs_keep_moving);
    s_landing_steers = buttons || movement;
    if (!s_any) {
        return false;
    }
    s_tick = omni_tick_ntsc();

    // The raw reports of the first pad: the strafe's button held, and R1 and Square just pressed.
    mod.on_pad([](int port, std::uint8_t* report, int size) {
        if (port != 0 || size < 2) {
            return;
        }
        const unsigned word = static_cast<unsigned>(report[0]) | (static_cast<unsigned>(report[1]) << 8);
        s_strafe_held = omni_pad_raw_held(word, s_cfg.buttons.strafe) != 0;
        const bool r1 = omni_pad_raw_held(word, s_cfg.buttons.r1_action) != 0;
        const bool square = omni_pad_raw_held(word, G1_BUTTON_WRENCH) != 0;
        if (s_strafe_held && !s_strafe_was) {
            s_strafe_down = s_now;
        }
        if (r1 && !s_r1_was) {
            s_r1_pressed = true;
            s_r1_down = s_now;
        }
        s_r1_held = r1;
        if (square && !s_square_was) {
            s_square_down = s_now;
        }
        s_strafe_was = s_strafe_held;
        s_r1_was = r1;
        s_square_was = square;
        // Triangle and the left stick (bytes 4 and 5, 128 = centre), for the Quick Select's close.
        s_raw_triangle = omni_pad_raw_held(word, G1_BUTTON_QUICK_SELECT) != 0;
        s_raw_stick_ok = size >= 6;
        if (s_raw_stick_ok) {
            s_raw_stick[0] = (static_cast<float>(report[4]) - 128.0f) / 127.0f;
            s_raw_stick[1] = (static_cast<float>(report[5]) - 128.0f) / 127.0f;
        }
    });

    if (buttons) {
        // After his whole update (the game has picked his state): his real state comes back.
        mod.hook<hp::Hero_Update>([](auto original) {
            // Under the lock camera the whole tick (the aimed strafe + Square throw too) reads its
            // angles.
            original();
            unfake();
            unpress();
            fire_jump_restore();
        });
    } else if (firing) {
        mod.hook<hp::Hero_Update>([](auto original) {
            original();
            fire_jump_restore();
        });
    }
    if (buttons || s_cfg.fire_double_jump) {
        mod.hook<hp::Hero_EnterMoveState>([](auto original, int32_t asked, int32_t force) {
            return enter_move_state(original, asked, force);
        });
    }
    s_air_throw_hidden = false;
    s_enter_state = nullptr;
    if (s_cfg.throw_gives_way && mod.has_hook_entry() && mod.api().hook_entry != nullptr) {
        s_enter_state = mod.hook_entry<hp::Hero_EnterMoveState>();
    }
    if (s_cfg.throw_gives_way) {
        if (s_enter_state == nullptr) {
            mod.warn("A standing throw giving way to the stick needs a newer OpenRAC (hook entries): it stays off.");
        }
    }

    s_movement_on = movement || s_cfg.qs_keep_moving;  // (the Quick Select's held stick)
    if (s_movement_on || s_cfg.r1_combo) {  // (r1_combo: the standing R1 + Square's crouch throw)
        mod.hook<hp::Hero_UpdateMovement>([](auto original) { update_movement(original); });
    }
    if (movement) {
        if (s_cfg.uya_air_steer) {
            mod.hook<hp::Hero_SteerPlanarVelocity>(
                [](auto original, float step) { steer_planar(original, step); }
            );
        }
    }
    return true;
}

bool any() {
    return s_any;
}

void pad_before() {
    if (!s_any) {
        return;
    }
    unfake();
    unpress();
    unhide();
}

void pad_after() {
    if (!s_any) {
        return;
    }
    s_real = get<std::uint32_t>(pad(OMNI_PAD_HELD)) & G1_BUTTONS_CROUCH;
}

bool quick_select_busy() {
    if (!s_any) {
        return false;
    }
    // Only while the ring is really up: its update blanks his input (pad mode 2), and quick_select.cpp
    // sees it while either Quick Select setting is on (the ring blanks his stick until it is gone,
    // after Triangle is let go too). Triangle held alone isn't enough: the game opens no ring with
    // the wrench in the air, and he must move and pose as usual then (1.2.94).
    return get<int32_t>(pad(OMNI_PAD_MODE)) == 2 || quick_select::ring_up();
}

void after_motion_input() {
    if (!s_any) {
        return;
    }
    s_tick = read_tick();
    trace_landing();
    unfake();
    unpress();
    unhide();

    ++s_now;
    const bool pressed = s_r1_pressed;
    s_r1_pressed = false;

    if (quick_select_busy() || get<std::uint32_t>(hero(OMNI_HERO_MOBY)) == 0
        || get<std::uint8_t>(hero(OMNI_HERO_VEHICLE_MODE)) != 0) {
        s_square_used = s_square_down;
        return;
    }
    const int mode = get<int32_t>(hero(OMNI_HERO_CONTROL_MODE));
    const int st = get<int32_t>(hero(OMNI_HERO_STATE));
    const bool magnet = get<int16_t>(hero(OMNI_HERO_UNK308)) == 1;
    const bool air_throw = air_throw_state(st);
    if ((!foot_mode(mode) && !air_throw) || st == G1_STATE_OWN_STRAFE) {
        return;
    }

    // R1 and R2 never crouch (but on magnetic ground with the Magneboots).
    if ((s_cfg.no_crouch || s_cfg.r1_combo) && !magnet && foot_mode(mode)) {
        const std::uint32_t held = get<std::uint32_t>(pad(OMNI_PAD_HELD));
        const std::uint32_t bits = held & s_real;
        if (bits != 0) {
            put<std::uint32_t>(pad(OMNI_PAD_HELD), held & ~bits);
            s_hidden = bits;
        }
    }

    if (s_cfg.quick_throw || s_cfg.r1_combo) {
        // While the strafe button (or, with r1_combo, the R1 action's) is held, Square is the throw's alone: the game doesn't
        // see it.
        if (((s_cfg.quick_throw && s_strafe_held) || (s_cfg.r1_combo && s_r1_held)) && !magnet) {
            hide_square();
        }

        // The tick after a standing R1 + Square threw the wrench: the game is shown him crouching
        // (state 4, its timer at 0) with Square just pressed. Its crouch then asks for its own
        // crouch throw (state 0x15: Square within 15 polls with the wrench as his item), which
        // plays the throw animation from where he stands, loops it while the wrench flies, catches
        // it, and lets him run off when the stick is pushed, all as in the original game. The
        // crouch throw's own release is skipped (update_movement): the wrench is already out.
        // A throw made while the last crouch throw was still ending (the wrench back in hand) is
        // handed over the same way: the game starts its crouch throw afresh.
        const bool hand_over = s_cfg.r1_combo && s_r1_throw_tick == s_now - 1 && s_r1_throw_pose == R1Throw::standing;
        if (hand_over && !magnet && ((st == G1_STATE_IDLE && mode == G1_MODE_IDLE) || st == G1_STATE_CROUCH_SWING)
            && get<int32_t>(hero(OMNI_HERO_ITEM_ID)) == G1_ITEM_WRENCH && wrench_flying()) {
            s_fake.on = true;
            s_fake.shown = G1_STATE_CROUCH;
            s_fake.state = st;
            s_fake.timer = get<int32_t>(hero(OMNI_HERO_STATE_TIMER));
            s_fake.mode = mode;
            s_fake.flag = get<std::uint8_t>(hero(OMNI_HERO_ITEM_FLAG));
            s_fake.unk = get<std::uint8_t>(hero(OMNI_HERO_UNK20A5));
            put<int32_t>(hero(OMNI_HERO_STATE), G1_STATE_CROUCH);
            put<int32_t>(hero(OMNI_HERO_CONTROL_MODE), G1_MODE_CROUCH);
            put<int32_t>(hero(OMNI_HERO_STATE_TIMER), 0);  // (not long enough crouched to stand up)
            s_square_bits = G1_BUTTON_WRENCH;
            s_square_slot = newest_slot();
            const gaddr a = D->pad + static_cast<std::uint32_t>(s_square_slot);
            put<std::uint32_t>(a, get<std::uint32_t>(a) | G1_BUTTON_WRENCH);
            s_game_throw = true;
            s_throw_anim_new = true;
            say("R1 + Square: the game's crouch throw plays it");
            return;
        }
        if (hand_over) {
            char line[96];
            std::snprintf(line, sizeof line, "R1 + Square: the game's crouch throw couldn't start (state 0x%x, mode 0x%x)",
                          static_cast<unsigned>(st), static_cast<unsigned>(mode));
            say(line);
        }

        // strafe + Square: the wrench thrown as in first person, once it is out and ready.
        if (throw_waiting() && !magnet && wrench_ready(mode, st)) {
            s_square_used = s_square_down;
            // Standing still, or still in the last crouch throw's end without moving: the game's
            // crouch throw plays it (above, next tick).
            const bool still = get<float>(hero(OMNI_HERO_STICK)) < 0.17f && get<float>(hero(OMNI_HERO_FLAT_SPEED)) < 0.5f * s_tick.ft;
            const bool rethrow = s_throw_r1 && s_cfg.r1_combo && st == G1_STATE_CROUCH_SWING && still;
            if (s_throw_r1) {
                s_r1_throw_tick = s_now;
                s_r1_throw_pose = standing_for_wrench_swing() || rethrow ? R1Throw::standing
                                  : mode == G1_MODE_RUN                     ? R1Throw::moving
                                                                      : R1Throw::none;
            }
            const bool swing = swing_state(st) && !rethrow;
            if (rethrow) {
                put<int32_t>(hero(OMNI_HERO_CONTROL_MODE), G1_MODE_IDLE);  // (the look state's throw, on his feet)
            }
            const int shown = swing ? G1_STATE_LOOK_RELEASE_WAIT : G1_STATE_LOOK;
            s_fake.on = true;
            s_fake.shown = shown;
            s_fake.state = st;
            s_fake.timer = get<int32_t>(hero(OMNI_HERO_STATE_TIMER));
            s_fake.mode = mode;
            s_fake.flag = get<std::uint8_t>(hero(OMNI_HERO_ITEM_FLAG));
            s_fake.unk = get<std::uint8_t>(hero(OMNI_HERO_UNK20A5));
            // In a jump or a swing he is shown standing too: the look state's throw is taken only
            // there.
            if (air_throw || swing) {
                put<int32_t>(hero(OMNI_HERO_CONTROL_MODE), G1_MODE_IDLE);
            }
            put<int32_t>(hero(OMNI_HERO_STATE), shown);
            // In a swing, with L1/L2 hidden, the look release sends him to idle after the throw.
            if (swing) {
                const std::uint32_t held = get<std::uint32_t>(pad(OMNI_PAD_HELD));
                s_look_hidden = held & G1_BUTTONS_LOOK;
                put<std::uint32_t>(pad(OMNI_PAD_HELD), held & ~s_look_hidden);
            }
            put<int32_t>(hero(OMNI_HERO_STATE_TIMER), 1000);  // past the look state's 20 ticks
            put<std::uint8_t>(hero(OMNI_HERO_ITEM_FLAG), 1);  // so the look state sets no animation
            put<std::uint8_t>(hero(OMNI_HERO_UNK20A5), 0);
            // The game takes Square within 7 polls: shown in the newest, in case it waited longer.
            s_square_bits = get<std::uint32_t>(hero(OMNI_HERO_ITEM_MASK));
            if (s_square_bits == 0) {
                s_square_bits = G1_BUTTON_WRENCH;
            }
            s_square_slot = newest_slot();
            const gaddr a = D->pad + static_cast<std::uint32_t>(s_square_slot);
            put<std::uint32_t>(a, get<std::uint32_t>(a) | s_square_bits);
            if (s_throw_r1) {
                lock_cam::throw_aim_facing();  // R1 + Square: straight ahead, where he faces
            } else {
                lock_cam::throw_aim_begin();  // at the crosshair, under the lock-strafe camera
            }
            say(std::string(s_throw_r1 ? "R1 + Square: wrench thrown" : "L2 + Square: wrench thrown")
                + (air_throw ? " in the air" : swing ? ", swing cut short" : ""));
            return;
        }

        // The game's crouch throw, the stick pushed: the game is shown him standing for this tick,
        // so its own start from standing runs him off at once (the crouch throw would first take
        // two ticks to end, then stand him up for one).
        if (s_game_throw && st == G1_STATE_CROUCH_SWING && !magnet && get<float>(hero(OMNI_HERO_STICK)) >= 0.17f) {
            s_fake.on = true;
            s_fake.shown = G1_STATE_IDLE;
            s_fake.state = st;
            s_fake.timer = get<int32_t>(hero(OMNI_HERO_STATE_TIMER));
            s_fake.mode = mode;
            s_fake.flag = get<std::uint8_t>(hero(OMNI_HERO_ITEM_FLAG));
            s_fake.unk = get<std::uint8_t>(hero(OMNI_HERO_UNK20A5));
            put<int32_t>(hero(OMNI_HERO_STATE), G1_STATE_IDLE);
            put<int32_t>(hero(OMNI_HERO_CONTROL_MODE), G1_MODE_IDLE);
            say("R1 + Square: stick pushed, the crouch throw hands over to his run");
        }

        // A press that can't throw now is dropped, unless the wrench is coming out, or flying back
        // and the press is recent: no surprise throw later on.
        if (throw_waiting() && !wrench_coming()
            && !(wrench_flying() && s_now - s_square_down <= FLIGHT_WAIT)) {
            s_square_used = s_square_down;
        }
    }

    // r1_combo: with R1 held, the jump X asks for on the ground is the pack's (R1 alone does
    // nothing: it takes over from no_crouch's R1-alone jump).
    if (s_cfg.r1_combo) {
        if (r1_moves() && !magnet
            && (mode == G1_MODE_IDLE || mode == G1_MODE_RUN || mode == G1_MODE_LAND || mode == G1_MODE_ATTACK)
            && pack_jump() != NO_PACK) {
            s_r1_jump = true;
        }
        return;
    }

    // R1 pressed on the ground with a pack: X is shown to the game, and its jump becomes the pack's.
    // (r1_moves()'s backpedal test on the press itself: a quick tap may be let go already.)
    if (s_cfg.no_crouch && pressed && !tags::has(tags::Tag::Backpedalling) && !magnet
        && (mode == G1_MODE_IDLE || mode == G1_MODE_RUN || mode == G1_MODE_LAND || mode == G1_MODE_ATTACK)) {
        if (pack_jump() != NO_PACK) {
            s_jump_slot = newest_slot();
            const gaddr a = D->pad + static_cast<std::uint32_t>(s_jump_slot);
            put<std::uint32_t>(a, get<std::uint32_t>(a) | G1_BUTTON_JUMP);
            s_r1_jump = true;
        }
    }
}

float planar_angle(float angle) {
    if (!s_landing_steers || !strafe_landing()) {
        return angle;
    }
    // Landing while strafing, Up Your Arsenal moves him along the strafe's heading, the stick's
    // way (hero_update_state's jump case), where rac1 moves him along his facing, which is the
    // camera's. With momentum kept, also at his whole ground speed (the game puts its cut speed
    // back itself after the call); otherwise at the cut, as in both games.
    if (!s_cfg.keep_momentum) {
        return get<float>(hero(OMNI_HERO_MOVE_YAW));
    }
    if (get<int32_t>(hero(OMNI_HERO_RAIL_LAND)) > 1) {
        put<float>(hero(OMNI_HERO_GROUND_SPEED), get<float>(hero(OMNI_HERO_GROUND_SPEED)) / LAND_SPEED_CUT);
    }
    ++s_land_fixed;
    return get<float>(hero(OMNI_HERO_MOVE_YAW));
}

bool r1_moves() {
    return s_r1_held && !tags::has(tags::Tag::Backpedalling);
}

bool r1_held() {
    return s_r1_held;
}

namespace {
// Sound cues of the crouch throw hidden for one animation advance (the word and where it was).
struct HiddenCue {
    gaddr at;
    std::uint32_t word;
};
std::vector<HiddenCue> s_cues_hidden;
constexpr int THROW_SEQ = G1_THROW_SEQ;              // the crouch throw's animation
constexpr int THROW_LOOP_KEY = G1_THROW_LOOP_FIRST;   // its waiting loop (while the wrench flies) starts here
constexpr int THROW_CATCH_KEY = G1_THROW_CATCH_KEY;   // its catch starts here
bool s_speed_changed = false;          // the animation speed was changed for this advance
float s_speed = 1.0f;                  // ...and what it was
float s_speed_factor = 1.0f;           // ...and the factor it was changed by
}  // namespace

// The game's crouch throw for a standing R1 + Square: its animation's own throw sound (a sound
// cue of sequence 0x1A before the catch) would sound a second time, the wrench having gone with
// its own sound. Each animation advance of that throw, the cues before the catch are moved out of
// reach (a cue sounds when the animation passes its place, the word's high 16 bits, in 16ths of a
// key) and put back after. The catch's cues stay.
//
// Its start, too: the game starts the crouch throw at its first key with a 10-tick blend, a
// wind-up of about 15 ticks before the arm swings through. The wrench has gone at once, so it
// blends in over 3 ticks, as the game does when one crouch throw follows another, and plays its
// whole wind-up and throw, up to the waiting loop, THROW_WINDUP_SPEED times as fast (extras.h; the
// speed changed around this advance only). Nothing of it is skipped.
void anim_before() {
    s_cues_hidden.clear();
    s_speed_changed = false;
    const bool fresh = s_throw_anim_new;
    s_throw_anim_new = false;
    if (!s_any || !s_game_throw || get<int32_t>(hero(OMNI_HERO_STATE)) != G1_STATE_CROUCH_SWING) {
        return;
    }
    const gaddr moby = get<std::uint32_t>(hero(OMNI_HERO_MOBY));
    const int now_seq = moby != 0 ? get<std::uint8_t>(moby + OMNI_MOBY_SEQ) : -1;
    const bool blending_in = now_seq == 0xFF && get<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ) == THROW_SEQ;
    if (now_seq != THROW_SEQ && !blending_in) {
        return;
    }
    const gaddr cls = get<std::uint32_t>(moby + OMNI_MOBY_CLASS);
    const gaddr seq = cls != 0 ? get<std::uint32_t>(cls + OMNI_CLASS_SEQS + 4 * THROW_SEQ) : 0;
    if (seq == 0) {
        return;
    }
    const int keys = get<std::uint8_t>(seq + OMNI_SEQ_FRAME_COUNT);
    const int cues = get<std::uint8_t>(seq + OMNI_SEQ_TRIGGER_COUNT);
    const gaddr list = seq + OMNI_SEQ_FRAMES + 4 * static_cast<std::uint32_t>(keys);
    int release = -1;  // the throw sound's place, in 16ths of a key
    for (int i = 0; i < cues; ++i) {
        const gaddr at = list + 4 * static_cast<std::uint32_t>(i);
        const std::uint32_t word = get<std::uint32_t>(at);
        const int place = static_cast<int32_t>(word) >> 16;
        if (place < THROW_CATCH_KEY * 16) {
            release = release < 0 ? place : std::min(release, place);
            s_cues_hidden.push_back({at, word});
            put<std::uint32_t>(at, (word & 0xFFFFu) | 0x7FFF0000u);
        }
    }
    if (now_seq == THROW_SEQ) {
        // The wind-up and throw, up to the waiting loop (fast, see above), and the catch ("R1 +
        // Square: catch speed"), each by its own factor; the waiting loop at the clip's own speed.
        const float at = static_cast<float>(get<std::uint8_t>(moby + OMNI_MOBY_FRAME)) + get<float>(moby + OMNI_MOBY_ANIM_TIME);
        const float factor = at < static_cast<float>(THROW_LOOP_KEY)     ? THROW_WINDUP_SPEED
                             : at >= static_cast<float>(THROW_CATCH_KEY) ? s_cfg.catch_speed
                                                                         : 1.0f;
        if (factor != 1.0f) {
            s_speed = get<float>(hero(OMNI_HERO_ANIM_SPEED));
            s_speed_factor = factor;
            s_speed_changed = true;
            put<float>(hero(OMNI_HERO_ANIM_SPEED), s_speed * factor);
        }
    }
    if (fresh && blending_in && get<float>(moby + OMNI_MOBY_ANIM_TIME) == 0.0f) {
        const int start = get<std::uint8_t>(moby + OMNI_MOBY_NEXT);
        const float rate = std::fmin(1.0f, std::fmax(get<float>(hero(OMNI_HERO_ANIM_RATE)), std::fmax(s_tick.fs, 0.5f) / 3.0f));
        put<float>(hero(OMNI_HERO_ANIM_RATE), rate);
        char line[96];
        std::snprintf(line, sizeof line, "R1 + Square: the crouch throw starts at key %d (release %d/16), blend %.2f",
                      start, release, static_cast<double>(rate));
        say(line);
    }
}

void anim_after() {
    if (s_speed_changed && get<float>(hero(OMNI_HERO_ANIM_SPEED)) == s_speed * s_speed_factor) {
        put<float>(hero(OMNI_HERO_ANIM_SPEED), s_speed);
    }
    s_speed_changed = false;
    for (const HiddenCue& c : s_cues_hidden) {
        put<std::uint32_t>(c.at, c.word);
    }
    s_cues_hidden.clear();
}

bool standing_for_wrench_swing() {
    return get<int32_t>(hero(OMNI_HERO_CONTROL_MODE)) == G1_MODE_IDLE && get<float>(hero(OMNI_HERO_STICK)) < 0.17f
           && get<float>(hero(OMNI_HERO_FLAT_SPEED)) < 0.5f * s_tick.ft;
}

R1Throw r1_throw_this_tick() {
    return s_r1_throw_tick == s_now ? s_r1_throw_pose : R1Throw::none;
}

std::string describe() {
    if (!s_any) {
        return "";
    }
    std::string out;
    auto add = [&out](bool on, const char* what) {
        if (on) {
            out += out.empty() ? "" : ", ";
            out += what;
        }
    };
    add(s_cfg.uya_jumps, s_cfg.uya_jumps_need_heli ? "UYA jumps (after the Heli-Pack)" : "UYA jumps");
    add(s_cfg.uya_stick, "UYA stick push");
    add(s_cfg.uya_air_steer, "UYA air steering");
    add(s_cfg.no_crouch && !s_cfg.r1_combo, "R1 pack jumps");
    add(s_cfg.r1_combo, "R1 + Square throw, R1 + X pack jump");
    add(s_cfg.quick_throw, "L2 + Square throw");
    add(s_cfg.keep_momentum, "momentum kept in jumps");
    return out;
}

}  // namespace omni_controls::rac1::extras
