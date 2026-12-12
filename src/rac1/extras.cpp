// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls's own parts (extras.h): the no-crouch, throw, landing, double-jump and stick parts.
//
// Each tick, after Ratchet's motion update and before the game picks his next state:
//   * R1/R2 are taken out of the pad's held buttons, so the game never picks the crouch.
//   * R1 just pressed: an X press is shown to the game for that tick, and the jump it then asks for
//     (enter_move_state) becomes the pack's long or high jump.
//   * L2 + Square with the wrench ready: the game is shown Ratchet in its look state (L1's first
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
#include "rac1/lock_cam.h"
#include "rac1/uya.h"

namespace omni_controls::rac1::extras {

namespace {

using openrac::gaddr;
namespace hp = openrac::rac1;

// ---- Addresses (rac1-decomp; the hero's and pad's fields are the same on both discs) ----

struct Disc {
    const char* version;
    gaddr hero;
    gaddr pad;
    gaddr items;  // item_available: a byte per item, not 0 once he has it
};

constexpr Disc k_discs[] = {
    {"pal", 0x0013F450u, 0x0013CA40u, 0x0013D5C8u},
    {"ntsc", 0x0013F350u, 0x0013C940u, 0x0013D4C0u},
};

constexpr std::uint32_t H_POS_Z = 0x88;  // motion.pos.z
constexpr std::uint32_t H_FACING = 0x98;
constexpr std::uint32_t H_VELOCITY = 0xE0;  // x, y, z
constexpr std::uint32_t H_FLAT_SPEED = 0x164;
constexpr std::uint32_t H_FORWARD_SPEED = 0x168;
constexpr std::uint32_t H_MOVE_YAW = 0x180;  // the stick's way in the world, this tick
constexpr std::uint32_t H_TARGET_SPEED = 0x190;
constexpr std::uint32_t H_GROUND_SPEED = 0x194;
constexpr std::uint32_t H_MOMENTUM = 0x150;  // motion.momentum: idle slides out on it
constexpr std::uint32_t H_STATE_TIMER = 0x198;
constexpr std::uint32_t H_PAST_APEX = 0x41E;       // s16 past_jump_apex
constexpr std::uint32_t H_CAN_DOUBLE_JUMP = 0x4AF;  // u8
constexpr std::uint32_t H_ITEM_ANIM = 0x20A8;      // u8 item_anim_active
constexpr std::uint32_t H_SLIP_GROUND = 0x12EA;    // u8 on_slip_ground
constexpr int S_HELI_GLIDE = 0x8;                  // the heli's glide off a jump (HERO_STATE_LAND)
constexpr std::uint32_t H_GROUND_DISTANCE = 0x2DC;
constexpr std::uint32_t H_LONG_JUMP_LOCKOUT = 0x1B8;
constexpr std::uint32_t H_WALL_DISTANCE = 0x248;
constexpr std::uint32_t H_WALL_PITCH = 0x250;
constexpr std::uint32_t H_WALL_MOBY = 0x254;
constexpr std::uint32_t H_UNK308 = 0x308;  // s16: 1 on magnetic ground with the Magneboots
constexpr std::uint32_t H_TAKEOFF_Z = 0x408;  // takeoff_pos.z
constexpr std::uint32_t H_RAIL_LAND = 0x418;  // s32 rail_land_frames: the landing's ticks
constexpr std::uint32_t H_TAKEOFF_FRAME = 0x420;
constexpr std::uint32_t H_AIR_STICK_SPEED = 0x424;
constexpr std::uint32_t H_JUMP_HEIGHT = 0x430;        // unk430: the height now
constexpr std::uint32_t H_JUMP_HEIGHT_START = 0x488;  // jump_height_start
constexpr std::uint32_t H_JUMP_HEIGHT_HELD = 0x48C;   // unk48C
constexpr std::uint32_t H_JUMP_RAMP = 0x498;          // s16 unk498
constexpr std::uint32_t H_ITEM_MOBY = 0x1090;   // item slot 0, the item in hand
constexpr std::uint32_t H_ITEM_MASK = 0x10A0;   // its button mask (Square for the wrench)
constexpr std::uint32_t H_ITEM_STATE = 0x10B4;  // 2 when ready
constexpr std::uint32_t H_ITEM_ID = 0x10B8;
constexpr std::uint32_t H_PACK_STATE = 0x11A4;  // item slot 3, the pack
constexpr std::uint32_t H_PACK_ID = 0x11A8;
constexpr std::uint32_t H_ON_SLIP = 0x12EA;
constexpr std::uint32_t H_MOBY = 0x2080;
constexpr std::uint32_t H_STATE = 0x2084;
constexpr std::uint32_t H_CONTROL_MODE = 0x208C;
constexpr std::uint32_t H_PREV_STATE = 0x2090;
constexpr std::uint32_t H_VEHICLE_MODE = 0x20A4;
constexpr std::uint32_t H_UNK20A5 = 0x20A5;  // with 20AA: whether the look state sets his idle animation
constexpr std::uint32_t H_ITEM_FLAG = 0x20AA;
constexpr std::uint32_t H_ITEM_USE_LOCKED = 0x20AC;
constexpr std::uint32_t H_GRAVITY_MODE = 0x20B3;  // u8: 0 under normal gravity
constexpr std::uint32_t H_STICK = 0x229C;
constexpr std::uint32_t H_STICK_X = 0x1D20;  // the stick, -1 to 1
constexpr std::uint32_t H_STICK_Y = 0x1D24;
constexpr std::uint32_t H_PACK_DISABLED = 0x22D8;

constexpr std::uint32_t MOBY_STATE = 0x20;  // u8: the wrench's moby is 0 in hand, 10 thrown

constexpr std::uint32_t PAD_HIST_IDX = 0x18E;
constexpr std::uint32_t PAD_HELD = 0x1A0;
constexpr std::uint32_t PAD_PRESSED = 0x1A4;
constexpr std::uint32_t PAD_PREV_HELD = 0x1AC;
constexpr std::uint32_t PAD_HIST_BTN = 0x1E0;
constexpr int PAD_HIST_LEN = 30;

constexpr std::uint32_t L2 = 0x0001;
constexpr std::uint32_t R2 = 0x0002;
constexpr std::uint32_t L1 = 0x0004;
constexpr std::uint32_t R1 = 0x0008;
constexpr std::uint32_t CROSS = 0x0040;
constexpr std::uint32_t SQUARE = 0x0080;

// Hero states and control modes (rac1-decomp include/enums/hero_state.h).
constexpr int S_IDLE = 0x0;
constexpr int S_LOOK = 0x1;
constexpr int S_STOP = 0x3;  // the skid
constexpr int S_CROUCH = 0x4;
constexpr int S_JUMP = 0x7;
constexpr int S_RUN_JUMP = 0x9;
constexpr int S_HELI_LONG_JUMP = 0xA;
constexpr int S_FLIP = 0xB;
constexpr int S_THRUSTER_HIGH_JUMP = 0xD;
constexpr int S_DOUBLE_JUMP = 0xE;
constexpr int S_HELI_HIGH_JUMP = 0xF;
constexpr int S_THRUSTER_LONG_JUMP = 0x10;
constexpr int S_SWING = 0x13;
constexpr int S_THROW = 0x15;
constexpr int S_LOOK_RELEASE = 0x1E;
constexpr int S_OWN_STRAFE = 0x81;

constexpr int M_IDLE = 0, M_RUN = 1, M_FALL = 2, M_JUMP = 4, M_LAND = 5, M_ATTACK = 6,
              M_ITEM_WAIT = 8, M_CROUCH = 0xC;

constexpr int WRENCH = 8, HELI_PACK = 2, THRUSTER_PACK = 3;
constexpr int NOTHING = -2;          // no state starts
constexpr int NO_PACK = -1;          // no pack in hand
constexpr int THROW_WAIT = 45;       // ticks an L2 + Square waits for the wrench to come out
constexpr int L2_LATE = 6;           // ticks L2 may come after Square and still throw
constexpr int FLIGHT_WAIT = 20;      // ticks a press made while the wrench flies back waits for it
constexpr int SQUARE_HIDE_POLLS = 16;  // polls of Square hidden from the game while L2 is held
constexpr float LAND_SPEED_CUT = 0.4f;  // the game's cut of his ground speed from the 2nd landing tick

// The raw pad report (on_pad): a bit is clear while its button is held.
constexpr int RAW_L2 = 8, RAW_R1 = 11, RAW_SQUARE = 15;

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

// The swings L2 + Square cuts short with the throw.
bool swing_state(int st) {
    return st == S_SWING || st == S_THROW;
}

// The air states L2 + Square throws in: the jumps where Square would hyper-strike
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
        case S_HELI_LONG_JUMP:
        case S_FLIP:
        case S_THRUSTER_HIGH_JUMP:
        case S_HELI_HIGH_JUMP:
        case S_THRUSTER_LONG_JUMP:
            return true;
        default:
            return false;
    }
}

bool foot_mode(int mode) {
    switch (mode) {
        case M_IDLE:
        case M_RUN:
        case M_FALL:
        case M_JUMP:
        case M_LAND:
        case M_ATTACK:
        case M_ITEM_WAIT:
        case M_CROUCH:
            return true;
        default:
            return false;
    }
}

// ---- The mod's state ----

openrac::Mod* s_mod = nullptr;
const Disc* D = nullptr;
const omni_disc* s_timing = nullptr;  // the disc's row in data/addresses.h, for the tick the game runs at
Config s_cfg;
bool s_any = false;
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
std::vector<Hidden> s_square_hidden;  // Square presses hidden while L2 is held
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
bool s_l2_held = false, s_l2_was = false;
int s_l2_down = -1000;
bool s_r1_was = false, s_r1_pressed = false;
bool s_r1_held = false;     // R1 held on the pad (raw)
int s_r1_down = -1000;      // the tick R1 last went down
bool s_throw_r1 = false;    // the throw waiting is R1 + Square's (aimed along his facing)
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
    t.ft = get<float>(s_mod->relocate(s_timing->frame_time));
    t.ft2 = get<float>(s_mod->relocate(s_timing->frame_time_sq));
    t.fs2 = get<float>(s_mod->relocate(s_timing->frame_scale_sq));
    t.fs = get<float>(s_mod->relocate(s_timing->frame_scale));
    if (!(t.ft > 0.01f && t.ft < 0.04f) || !(t.ft2 > 0.0f) || !(t.fs2 > 0.0f)
        || !(t.fs > 0.5f && t.fs < 2.0f)) {
        return omni_tick_ntsc();
    }
    return t;
}

gaddr pad(std::uint32_t offset) {
    return D->pad + offset;
}

int wrap(int i) {
    return ((i % PAD_HIST_LEN) + PAD_HIST_LEN) % PAD_HIST_LEN;
}

int newest_slot() {
    return static_cast<int>(PAD_HIST_BTN) + 4 * wrap(get<int16_t>(pad(PAD_HIST_IDX)) - 1);
}

void say(const std::string& text) {
    if (s_cfg.trace) {
        s_mod->info(text);
    }
}

// ---- The pack jumps ----

// The pack's jump for R1 now, as the game's hero_handle_jump_press picks it (without the flip), or
// NO_PACK with no pack in hand.
int pack_jump() {
    const int pack = get<int32_t>(hero(H_PACK_STATE)) == 2 ? get<int32_t>(hero(H_PACK_ID)) : -1;
    const bool disabled = get<int16_t>(hero(H_PACK_DISABLED)) != 0;
    const bool heli = pack == HELI_PACK && !disabled && get<std::uint8_t>(D->items + HELI_PACK) != 0;
    const bool thruster = pack == THRUSTER_PACK && !disabled;
    const bool running = get<float>(hero(H_STICK)) > 0.7f
                         && get<float>(hero(H_FORWARD_SPEED)) > s_tick.ft * 0.9f;
    const float wall = get<float>(hero(H_WALL_DISTANCE));

    // The Heli-Pack's long jump: running, with room ahead (or a sloped wall).
    if (heli && running && (wall > 2.5f || get<float>(hero(H_WALL_PITCH)) < 0.785398185f)) {
        return S_HELI_LONG_JUMP;
    }

    // The Thruster-Pack's long jump, held back by its lockout.
    if (thruster && running && (wall > 2.5f || get<std::uint8_t>(hero(H_WALL_MOBY)) != 0)) {
        return get<int32_t>(hero(H_LONG_JUMP_LOCKOUT)) != 0 ? NOTHING : S_THRUSTER_LONG_JUMP;
    }

    // Otherwise each pack's high jump.
    if (thruster) {
        return S_THRUSTER_HIGH_JUMP;
    }
    if (heli) {
        return S_HELI_HIGH_JUMP;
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
    if (get<int32_t>(hero(H_STATE)) == s_fake.shown) {
        put<int32_t>(hero(H_STATE), s_fake.state);
        put<int32_t>(hero(H_STATE_TIMER), s_fake.timer);
        put<int32_t>(hero(H_CONTROL_MODE), s_fake.mode);
    }
    put<std::uint8_t>(hero(H_ITEM_FLAG), s_fake.flag);
    put<std::uint8_t>(hero(H_UNK20A5), s_fake.unk);
}

// Takes out of the press history what the mod added to it, and puts back what it hid.
void unpress() {
    if (s_jump_slot >= 0) {
        const gaddr a = D->pad + static_cast<std::uint32_t>(s_jump_slot);
        put<std::uint32_t>(a, get<std::uint32_t>(a) & ~CROSS);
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
    put<std::uint32_t>(pad(PAD_HELD), get<std::uint32_t>(pad(PAD_HELD)) | bits);
    put<std::uint32_t>(pad(PAD_PREV_HELD), get<std::uint32_t>(pad(PAD_PREV_HELD)) | bits);
    s_hidden = 0;
    s_look_hidden = 0;
}

// ---- The throw ----

// Whether the wrench is coming out (Square with a gun out): an L2 + Square waits for it.
bool wrench_coming() {
    return get<int32_t>(hero(H_ITEM_ID)) != WRENCH || get<int32_t>(hero(H_ITEM_STATE)) != 2
           || get<std::uint32_t>(hero(H_ITEM_MOBY)) == 0;
}

// Whether the wrench is out of his hand, flying back.
bool wrench_flying() {
    const std::uint32_t moby = get<std::uint32_t>(hero(H_ITEM_MOBY));
    return !wrench_coming() && moby != 0 && get<std::uint8_t>(moby + MOBY_STATE) != 0;
}

// Hides Square from the newest polls of the press history, so the game's own swing, hyper-strike
// and Square buffers don't take it while L2 is held. Only Square: the item in hand's own button
// (Circle for a gun) stays, since the guns that fire on a press (the Bomb Glove) read it from this
// history too. (No Crouch hid the item's button as well, which stopped them firing while strafing.)
void hide_square() {
    const std::uint32_t mask = SQUARE;
    const int next = get<int16_t>(pad(PAD_HIST_IDX));
    for (int i = 1; i <= SQUARE_HIDE_POLLS; ++i) {
        const int slot = static_cast<int>(PAD_HIST_BTN) + 4 * wrap(next - i);
        const gaddr a = D->pad + static_cast<std::uint32_t>(slot);
        const std::uint32_t bits = get<std::uint32_t>(a) & mask;
        if (bits != 0) {
            put<std::uint32_t>(a, get<std::uint32_t>(a) & ~bits);
            s_square_hidden.push_back({slot, bits});
        }
    }
}

// Whether an L2 + Square throw is waiting.
// L2 + Square (quick_throw) or R1 + Square (r1_combo), Square newly pressed and not yet used.
bool throw_waiting() {
    if (s_square_down == s_square_used || s_now - s_square_down > THROW_WAIT) {
        return false;
    }
    if (s_cfg.quick_throw && s_l2_held && s_l2_down <= s_square_down + L2_LATE) {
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
    const std::uint32_t moby = get<std::uint32_t>(hero(H_ITEM_MOBY));
    return get<int32_t>(hero(H_ITEM_ID)) == WRENCH && get<int32_t>(hero(H_ITEM_STATE)) == 2
           && moby != 0 && get<std::uint8_t>(moby + MOBY_STATE) == 0
           && (mode == M_IDLE || mode == M_RUN || air_throw_state(st) || swing_state(st))
           && get<std::uint8_t>(hero(H_ON_SLIP)) == 0
           && get<std::uint8_t>(hero(H_ITEM_USE_LOCKED)) == 0;
}

// ---- The smooth strafe landing ----

// Whether he is on a jump's landing ticks while strafing on L2, on normal ground and on foot.
bool strafe_landing() {
    return s_l2_held && landing_jump(get<int32_t>(hero(H_STATE)))
           && get<int32_t>(hero(H_RAIL_LAND)) != 0 && get<std::uint32_t>(hero(H_MOBY)) != 0
           && get<std::uint8_t>(hero(H_VEHICLE_MODE)) == 0 && get<int16_t>(hero(H_UNK308)) != 1
           && get<std::uint8_t>(hero(H_GRAVITY_MODE)) == 0;
}

float flat(float x, float y) {
    return std::sqrt(x * x + y * y);
}

// The first landing tick, before his movement reads it: his ground speed is his speed in the air.
void land_tick() {
    if (!s_cfg.keep_momentum || !strafe_landing()) {
        return;
    }
    const float air = flat(get<float>(hero(H_VELOCITY)), get<float>(hero(H_VELOCITY + 4)));
    if (air > get<float>(hero(H_GROUND_SPEED))) {
        put<float>(hero(H_GROUND_SPEED), air);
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
    if (st == S_JUMP || st == S_RUN_JUMP) {
        s_jump_air_speed = get<float>(hero(H_AIR_STICK_SPEED));
    } else if (st == S_DOUBLE_JUMP) {
        if (s_jump_air_speed > get<float>(hero(H_AIR_STICK_SPEED))) {
            put<float>(hero(H_AIR_STICK_SPEED), s_jump_air_speed);
        }
    } else {
        s_jump_air_speed = 0.0f;
    }
}

// UYA CHANGE (setting uya_stick): how far the stick counts as pushed. rac1 takes the stick's length
// (hero_switch_item.c, get_capped_hero_stick_magnitude); UYA takes the mean of the biggest axis and
// the length, capped at 1, so a diagonal reaches full sooner and a part push counts for more.
void uya_stick() {
    if (!s_cfg.uya_stick || get<std::uint8_t>(hero(H_VEHICLE_MODE)) != 0) {
        return;
    }
    const float stick = get<float>(hero(H_STICK));
    if (!(stick > 0.0f)) {
        return;  // the dead zone, or the d-pad's own push, stays the game's
    }
    const float x = std::fabs(get<float>(hero(H_STICK_X))), y = std::fabs(get<float>(hero(H_STICK_Y)));
    const float len = std::sqrt(x * x + y * y);
    if (!(len > 0.0f) || std::fabs(len - stick) > 0.05f) {
        return;  // not the analog stick's length (the d-pad, or another mod's value)
    }
    put<float>(hero(H_STICK), std::fmin(1.0f, (std::fmax(x, y) + len) * 0.5f));
}

// Whether he is on foot under normal gravity, where UYA's jump numbers apply.
bool normal_ground() {
    return get<std::uint32_t>(hero(H_MOBY)) != 0 && get<std::uint8_t>(hero(H_VEHICLE_MODE)) == 0
           && get<std::uint8_t>(hero(H_GRAVITY_MODE)) == 0;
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
    const float start = get<float>(hero(H_JUMP_HEIGHT_START));
    const float usual = st == S_JUMP ? 1.47f : 1.0f;
    if (std::fabs(start - usual) > 1e-3f) {
        return;
    }
    const uya_jump j = uya_jump_values(&s_tick);
    put<float>(hero(H_JUMP_HEIGHT), j.height);
    put<float>(hero(H_JUMP_HEIGHT_START), j.height);
    put<float>(hero(H_JUMP_HEIGHT_HELD), j.height_held);
    put<int16_t>(hero(H_JUMP_RAMP), static_cast<int16_t>(j.ramp));
    put<int32_t>(hero(H_TAKEOFF_FRAME), j.takeoff);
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
    return get<int32_t>(hero(H_PACK_STATE)) == 2 && get<int32_t>(hero(H_PACK_ID)) == 3
           && get<int16_t>(hero(H_PACK_DISABLED)) == 0;
}

// The landing trace: from each landing, a line a tick for 30 ticks.
void trace_landing() {
    if (s_cfg.trace) {
        const int st = get<int32_t>(hero(H_STATE));
        const int rail = get<int32_t>(hero(H_RAIL_LAND));
        if (rail != 0 && landing_jump(st) && s_trace_ticks == 0) {
            s_trace_ticks = 30;
            s_land_tick = 0;
        }
        if (s_trace_ticks > 0) {
            --s_trace_ticks;
            ++s_land_tick;
            const float ft = s_tick.ft;
            const float vx = get<float>(hero(H_VELOCITY)), vy = get<float>(hero(H_VELOCITY + 4));
            char line[320];
            std::snprintf(
                line, sizeof line,
                "land t%02d state %#x prev %#x rail %d L2 %d | ground %.2f flat %.2f target %.2f | "
                "move %4.0f face %4.0f stick %4.0f (%.2f) | fixed %d boost %.2f",
                s_land_tick, st, get<int32_t>(hero(H_PREV_STATE)), rail, s_l2_held ? 1 : 0,
                get<float>(hero(H_GROUND_SPEED)) / ft, get<float>(hero(H_FLAT_SPEED)) / ft,
                get<float>(hero(H_TARGET_SPEED)) / ft, std::atan2(vy, vx) * 57.29578f,
                get<float>(hero(H_FACING)) * 57.29578f, get<float>(hero(H_MOVE_YAW)) * 57.29578f,
                get<float>(hero(H_STICK)), s_land_fixed, s_land_boost / ft
            );
            s_mod->info(line);
        }
    }
    s_land_fixed = 0;
    s_land_boost = 0.0f;
}

// With Triangle held (the quick select open), his stick is let go before he moves: the stick picks
// the weapon. The game blanks the stick for him only while the selector's closing timer runs
// (update_hud_item_selector_selection_and_visibility sets the pad's mode 2), so turning the stick
// round the ring moved him in short runs.
void quick_select_still() {
    if ((get<std::uint32_t>(pad(PAD_HELD)) & 0x10u) == 0 || get<std::uint8_t>(hero(H_VEHICLE_MODE)) != 0) {
        return;
    }
    put<float>(hero(H_STICK), 0.0f);
    put<float>(hero(H_STICK_X), 0.0f);
    put<float>(hero(H_STICK_Y), 0.0f);
}

// The hook point of his movement: the parts before it, and the double jump's push after it.
template <class Original>
void update_movement(Original original) {
    s_tick = read_tick();
    const int st = get<int32_t>(hero(H_STATE));
    const bool first = st != s_last_state || get<int32_t>(hero(H_STATE_TIMER)) == 0;
    s_last_state = st;
    s_push_pending = false;
    s_slam_pending = false;

    if (get<std::uint32_t>(hero(H_MOBY)) != 0) {
        quick_select_still();
        uya_stick();
        double_jump_speed(st);
        land_tick();
        uya_jump_entry(st, first);
        s_air_steer_on = s_cfg.uya_air_steer && air_steer_state(st) && normal_ground();

        // The double jump's push: his speed before rac1's, and his height above the takeoff.
        if (st == S_DOUBLE_JUMP && uya_jumps_now() && normal_ground() && !rac1_full_push()
            && get<int32_t>(hero(H_STATE_TIMER))
                   < omni_g1_ticks(G1_DOUBLE_JUMP_PUSH_TICKS, &s_tick)) {
            s_push_pending = true;
            s_push_vz = get<float>(hero(H_VELOCITY + 8));
            s_push_d = get<float>(hero(H_POS_Z)) - get<float>(hero(H_TAKEOFF_Z));
        }

        // The hyper-strike (0x14): its speed and tick now, for Up Your Arsenal's tick counts.
        if (s_cfg.uya_slam && st == 0x14 && normal_ground()) {
            s_slam_pending = true;
            s_push_vz = get<float>(hero(H_VELOCITY + 8));
            s_slam_timer = get<int32_t>(hero(H_STATE_TIMER));
            s_slam_ground = get<float>(hero(H_GROUND_DISTANCE));
        }
    }

    original();
    s_air_steer_on = false;

    if (s_push_pending && get<int32_t>(hero(H_STATE)) == S_DOUBLE_JUMP) {
        const float extra = uya_double_jump_extra(s_push_vz, s_push_d, &s_tick);
        if (extra != 0.0f) {
            put<float>(hero(H_VELOCITY + 8), get<float>(hero(H_VELOCITY + 8)) + extra);
        }
    }
    s_push_pending = false;

    if (s_slam_pending && get<int32_t>(hero(H_STATE)) == 0x14) {
        const float extra = uya_slam_extra(s_push_vz, s_slam_timer, s_slam_ground, &s_tick);
        if (extra != 0.0f) {
            put<float>(hero(H_VELOCITY + 8), get<float>(hero(H_VELOCITY + 8)) + extra);
        }
    }
    s_slam_pending = false;
}

// The double jump's other tests (hero_item_input_and_hud.c), but for the item animation: in a
// jump (7, 9, 0xD, 0xF), firing, still allowed one, 14 ticks into it, and not yet past the top
// (or well off the ground).
bool fire_double_jump_ok() {
    const int st = get<int32_t>(hero(H_STATE));
    if (st != 0x7 && st != 0x9 && st != 0xD && st != 0xF) {
        return false;
    }
    if (get<std::uint8_t>(hero(H_ITEM_ANIM)) == 0 || get<std::uint8_t>(hero(H_CAN_DOUBLE_JUMP)) == 0) {
        return false;
    }
    if (static_cast<float>(get<int32_t>(hero(H_STATE_TIMER))) <= 14.0f / std::fmax(s_tick.fs, 0.5f)) {
        return false;
    }
    if (get<int32_t>(hero(H_RAIL_LAND)) != 0
        || (get<std::uint8_t>(hero(H_SLIP_GROUND)) != 0 && get<float>(hero(H_GROUND_DISTANCE)) < 0.4f)) {
        return false;
    }
    return get<int16_t>(hero(H_PAST_APEX)) == 0 || get<float>(hero(H_GROUND_DISTANCE)) > 0.7f;
}

// X pressed in the newest n polls of the press history, as the game's pad_pressed_within.
bool x_pressed_within(int n) {
    const int next = get<int16_t>(pad(PAD_HIST_IDX));
    for (int i = 1; i <= n && i <= PAD_HIST_LEN; ++i) {
        const int slot = static_cast<int>(PAD_HIST_BTN) + 4 * ((((next - i) % PAD_HIST_LEN) + PAD_HIST_LEN) % PAD_HIST_LEN);
        if (get<std::uint32_t>(pad(static_cast<std::uint32_t>(slot))) & 0x40u) {
            return true;
        }
    }
    return false;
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
    if (!s_cfg.fire_double_jump || s_anim_hidden || !fire_double_jump_ok()) {
        return;
    }
    const int n = std::clamp(get<int32_t>(hero(H_STATE_TIMER)) - 4, 2, 30);
    if (!x_pressed_within(n)) {
        return;
    }
    s_anim_saved = get<std::uint8_t>(hero(H_ITEM_ANIM));
    put<std::uint8_t>(hero(H_ITEM_ANIM), 0);
    const std::uint32_t mask = get<std::uint32_t>(hero(H_ITEM_MASK));
    const std::uint32_t held = get<std::uint32_t>(pad(PAD_HELD));
    const std::uint32_t pressed = get<std::uint32_t>(pad(PAD_PRESSED));
    s_fire_held_hidden = held & mask;
    s_fire_pressed_hidden = pressed & mask;
    put<std::uint32_t>(pad(PAD_HELD), held & ~mask);
    put<std::uint32_t>(pad(PAD_PRESSED), pressed & ~mask);
    s_anim_hidden = true;
}

void fire_jump_restore() {
    if (!s_anim_hidden) {
        return;
    }
    s_anim_hidden = false;
    put<std::uint32_t>(pad(PAD_HELD), get<std::uint32_t>(pad(PAD_HELD)) | s_fire_held_hidden);
    put<std::uint32_t>(pad(PAD_PRESSED), get<std::uint32_t>(pad(PAD_PRESSED)) | s_fire_pressed_hidden);
    s_fire_held_hidden = s_fire_pressed_hidden = 0;
    if (get<std::uint8_t>(hero(H_ITEM_ANIM)) == 0) {
        put<std::uint8_t>(hero(H_ITEM_ANIM), s_anim_saved);
    }
    if (get<int32_t>(hero(H_STATE)) == S_DOUBLE_JUMP) {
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
    if (s_cfg.fire_double_jump && asked == S_HELI_GLIDE && fire_double_jump_ok()) {
        s_entering = true;
        const int32_t r = original(S_DOUBLE_JUMP, force);
        s_entering = false;
        say("double jump while firing");
        return r;
    }

    // R1 never crouches.
    if (asked == S_CROUCH && s_hidden != 0) {
        return 0;
    }

    // Landing from a jump with the stick let go, rac1 skids (STOP, animation 5) when he lands
    // faster than 3 u/s (update_hero_locomotion_state); with momentum kept he always does. He
    // stands instead, his slide cut to 1.5 u/s as when he stops running. 0 back tells the caller
    // the stop didn't happen, so it sets no skid animation.
    if (s_cfg.keep_momentum && asked == S_STOP && landing_jump(get<int32_t>(hero(H_STATE)))
        && get<float>(hero(H_STICK)) <= 0.3f) {
        s_entering = true;
        original(S_IDLE, 1);
        s_entering = false;
        const float cut = 1.5f * s_tick.ft;
        float m[3], len = 0.0f;
        for (int i = 0; i < 3; ++i) {
            m[i] = get<float>(hero(H_MOMENTUM + 4 * i));
            len += m[i] * m[i];
        }
        len = std::sqrt(len);
        if (len > cut) {
            for (int i = 0; i < 3; ++i) {
                put<float>(hero(H_MOMENTUM + 4 * i), m[i] * cut / len);
            }
        }
        if (get<float>(hero(H_GROUND_SPEED)) > cut) {
            put<float>(hero(H_GROUND_SPEED), cut);
        }
        say("landing: no skid, standing");
        return 0;
    }

    // The jump R1 asked for is the pack's.
    if (s_r1_jump && (asked == S_JUMP || asked == S_RUN_JUMP)) {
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
    D = nullptr;
    for (const Disc& disc : k_discs) {
        if (mod.version() == disc.version) {
            D = &disc;
        }
    }
    s_cfg = config;

    // Every piece of state is reset, since the load test loads the mod several times.
    s_real = s_hidden = s_look_hidden = 0;
    s_jump_slot = s_square_slot = -1;
    s_square_bits = 0;
    s_square_hidden.clear();
    s_r1_jump = s_entering = false;
    s_fake = Fake{};
    s_now = 0;
    s_l2_held = s_l2_was = s_r1_was = s_r1_pressed = s_square_was = false;
    s_r1_held = s_throw_r1 = false;
    s_r1_down = -1000;
    s_l2_down = s_square_down = s_square_used = -1000;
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
    s_any = D != nullptr && (buttons || movement);
    if (!s_any) {
        return false;
    }
    s_timing = nullptr;
    for (const omni_disc& disc : k_omni_discs) {
        if (std::strcmp(disc.version, D->version) == 0) {
            s_timing = &disc;
        }
    }
    if (s_timing == nullptr) {
        s_any = false;
        return false;
    }
    s_tick = omni_tick_ntsc();

    // The raw reports of the first pad: L2 held, and R1 and Square just pressed.
    mod.on_pad([](int port, std::uint8_t* report, int size) {
        if (port != 0 || size < 2) {
            return;
        }
        const unsigned word = static_cast<unsigned>(report[0]) | (static_cast<unsigned>(report[1]) << 8);
        s_l2_held = ((word >> RAW_L2) & 1u) == 0;
        const bool r1 = ((word >> RAW_R1) & 1u) == 0;
        const bool square = ((word >> RAW_SQUARE) & 1u) == 0;
        if (s_l2_held && !s_l2_was) {
            s_l2_down = s_now;
        }
        if (r1 && !s_r1_was) {
            s_r1_pressed = true;
            s_r1_down = s_now;
        }
        s_r1_held = r1;
        if (square && !s_square_was) {
            s_square_down = s_now;
        }
        s_l2_was = s_l2_held;
        s_r1_was = r1;
        s_square_was = square;
    });

    if (buttons) {
        // After his whole update (the game has picked his state): his real state comes back.
        mod.hook<hp::Hero_Update>([](auto original) {
            // Under the lock camera the whole tick (the aimed L2 + Square throw too) reads its
            // angles.
            original();
            unfake();
            unpress();
            fire_jump_restore();
        });
    } else if (s_cfg.fire_double_jump) {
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

    if (movement) {
        mod.hook<hp::Hero_UpdateMovement>([](auto original) { update_movement(original); });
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
    s_real = get<std::uint32_t>(pad(PAD_HELD)) & (R1 | R2);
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

    if (get<std::uint32_t>(hero(H_MOBY)) == 0 || get<std::uint8_t>(hero(H_VEHICLE_MODE)) != 0) {
        s_square_used = s_square_down;
        return;
    }
    const int mode = get<int32_t>(hero(H_CONTROL_MODE));
    const int st = get<int32_t>(hero(H_STATE));
    const bool magnet = get<int16_t>(hero(H_UNK308)) == 1;
    const bool air_throw = air_throw_state(st);
    if ((!foot_mode(mode) && !air_throw) || st == S_OWN_STRAFE) {
        return;
    }

    // R1 and R2 never crouch (but on magnetic ground with the Magneboots).
    if ((s_cfg.no_crouch || s_cfg.r1_combo) && !magnet && foot_mode(mode)) {
        const std::uint32_t held = get<std::uint32_t>(pad(PAD_HELD));
        const std::uint32_t bits = held & s_real;
        if (bits != 0) {
            put<std::uint32_t>(pad(PAD_HELD), held & ~bits);
            s_hidden = bits;
        }
    }

    if (s_cfg.quick_throw || s_cfg.r1_combo) {
        // While L2 (or, with r1_combo, R1) is held, Square is the throw's alone: the game doesn't
        // see it.
        if (((s_cfg.quick_throw && s_l2_held) || (s_cfg.r1_combo && s_r1_held)) && !magnet) {
            hide_square();
        }

        // L2 + Square: the wrench thrown as in first person, once it is out and ready.
        if (throw_waiting() && !magnet && wrench_ready(mode, st)) {
            s_square_used = s_square_down;
            const bool swing = swing_state(st);
            const int shown = swing ? S_LOOK_RELEASE : S_LOOK;
            s_fake.on = true;
            s_fake.shown = shown;
            s_fake.state = st;
            s_fake.timer = get<int32_t>(hero(H_STATE_TIMER));
            s_fake.mode = mode;
            s_fake.flag = get<std::uint8_t>(hero(H_ITEM_FLAG));
            s_fake.unk = get<std::uint8_t>(hero(H_UNK20A5));
            // In a jump or a swing he is shown standing too: the look state's throw is taken only
            // there.
            if (air_throw || swing) {
                put<int32_t>(hero(H_CONTROL_MODE), M_IDLE);
            }
            put<int32_t>(hero(H_STATE), shown);
            // In a swing, with L1/L2 hidden, the look release sends him to idle after the throw.
            if (swing) {
                const std::uint32_t held = get<std::uint32_t>(pad(PAD_HELD));
                s_look_hidden = held & (L1 | L2);
                put<std::uint32_t>(pad(PAD_HELD), held & ~s_look_hidden);
            }
            put<int32_t>(hero(H_STATE_TIMER), 1000);  // past the look state's 20 ticks
            put<std::uint8_t>(hero(H_ITEM_FLAG), 1);  // so the look state sets no animation
            put<std::uint8_t>(hero(H_UNK20A5), 0);
            // The game takes Square within 7 polls: shown in the newest, in case it waited longer.
            s_square_bits = get<std::uint32_t>(hero(H_ITEM_MASK));
            if (s_square_bits == 0) {
                s_square_bits = SQUARE;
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
        if (s_r1_held && !magnet
            && (mode == M_IDLE || mode == M_RUN || mode == M_LAND || mode == M_ATTACK)
            && pack_jump() != NO_PACK) {
            s_r1_jump = true;
        }
        return;
    }

    // R1 pressed on the ground with a pack: X is shown to the game, and its jump becomes the pack's.
    if (s_cfg.no_crouch && pressed && !magnet
        && (mode == M_IDLE || mode == M_RUN || mode == M_LAND || mode == M_ATTACK)) {
        if (pack_jump() != NO_PACK) {
            s_jump_slot = newest_slot();
            const gaddr a = D->pad + static_cast<std::uint32_t>(s_jump_slot);
            put<std::uint32_t>(a, get<std::uint32_t>(a) | CROSS);
            s_r1_jump = true;
        }
    }
}

float planar_angle(float angle) {
    if (!s_any || !strafe_landing()) {
        return angle;
    }
    // Landing while strafing, Up Your Arsenal moves him along the strafe's heading, the stick's
    // way (hero_update_state's jump case), where rac1 moves him along his facing, which is the
    // camera's. With momentum kept, also at his whole ground speed (the game puts its cut speed
    // back itself after the call); otherwise at the cut, as in both games.
    if (!s_cfg.keep_momentum) {
        return get<float>(hero(H_MOVE_YAW));
    }
    if (get<int32_t>(hero(H_RAIL_LAND)) > 1) {
        put<float>(hero(H_GROUND_SPEED), get<float>(hero(H_GROUND_SPEED)) / LAND_SPEED_CUT);
    }
    ++s_land_fixed;
    return get<float>(hero(H_MOVE_YAW));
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
