// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls's own parts (extras.h): the no-crouch, throw, landing, double-jump and stick parts.
//
// Each tick, after Ratchet's motion update and before the game picks his next state:
//   * the crouch buttons are taken out of the pad's held buttons, so the game never picks the crouch.
//   * Stance just pressed: a jump press is shown to the game for that tick, and the jump it then asks for
//     (enter_move_state) becomes the pack's long or high jump.
//   * Wrench pressed for a throw (the Strafe throw, strafe_throw.h, or the Stance throw,
//     stance_throw.h), the wrench ready: it lets go at once, the way both share (wrench_throw.h). His
//     real state goes back as soon as the game asks for another state, or after his update.
//   * Before the next pad poll, every button change is put back.
// On magnetic ground with the Magneboots, the crouch button crouches as before.
//
// Before his movement (hero_update_movement):
//   * the enhanced moves' parts (enhanced_moves.h): the stick push, momentum, the jumps, the air steering;
//   * the game's crouch throw playing a standing Stance throw (stance_throw.h).
// After it, the enhanced moves' double jump push and the hyper-strike's rise and fall.
#include "rac1/extras.h"

#include <cstdint>
#include <cstdio>
#include <vector>

#include "openrac/games/rac1.hpp"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/connect.h"
#include "rac1/enhanced_moves.h"
#include "rac1/game_access.h"
#include "rac1/glide_hold.h"
#include "rac1/grapple_quiet.h"
#include "rac1/stance_throw.h"
#include "rac1/strafe_input.h"
#include "rac1/strafe_throw.h"
#include "rac1/tags.h"
#include "rac1/wrench_throw.h"
#include "rac1/move/pad.h"
#include "rac1/move/wrench.h"

namespace omni_controls::rac1::extras {

namespace {

using openrac::gaddr;
using game::hero_at;
using game::on_foot_mode;
using game::pad_at;
using game::peek;
using game::poke;
using game::read_tick;
namespace hp = openrac::rac1;

// (Where things sit in game memory, his states and his control modes: data/memory.h and
// data/rac1_numbers.h, shared by every file.)

constexpr int NO_PACK = -1;          // no pack in hand
constexpr int NOTHING = -2;          // no state starts (the Thruster-Pack's long jump in the game's wait)
constexpr int THROW_WAIT = 45;       // ticks a throw's Wrench press waits for the wrench to come out
constexpr int FLIGHT_WAIT = 20;      // ticks a press made while the wrench flies back waits for it
constexpr int SQUARE_HIDE_POLLS = 16;  // polls of Square hidden from the game while a throw's button is held

// The raw pad report (on_pad): a bit is clear while its button is held.

// The swings strafe + Square cuts short with the throw.
bool swing_state(int st) {
    return st == G1_STATE_WRENCH_COMBO || st == G1_STATE_CROUCH_SWING;
}

// The air states strafe + Square throws in: the jumps where Square would hyper-strike
// (process_hero_equipped_item_input), and the long and high jumps.
bool air_throw_state(int st) {
    switch (st) {
        case G1_STATE_FALL:
        case G1_STATE_JUMP:
        case G1_STATE_PACK_GLIDE:
        case G1_STATE_RUN_JUMP:
        case G1_STATE_DOUBLE_JUMP:
        case G1_STATE_WALL_JUMP:
        case G1_STATE_ITEM_RELEASE_FALL:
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

// ---- The mod's state ----

Config s_cfg;
bool s_any = false;             // any part is on
bool s_landing_steers = false;  // planar_angle's landing: with any button or movement part on
omni_tick s_tick{};

// What the mod changed this tick, to put back.
std::uint32_t s_real = 0;    // the crouch buttons the player holds, read after each poll
std::uint32_t s_hidden = 0;  // the crouch buttons taken out of pad_held
int s_jump_slot = -1;        // the history slot a jump press was added to for Stance's jump
struct Hidden {
    int slot;
    std::uint32_t bits;
};
std::vector<Hidden> s_square_hidden;  // Square presses hidden while the strafe button is held
bool s_stance_jump = false;               // the jump the game asks for this tick is Stance's
bool s_entering = false;

// Buttons seen in the raw reports, and when (in ticks).
int s_now = 0;
bool s_strafe_held = false, s_strafe_was = false;  // strafing asked by the player (strafe_input.h)
int s_strafe_down = -1000;
bool s_stance_was = false, s_stance_pressed = false;
bool s_stance_held = false;     // Stance held on the pad (raw)
int s_stance_down = -1000;      // the tick Stance last went down
bool s_throw_stance = false;    // the throw waiting is the Stance throw's (else the Strafe throw's)
bool s_movement_on = false; // the movement parts are on (update_movement's own work)
// What each hook does now (connect.h: all taken at the start, each asking these; set by load).
bool s_want_enter = false;           // Hero_EnterMoveState
bool s_want_movement = false;        // Hero_UpdateMovement
bool s_want_steer = false;           // Hero_SteerPlanarVelocity (UYA air steering)
bool s_square_was = false;
int s_square_down = -1000;  // the tick Square last went down
int s_square_used = -1000;  // the Square press that already threw

// Movement.
int s_last_state = -1;          // the state of the last movement tick (its first tick: the jumps)

// ---- Game memory (game_access.h) ----

// The press history's buttons `back` polls before the next one the game writes (1 = the newest), as a place in
// the pad (what s_jump_slot and Hidden::slot keep).
int ring_buttons(int back) {
    return static_cast<int>(OMNI_PAD_HIST_BTN) + 4 * game::ring_slot(back);
}

int newest_slot() {
    return ring_buttons(1);
}

void say(const std::string& text) {
    if (s_cfg.trace) {
        game::mod().info(text);
    }
}

// ---- The pack jumps ----

// The pack's jump for Stance now, or NO_PACK with no pack in hand. The game's hero_handle_jump_press
// gives the long jump only when he is already moving forward (over 0.9 a second) with room ahead
// (no wall within 2.5, or a sloped wall for the Heli-Pack, a moving object for the Thruster-Pack),
// so running into a wall or stuck on an edge gave the pack's high jump. Here the left stick pushed
// is enough, wall or not (the player's choice): he long-jumps the way he's pushing.
int pack_jump() {
    const int pack = peek<int32_t>(hero_at(OMNI_HERO_PACK_STATE)) == G1_PACK_ON ? peek<int32_t>(hero_at(OMNI_HERO_PACK_ID)) : -1;
    const bool disabled = peek<int16_t>(hero_at(OMNI_HERO_PACK_DISABLED)) != 0;
    const bool heli = pack == G1_ITEM_HELI_PACK && !disabled && peek<std::uint8_t>(game::disc().item_available + G1_ITEM_HELI_PACK) != 0;
    const bool thruster = pack == G1_ITEM_THRUSTER_PACK && !disabled;
    const bool pushing = peek<float>(hero_at(OMNI_HERO_STICK)) > 0.7f;

    // The Heli-Pack's long jump: the stick pushed.
    if (heli && pushing) {
        return G1_STATE_PACK_JUMP;
    }

    // The Thruster-Pack's long jump: the same. The game holds it back by a wait of its own (OMNI_HERO_LONG_JUMP_LOCKOUT);
    // not here (owner, 1.2.653: it chains on landing as the Heli-Pack's does. Until then a press in the wait was
    // refused, and could come out as a plain hop).
    // With Responsive movement off (pack_no_wait), the game's wait holds: a press in it starts nothing, as until 1.2.652.
    if (thruster && pushing) {
        return !s_cfg.pack_no_wait && peek<int32_t>(hero_at(OMNI_HERO_LONG_JUMP_LOCKOUT)) != 0 ? NOTHING : G1_STATE_PACK_LONG_JUMP;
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

// The crouch buttons taken out of the held buttons for this tick (put back by unhide).
void hide_crouch() {
    const std::uint32_t held = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD));
    const std::uint32_t bits = held & s_real;
    if (bits != 0) {
        poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), held & ~bits);
        s_hidden = bits;
    }
}

// Whether the button held now makes Jump on the ground the pack's jump: Ready held (Crouch: Ready).
bool pack_jump_held() {
    return s_cfg.stance_combo && stance_moves();
}

// ---- Putting back what was changed ----

// Gives Ratchet his real state back after a throw showed the game another (wrench_throw.h).
void unfake() {
    wrench_throw::put_back();
}

// Takes out of the press history what the mod added to it, and puts back what it hid.
void unpress() {
    if (s_jump_slot >= 0) {
        const gaddr a = pad_at(static_cast<std::uint32_t>(s_jump_slot));
        poke<std::uint32_t>(a, peek<std::uint32_t>(a) & ~G1_BUTTON_JUMP);
        s_jump_slot = -1;
    }
    wrench_throw::take_press();
    for (auto it = s_square_hidden.rbegin(); it != s_square_hidden.rend(); ++it) {
        const gaddr a = pad_at(static_cast<std::uint32_t>(it->slot));
        poke<std::uint32_t>(a, peek<std::uint32_t>(a) | it->bits);
    }
    s_square_hidden.clear();
    s_stance_jump = false;
}

// Puts the hidden crouch buttons (and a swing throw's look buttons) back, in pad_held and its last copy.
void unhide() {
    const std::uint32_t bits = s_hidden | wrench_throw::take_hidden_look();
    if (bits == 0) {
        return;
    }
    poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) | bits);
    poke<std::uint32_t>(pad_at(OMNI_PAD_PREV_HELD), peek<std::uint32_t>(pad_at(OMNI_PAD_PREV_HELD)) | bits);
    s_hidden = 0;
}

// ---- The throws ----
// The Strafe throw (strafe_throw.h) and the Stance throw (stance_throw.h) each have their own file;
// what they share is wrench_throw.h. Here: the pad they read, which one a Wrench press is, and when.

// Hides Square from the newest polls of the press history, so the game's own swing, hyper-strike
// and Square buffers don't take it while the strafe button is held. Only Square: the item in hand's own button
// (Circle for a gun) stays, since the guns that fire on a press (the Bomb Glove) read it from this
// history too. (No Crouch hid the item's button as well, which stopped them firing while strafing.)
void hide_square() {
    const std::uint32_t mask = G1_BUTTON_WRENCH;
    for (int i = 1; i <= SQUARE_HIDE_POLLS; ++i) {
        const int slot = ring_buttons(i);
        const gaddr a = pad_at(static_cast<std::uint32_t>(slot));
        const std::uint32_t bits = peek<std::uint32_t>(a) & mask;
        if (bits != 0) {
            poke<std::uint32_t>(a, peek<std::uint32_t>(a) & ~bits);
            s_square_hidden.push_back({slot, bits});
        }
    }
}

// Whether the way to play asks for a block now (modes.h): always, or while the strafe's button is held
// (the raw report: this file reads it before the game's pad poll).
bool block_asked(modes::OnWhen when) { return modes::asked(when, s_strafe_held); }

// The pad's presses, for the throws' "when it fires".
wrench_throw::Presses presses() {
    wrench_throw::Presses p;
    p.square_down = s_square_down;
    p.strafe_held = s_strafe_held;
    p.strafe_down = s_strafe_down;
    p.stance_held = s_stance_held;
    p.stance_down = s_stance_down;
    return p;
}

// Whether a throw is waiting: Square newly pressed and not yet used, for the Strafe throw (first) or
// the Stance throw (s_throw_stance says which).
bool throw_waiting() {
    if (s_square_down == s_square_used || s_now - s_square_down > THROW_WAIT) {
        return false;
    }
    const wrench_throw::Presses p = presses();
    if (strafe_throw::asked(p)) {
        s_throw_stance = false;
        return true;
    }
    if (stance_throw::asked(p)) {
        s_throw_stance = true;
        return true;
    }
    return false;
}

// Whether the game's item code would take Square for the wrench now, with him standing, running,
// or shown standing in a jump or a swing.
bool wrench_ready(int mode, int st) {
    const std::uint32_t moby = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    return omni_wrench_in_hand(peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)), peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)), moby)
           && peek<std::uint8_t>(moby + OMNI_MOBY_STATE) == 0
           && (mode == G1_MODE_IDLE || mode == G1_MODE_RUN || air_throw_state(st) || swing_state(st))
           && peek<std::uint8_t>(hero_at(OMNI_HERO_ON_SLIP)) == 0
           && peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_USE_LOCKED)) == 0;
}

// ---- The smooth strafe landing ----

// Whether he is on a jump's landing ticks while strafing (the movement block asked for), on normal
// ground and on foot.
bool strafe_landing() {
    const int st = peek<int32_t>(hero_at(OMNI_HERO_STATE));
    // (The flip too, with flip_landing: UYA lands it along the strafe's heading as its jumps.)
    return block_asked(s_cfg.modes.movement)
           && (enhanced_moves::landing_jump(st) || (s_cfg.flip_landing && st == G1_STATE_HIGH_JUMP))
           && peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) != 0 && peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0
           && peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) == 0 && peek<int16_t>(hero_at(OMNI_HERO_UNK308)) != 1
           && peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) == 0;
}

// ---- His movement: the enhanced moves' parts (enhanced_moves.h) ----

// Hook: rac1.player.steer_planar_velocity (UYA's air steering, enhanced_moves.h).
template <class Original>
void steer_planar(Original original, float step) {
    original(enhanced_moves::air_steer_step(step, s_tick));
}

// ("Keep moving in Quick Select", 1.2.501-1.2.526, removed in 1.2.527: the Quick Select behaves as in the
// original game. Its code: removed-features/quick_select_keep_moving/.)

// The hook point of his movement: the enhanced moves' parts before it and after it (enhanced_moves.h), and the
// standing Stance throw's.
template <class Original>
void update_movement(Original original) {
    s_tick = read_tick();
    const int st = peek<int32_t>(hero_at(OMNI_HERO_STATE));
    const bool first = st != s_last_state || peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) == 0;
    s_last_state = st;
    const bool on = s_movement_on && peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0;
    enhanced_moves::before_movement(st, on, first, on && strafe_landing(), s_tick);

    // The game's crouch throw playing a standing Stance throw: its own release skipped (stance_throw.h).
    stance_throw::before_movement(st);

    original();
    stance_throw::after_movement();
    enhanced_moves::after_movement(s_tick);
}

// The Bomb Glove throws in the double jump (owner 1.2.213-1.2.214). The glove's fire refuses in the air (mode 4)
// unless hero +0x4AC is set (L00 0x228FF4), which the double jump leaves 0; it is shown as 1 for his transitions
// alone (where the item input runs) and put back after, unless the game changed it. Nothing else reads it.
bool s_air_throw_hidden = false;
std::int16_t s_air_throw_saved = 0;

void hide_air_throw_block() {
    if (!s_cfg.double_jump_throw || s_air_throw_hidden
        || peek<int32_t>(hero_at(OMNI_HERO_STATE)) != G1_STATE_DOUBLE_JUMP) {
        return;
    }
    s_air_throw_saved = peek<std::int16_t>(hero_at(OMNI_HERO_AIR_THROW_OK));
    if (s_air_throw_saved != 0) {
        return;
    }
    poke<std::int16_t>(hero_at(OMNI_HERO_AIR_THROW_OK), 1);
    s_air_throw_hidden = true;
}

void restore_air_throw_block() {
    if (!s_air_throw_hidden) {
        return;
    }
    s_air_throw_hidden = false;
    if (peek<std::int16_t>(hero_at(OMNI_HERO_AIR_THROW_OK)) == 1) {
        poke<std::int16_t>(hero_at(OMNI_HERO_AIR_THROW_OK), s_air_throw_saved);
    }
}

}  // namespace

void fire_jump_hide() {
    if (!s_any) {
        return;
    }
    enhanced_moves::throw_gives_way();
    enhanced_moves::water_jump_moves(s_tick);
    enhanced_moves::long_jump_strike(s_tick);
    hide_air_throw_block();
    enhanced_moves::hide_firing_for_double_jump(s_tick);
}

void fire_jump_restore() {
    restore_air_throw_block();
    enhanced_moves::restore_firing();
}

namespace {

// The game's jump straight out of a landing, with Ready's jump on (stance_combo) and Ready held. Landing in a jump
// state with Jump pressed in the last 8 ticks, the game jumps again in that same tick, from inside the jump state
// (the decomp's hero_items_and_hud.c, `rail_land_frames != 0` ... HERO_STATE_JUMP): before after_motion_input has
// seen him on the ground, so s_stance_jump is not set and the jump came out plain, a small hop (1.2.656; the owner
// met it chaining the Thruster-Pack's long jump. The Heli-Pack's long jump lands through the stop state, so its next
// jump was always the ground's).
bool landing_rebound() {
    return s_cfg.pack_landing_jump && pack_jump_held() && peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) != 0
           && peek<int16_t>(hero_at(OMNI_HERO_UNK308)) != 1;
}

// UYA's flip out of a landing (1.2.673): strafing with the stick pushed (the tag FlipOnLanding, game.cpp), a Jump the
// game takes on a landing tick, from inside the jump or the flip, is the next flip at once (UYA's
// hero transitions; the first game jumps plain there, and the mod's own flip waited for the run, two ticks on).
bool s_landing_flipped = false;

bool landing_flip() {
    const int st = peek<int32_t>(hero_at(OMNI_HERO_STATE));
    return s_cfg.landing_flip && peek<int32_t>(hero_at(OMNI_HERO_RAIL_LAND)) != 0 && peek<int16_t>(hero_at(OMNI_HERO_UNK308)) != 1
           && (enhanced_moves::landing_jump(st) || st == G1_STATE_HIGH_JUMP) && tags::has(tags::Tag::FlipOnLanding);
}

// The game's state changes: Stance's jump becomes the pack's, and Stance never crouches.
template <class Original>
int32_t enter_move_state(Original original, int32_t asked, int32_t force) {
    if (s_entering) {
        return original(asked, force);
    }

    // While shown the look state, the game is given his real state first.
    unfake();

    // The grapple's fire state refused: the rope still starts (grapple_quiet.h).
    if (asked == G1_STATE_GRAPPLE_FIRED && grapple_quiet::refuse()) {
        return 0;
    }

    // Double jump while firing (enhanced_moves.h): asked for the glide while firing, he double jumps instead.
    if (enhanced_moves::double_jump_instead(asked, s_tick)) {
        s_entering = true;
        const int32_t r = original(G1_STATE_DOUBLE_JUMP, force);
        s_entering = false;
        say("double jump while firing");
        return r;
    }

    // Stance never crouches.
    if (asked == G1_STATE_CROUCH && s_hidden != 0) {
        return 0;
    }

    // Landing from a jump with the stick let go, with momentum kept (enhanced_moves.h): he stands instead of
    // skidding. 0 back tells the caller the stop didn't happen, so it sets no skid animation.
    if (enhanced_moves::stands_on_landing(asked)) {
        s_entering = true;
        original(G1_STATE_IDLE, 1);
        s_entering = false;
        enhanced_moves::cut_landing_slide(s_tick);
        return 0;
    }

    // The glide needs Jump held a moment (glide_hold.h): tapping fast, the game's ask is refused; it asks again
    // every tick.
    if (glide_hold::refuse(asked)) {
        return 0;
    }

    // The jump Stance asked for is the pack's.
    if ((s_stance_jump || landing_rebound()) && (asked == G1_STATE_JUMP || asked == G1_STATE_RUN_JUMP)) {
        s_stance_jump = false;
        const int to = pack_jump();
        if (to == NO_PACK) {
            return original(asked, force);
        }
        char line[64];
        std::snprintf(line, sizeof line, "Ready: state %#x for %#x", to, asked);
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

    // Strafing, the jump out of a landing is the flip (landing_flip).
    if ((asked == G1_STATE_JUMP || asked == G1_STATE_RUN_JUMP) && landing_flip()) {
        say("strafe flip: chained on the landing");
        s_entering = true;
        const int32_t r = original(G1_STATE_HIGH_JUMP, 1);
        s_entering = false;
        s_landing_flipped = r != 0 || peek<int32_t>(hero_at(OMNI_HERO_STATE)) == G1_STATE_HIGH_JUMP;
        return r;
    }

    // UYA's crouch: with the crouch button held, the throw where the game would swing; the speed he carries in; the
    // throw's blend in.
    const int32_t to = enhanced_moves::throw_instead(asked);
    enhanced_moves::carry_on_before(to, s_tick);  // Responsive wrench: the combo carries on after a short break
    const int32_t r = original(to, force);
    enhanced_moves::carry_on_after();
    if (to == G1_STATE_CROUCH) {
        enhanced_moves::enter_crouch(s_tick);
    }
    enhanced_moves::throw_started(to, s_tick);
    return r;
}

}  // namespace

bool configure();
void connect_hooks(openrac::Mod& mod);

bool load(openrac::Mod& mod, const Config& config) {
    s_cfg = config;
    // The tags this file owns (tags.h).
    tags::provide(tags::Tag::InQuickSelect, quick_select_busy);
    tags::provide(tags::Tag::StanceMoves, stance_moves);
    if (!connect::first()) {
        // A setting changed while playing (at a quiet moment): the throws take their settings; what is hidden or
        // pressed this moment stays as it is, to be put back as ever.
        strafe_throw::set(s_cfg.quick_throw, s_cfg.modes.aiming);
        stance_throw::set(s_cfg.stance_combo, s_cfg.catch_speed, s_cfg.trace);
        return configure();
    }

    // Every piece of state is reset, since the load test loads the mod several times.
    s_real = s_hidden = 0;
    s_jump_slot = -1;
    s_square_hidden.clear();
    s_stance_jump = s_entering = false;
    s_landing_flipped = false;
    s_now = 0;
    s_strafe_held = s_strafe_was = s_stance_was = s_stance_pressed = s_square_was = false;
    s_stance_held = s_throw_stance = false;
    // The two throws and what they share (their own files).
    wrench_throw::reset();
    strafe_throw::load(s_cfg.quick_throw, s_cfg.modes.aiming);
    stance_throw::load(s_cfg.stance_combo, s_cfg.catch_speed, s_cfg.trace);
    s_stance_down = -1000;
    s_strafe_down = s_square_down = s_square_used = -1000;
    s_last_state = -1;
    enhanced_moves::reset();
    s_air_throw_hidden = false;
    const bool any = configure();
    connect_hooks(mod);
    enhanced_moves::connect(mod);
    return any;
}

// The settings' parts: what each hook does now (s_want_*). At the start and whenever a setting changes.
bool configure() {
    const bool buttons = s_cfg.stance_pack_jump || s_cfg.quick_throw || s_cfg.stance_combo;
    const bool movement = enhanced_moves::movement_on();
    // Every part counts, so each setting works with all the others off.
    const enhanced_moves::Config& moves = enhanced_moves::config();
    const bool firing = moves.fire_double_jump || s_cfg.double_jump_throw || moves.throw_gives_way;
    s_any = buttons || movement || firing || moves.crouch_entry || moves.throw_start || s_cfg.landing_flip
            || s_cfg.flip_landing;
    s_landing_steers = buttons || movement;
    s_tick = omni_tick_ntsc();
    // What each hook below does now (connect.h: every hook taken at the start, each asking its part).
    s_want_enter = s_any && (buttons || moves.fire_double_jump || s_cfg.grapple_quiet || moves.crouch_entry
                             || moves.throw_start || moves.wrench
                             || s_cfg.landing_flip);
    s_movement_on = s_any && movement;
    s_want_movement = s_movement_on || (s_any && s_cfg.stance_combo);  // (stance_combo: the standing crouch throw)
    s_want_steer = s_any && movement && moves.air_steer;
    return s_any;
}

// Every hook and callback of this file, taken once at the start (connect.h); each asks its part (s_want_*).
void connect_hooks(openrac::Mod& mod) {
    // The raw reports of the first pad: the strafe's button held, and Stance and Wrench just pressed.
    mod.on_pad([](int port, std::uint8_t* report, int size) {
        if (!s_any || port != 0 || size < 2) {
            return;
        }
        const unsigned word = static_cast<unsigned>(report[0]) | (static_cast<unsigned>(report[1]) << 8);
        s_strafe_held = strafe_input::asked();  // strafing asked (Hold or Toggle): strafe_input.h, read just before
        const bool stance = omni_pad_raw_held(word, s_cfg.buttons.stance) != 0;
        const bool square = omni_pad_raw_held(word, G1_BUTTON_WRENCH) != 0;
        if (s_strafe_held && !s_strafe_was) {
            s_strafe_down = s_now;
        }
        if (stance && !s_stance_was) {
            s_stance_pressed = true;
            s_stance_down = s_now;
        }
        s_stance_held = stance;
        if (square && !s_square_was) {
            s_square_down = s_now;
        }
        s_strafe_was = s_strafe_held;
        s_stance_was = stance;
        s_square_was = square;
    });

    // After his whole update (the game has picked his state): his real state comes back.
    // (Always: each put-back does nothing when nothing was changed, so a part switched off still puts back.)
    mod.hook<hp::Hero_Update>([](auto original) {
        // Under the lock camera the whole tick (the aimed strafe + Square throw too) reads its
        // angles.
        original();
        unfake();
        unpress();
        fire_jump_restore();
    });
    mod.hook<hp::Hero_EnterMoveState>([](auto original, int32_t asked, int32_t force) {
        if (!s_want_enter) {
            return original(asked, force);
        }
        return enter_move_state(original, asked, force);
    });
    mod.hook<hp::Hero_UpdateMovement>([](auto original) {
        if (!s_want_movement) {
            original();
            return;
        }
        update_movement(original);
    });
    mod.hook<hp::Hero_SteerPlanarVelocity>([](auto original, float step) {
        if (!s_want_steer) {
            original(step);
            return;
        }
        steer_planar(original, step);
    });
}

void pad_before() {
    // Always (connect.h): a part switched off while playing still puts back what it changed. Nothing to put back:
    // nothing done.
    unfake();
    unpress();
    unhide();
}

void pad_after() {
    if (!s_any) {
        return;
    }
    s_real = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) & G1_BUTTONS_CROUCH;
}

bool quick_select_busy() {
    if (!s_any) {
        return false;
    }
    // Only while the ring is really up: its update blanks his input (pad mode 2). Triangle held alone isn't
    // enough: the game opens no ring with the wrench in the air, and he must move and pose as usual then (1.2.94).
    // (Until 1.2.526 quick_select.cpp also watched the ring's own update, with "Keep moving in Quick Select" on.)
    return peek<int32_t>(pad_at(OMNI_PAD_MODE)) == 2;
}

namespace {
// The wrench throws' part of a tick (one of them on): Square kept from the game while a throw's button is held, the
// standing Ready throw handed to the game's crouch throw, a waiting throw let go, a press that can't throw dropped.
// True when the tick's work ends there.
bool wrench_throws_step(int st, int mode, bool magnet, bool air_throw) {
    // While a throw's button is held (the strafe's while aiming, or Stance), Square is the throw's
    // alone: the game doesn't see it.
    if ((strafe_throw::owns_square(s_strafe_held) || stance_throw::owns_square(s_stance_held)) && !magnet) {
        hide_square();
    }

    // The tick after a standing Stance throw: the game's crouch throw plays it (stance_throw.h).
    if (stance_throw::hand_over(st, mode, magnet)) {
        return true;
    }

    // A throw waiting: the wrench lets go now (wrench_throw.h), once it is out and ready, aimed by
    // the throw's own rule.
    const bool waiting = throw_waiting();
    if (waiting && !magnet && wrench_ready(mode, st)) {
        s_square_used = s_square_down;
        const bool stance = s_throw_stance;
        // A Stance throw still in the last crouch throw's end, not moving: the game's crouch throw
        // plays it afresh (hand_over, next tick).
        const bool rethrow = stance && stance_throw::rethrow(st, s_tick.ft);
        if (stance) {
            stance_throw::thrown(rethrow, s_tick.ft);
        } else {
            strafe_throw::thrown();
        }
        const bool swing = swing_state(st) && !rethrow;
        wrench_throw::launch(air_throw || swing || rethrow, swing);
        if (stance) {
            stance_throw::aim();
        } else {
            strafe_throw::aim();
        }
        say(std::string(stance ? stance_throw::kName : strafe_throw::kName) + ": wrench thrown"
            + (air_throw ? " in the air" : swing ? ", swing cut short" : ""));
        return true;
    }

    // The game's crouch throw, the stick pushed: he runs off at once (stance_throw.h).
    stance_throw::gives_way(st, magnet);

    // A press that can't throw now is dropped, unless the wrench is coming out, or flying back
    // and the press is recent: no surprise throw later on.
    if (throw_waiting() && !wrench_throw::coming()
        && !(wrench_throw::flying() && s_now - s_square_down <= FLIGHT_WAIT)) {
        s_square_used = s_square_down;
    }
    return false;
}
}  // namespace

void after_motion_input() {
    if (!s_any) {
        return;
    }
    s_tick = read_tick();
    enhanced_moves::trace_landing(s_strafe_held, s_tick);
    unfake();
    unpress();
    unhide();

    ++s_now;
    stance_throw::new_tick(s_now);
    strafe_throw::new_tick(s_now);
    const bool pressed = s_stance_pressed;
    s_stance_pressed = false;

    if (quick_select_busy() || peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) == 0
        || peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) != 0) {
        s_square_used = s_square_down;
        return;
    }
    const int mode = peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE));
    const int st = peek<int32_t>(hero_at(OMNI_HERO_STATE));
    const bool magnet = peek<int16_t>(hero_at(OMNI_HERO_UNK308)) == 1;
    const bool air_throw = air_throw_state(st);
    if ((!on_foot_mode(mode) && !air_throw) || st == G1_STATE_OWN_STRAFE) {
        return;
    }

    // The crouch buttons never crouch (but on magnetic ground with the Magneboots).
    if ((s_cfg.stance_pack_jump || s_cfg.stance_combo) && !magnet && on_foot_mode(mode)) {
        hide_crouch();
    }

    if ((strafe_throw::on() || stance_throw::on()) && wrench_throws_step(st, mode, magnet, air_throw)) {
        return;
    }

    // stance_combo: with Stance held, the jump X asks for on the ground is the pack's (Stance alone does
    // nothing: it takes over from stance_pack_jump's Stance-alone jump).
    if (s_cfg.stance_combo) {
        if (pack_jump_held() && !magnet
            && (mode == G1_MODE_IDLE || mode == G1_MODE_RUN || mode == G1_MODE_LAND || mode == G1_MODE_ATTACK)
            && pack_jump() != NO_PACK) {
            s_stance_jump = true;
        }
        return;
    }

    // Stance pressed on the ground with a pack: X is shown to the game, and its jump becomes the pack's.
    // (stance_moves()'s backpedal test on the press itself: a quick tap may be let go already.)
    if (s_cfg.stance_pack_jump && pressed && !tags::has(tags::Tag::Backpedalling) && !magnet
        && (mode == G1_MODE_IDLE || mode == G1_MODE_RUN || mode == G1_MODE_LAND || mode == G1_MODE_ATTACK)) {
        if (pack_jump() != NO_PACK) {
            s_jump_slot = newest_slot();
            const gaddr a = pad_at(static_cast<std::uint32_t>(s_jump_slot));
            poke<std::uint32_t>(a, peek<std::uint32_t>(a) | G1_BUTTON_JUMP);
            s_stance_jump = true;
        }
    }
}

float planar_angle(float angle) {
    if (!s_landing_steers || !strafe_landing()) {
        return angle;
    }
    // Landing while strafing, Up Your Arsenal moves him along the strafe's heading, the stick's
    // way (hero_update_state's jump case), where rac1 moves him along his facing, which is the
    // camera's. With momentum kept, also at his whole ground speed (enhanced_moves.h).
    enhanced_moves::landing_keeps_speed();
    return peek<float>(hero_at(OMNI_HERO_MOVE_YAW));
}

bool took_landing_flip() {
    const bool took = s_landing_flipped;
    s_landing_flipped = false;
    return took;
}

bool stance_moves() {
    return s_stance_held && !tags::has(tags::Tag::Backpedalling);
}

// Around his animation advance: the Stance throw's crouch throw (stance_throw.h), with this file's time units.
void anim_before() {
    stance_throw::anim_before(s_any, s_tick);
}

void anim_after() {
    stance_throw::anim_after();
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
    const enhanced_moves::Config& moves = enhanced_moves::config();
    add(moves.long_jump_steer > 0.0f, "steering the packs' long jumps");
    add(moves.jumps, "Jump height UYA");
    add(moves.takeoff, "UYA take-off");
    add(moves.edge_jump, "UYA edge jump time");
    add(moves.jump_ceiling, "UYA double jump under a ceiling");
    add(moves.water_jump, "UYA jump out of the water");
    add(moves.long_jump_strike, "hyper-strike out of the packs' long jumps");
    add(moves.high_jump_strike, "hyper-strike out of the packs' high jumps");
    add(moves.push_time, "double jump push timed the same on every disc");
    add(moves.crouch_entry || moves.crouch_waits || moves.throw_exits || moves.throw_start,
        "UYA's crouch (speed in, waits, the throw's start and ways out)");
    add(moves.stick_push, "UYA stick push");
    add(moves.air_steer, "UYA air steering");
    add(s_cfg.stance_pack_jump && !s_cfg.stance_combo, "Crouch: pack jumps");
    add(s_cfg.stance_combo, "Ready + Wrench throw, Ready + Jump pack jump");
    add(s_cfg.quick_throw, "Strafe + Wrench throw");
    add(moves.momentum, "momentum kept in jumps");
    return out;
}

}  // namespace omni_controls::rac1::extras
