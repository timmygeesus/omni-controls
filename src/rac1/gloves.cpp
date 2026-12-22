// SPDX-License-Identifier: GPL-3.0-or-later
//
// The throwing gloves' shared rules (gloves.h).
#include "rac1/gloves.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "openrac/games/rac1.hpp"

#include "rac1/bomb_glove.h"
#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"
#include "rac1/projectile.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::gloves {

namespace hp = ::openrac::rac1;

namespace {

Settings s_set;
bool s_trace = false;

// Whether the Modified Bomb Glove runs this glove: its setting on, and the glove the Bomb Glove (it covers only that
// glove). The one place that answers it.
bool modified_bomb_runs(int item) {
    return s_set.modified_bomb && item == G1_ITEM_BOMB_GLOVE;
}

// ---- throw at once ----

int s_throw_kind = 0;      // 1 standing throw, 2 the item animation (moving, in the air), 0 neither
int s_throw_prev = -1;     // its timer last tick: lower now = a new throw
bool s_let_go = false;     // this throw is away
game::gaddr s_timer_at = 0;
std::int32_t s_timer_was = 0;
std::int32_t s_timer_shown = 0;

void at_once_before(const G1Weapon* w) {
    s_timer_at = 0;
    if (!s_set.at_once || !g1_marked(w, G1_MARK_GLOVE_RELEASE) || !tags::has(tags::Tag::Playing)) {
        return;
    }
    const omni_tick tick = game::read_tick();
    int kind = 0;
    game::gaddr at = 0;
    int release = 0;
    if (game::state() == G1_STATE_STAND_THROW) {
        kind = 1;
        at = game::hero_at(OMNI_HERO_STATE_TIMER);
        release = omni_g1_ticks(G1_GLOVE_STAND_RELEASE, &tick);
    } else if (game::peek<std::uint8_t>(game::hero_at(OMNI_HERO_ITEM_ANIM)) != 0) {
        kind = 2;
        at = game::hero_at(OMNI_HERO_ITEM_ANIM_TICKS);
        release = omni_g1_ticks(G1_GLOVE_MOVING_RELEASE, &tick);
    }
    if (kind == 0) {
        s_throw_kind = 0;
        s_throw_prev = -1;
        s_let_go = false;
        return;
    }
    const std::int32_t timer = game::peek<std::int32_t>(at);
    if (kind != s_throw_kind || timer < s_throw_prev) {
        s_let_go = false;  // a new throw
    }
    s_throw_kind = kind;
    s_throw_prev = timer;
    std::int32_t shown = timer;
    if (!s_let_go && timer < release) {
        shown = release;  // its release tick now
    } else if (s_let_go && timer == release) {
        shown = release + 1;  // let go already: not twice
    }
    if (shown != timer) {
        s_timer_at = at;
        s_timer_was = timer;
        s_timer_shown = shown;
        game::poke<std::int32_t>(at, shown);
    }
}

void at_once_after(const G1Weapon* w, std::uint32_t glove) {
    if (s_timer_at != 0) {
        if (game::peek<std::int32_t>(s_timer_at) == s_timer_shown) {
            game::poke<std::int32_t>(s_timer_at, s_timer_was);
        }
        s_timer_at = 0;
    }
    if (s_throw_kind != 0 && !s_let_go && game::peek<std::uint8_t>(glove + OMNI_MOBY_STATE) == G1_GLOVE_THROWING) {
        s_let_go = true;
        if (s_trace) {
            game::mod().info(std::string(w->name) + (s_throw_kind == 1 ? ": lets go at once (standing)"
                                                                       : ": lets go at once (moving)"));
        }
    }
}

// ---- aim with the passive camera ----
// Only while aiming (strafing mode in the passive camera; owner, 1.2.338): otherwise, Camera: Passive included,
// a glove throws where he faces and its marker follows him, as in the original game.

bool aims_with_camera(const G1Weapon* w) {
    if (!g1_marked(w, G1_MARK_AIMS_WITH_LOOK) || !tags::has(tags::Tag::Aiming)) {
        return false;
    }
    return s_set.passive_camera || modified_bomb_runs(w->item);
}

game::gaddr s_look_at = 0;
std::uint32_t s_look_was = 0;
std::uint32_t s_look_shown = 0;

const G1Weapon* s_said_look = nullptr;  // the trace said this glove aims with the passive camera

void look_before(const G1Weapon* w) {
    s_look_at = 0;
    if (!aims_with_camera(w)) {
        if (s_said_look == w) {
            s_said_look = nullptr;
        }
        return;
    }
    if (s_trace && s_said_look != w) {
        s_said_look = w;
        game::mod().info(std::string(w->name) + ": aims with the passive camera");
    }
    s_look_at = game::pad_at(OMNI_PAD_HELD);
    s_look_was = game::peek<std::uint32_t>(s_look_at);
    s_look_shown = s_look_was | OMNI_PAD_L1;
    game::poke<std::uint32_t>(s_look_at, s_look_shown);
}

void look_after() {
    if (s_look_at != 0 && game::peek<std::uint32_t>(s_look_at) == s_look_shown) {
        game::poke<std::uint32_t>(s_look_at, s_look_was);
    }
    s_look_at = 0;
}

// ---- the passive camera's landing point (Mine, Doom, Decoy; the Bomb Glove's own is bomb_glove.cpp's) ----

// The owner's 1.2.235: each glove's landing marker follows the passive camera steadily, as the Bomb Glove's, at its own
// vanilla reach (g1_reach) and throw shape (k_g1_glove_throws); no lock-on, no homing. The game's own aimed throw
// tests a fixed-length line from the camera and puts a near point ahead of him, so its marker jumped (1.2.232's
// measure). After the glove's update the thing it held (still held, or let go this tick) gets the velocity that
// lands on the aim point; the game works its marker out from that, and flies it.
constexpr float kHeldNear = 2.5f;  // a held thing sits by his hand: further from his place, it is flying

game::gaddr s_held = 0;               // what the glove held before its update (0: none, or it was throwing)
const G1Weapon* s_said_lands = nullptr;  // the trace said this glove lands on the aim point

bool lands_on_aim(const G1Weapon* w) {
    return s_set.passive_camera && g1_glove_throw(w->item) != nullptr && tags::has(tags::Tag::Aiming);
}

void land_before(const G1Weapon* w, std::uint32_t glove) {
    s_held = 0;
    if (!lands_on_aim(w)) {
        if (s_said_lands == w) {
            s_said_lands = nullptr;
        }
        return;
    }
    if (game::peek<std::uint8_t>(glove + OMNI_MOBY_STATE) == G1_GLOVE_THROWING) {
        return;  // already thrown
    }
    const game::gaddr vars = game::peek<std::uint32_t>(glove + OMNI_MOBY_DATA);
    if (!game::valid(vars)) {
        return;
    }
    const game::gaddr held = game::peek<std::uint32_t>(vars + OMNI_GLOVE_BOMB);
    s_held = game::valid(held) ? held : 0;
}

void land_after(const G1Weapon* w) {
    if (s_held == 0) {
        return;
    }
    const game::gaddr held = s_held;
    s_held = 0;
    const G1GloveThrow* t = g1_glove_throw(w->item);
    const game::gaddr vars = game::peek<std::uint32_t>(held + OMNI_MOBY_DATA);
    const omni_tick tick = game::read_tick();
    if (t == nullptr || !game::valid(vars) || !(tick.ft > 0.0f)) {
        return;
    }
    float near2 = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float d = game::peek<float>(held + OMNI_MOBY_POS + 4u * i) - game::peek<float>(game::hero_at(i < 2 ? OMNI_HERO_POS + 4u * i : static_cast<std::uint32_t>(OMNI_HERO_POS_Z)));
        near2 += d * d;
    }
    if (near2 > kHeldNear * kHeldNear) {
        return;  // not in his hand
    }
    // From the game's own throw point by his hand (1.2.236): the held thing moves with his hand's animation as he
    // walks, but the game works the marker out from this steady point, so aiming from the held thing moved the marker.
    float from[3];
    bomb_glove::hand_point(t->hand_up, from);
    float point[3];
    if (!bomb_glove::aim_point(from, g1_reach(w, lock_cam::item_gold(w->item)), point)) {
        return;  // no camera view: the game's own aim stays
    }
    const float facing = game::peek<float>(game::hero_at(OMNI_HERO_FACING));
    float v[3];
    const float fall = tick.ft2 * t->fall;
    if (t->lob == G1_LOB_45) {
        projectile::throw_45(v, from, point, fall, facing);
    } else {
        projectile::throw_across(v, from, point, tick.ft * t->speed, fall, facing);
    }
    for (std::uint32_t i = 0; i < 3; ++i) {
        game::poke<float>(vars + t->velocity + 4u * i, v[i]);
    }
    bomb_glove::place_marker(held, t->marker, from, v, fall);  // smooth: where the throw lands
    if (s_trace && s_said_lands != w) {
        s_said_lands = w;
        game::mod().info(std::string(w->name) + ": lands on the passive camera's point");
    }
}
// ---- Trace: the camera and the landing marker (1.2.239, for the owner's checks of the marker) ----

// One line a tick while a glove is out in the passive camera: the game camera (place, pitch, yaw), Ratchet's
// place, the game's marker (worked out in the held thing's own update, before the glove's) and the marker after the
// glove's update (the one drawn; the mod's when it moved it).
game::gaddr s_trace_vars = 0;     // the held thing's vars (0: none)
std::uint32_t s_trace_marker = 0;
float s_game_marker[3] = {};
float s_trace_hand_up = 0.0f;

void put_floats(std::string& out, game::gaddr at, int count) {
    char b[24];
    for (int i = 0; i < count; ++i) {
        std::snprintf(b, sizeof b, " %.3f", static_cast<double>(game::peek<float>(at + 4u * i)));
        out += b;
    }
}

void marker_trace_before(const G1Weapon* w, std::uint32_t glove) {
    s_trace_vars = 0;
    if (!s_trace || !tags::has(tags::Tag::PassiveCamera)) {  // aiming or not (owner 1.2.342: compare the two)
        return;
    }
    const G1GloveThrow* t = g1_glove_throw(w->item);
    const std::uint32_t marker = t != nullptr ? t->marker
                                 : w->item == G1_ITEM_BOMB_GLOVE ? static_cast<std::uint32_t>(OMNI_BOMB_MARKER) : 0u;
    const game::gaddr vars = game::peek<std::uint32_t>(glove + OMNI_MOBY_DATA);
    if (marker == 0 || !game::valid(vars)) {
        return;
    }
    const game::gaddr held = game::peek<std::uint32_t>(vars + OMNI_GLOVE_BOMB);
    const game::gaddr hv = game::valid(held) ? game::peek<std::uint32_t>(held + OMNI_MOBY_DATA) : 0;
    if (!game::valid(hv)) {
        return;
    }
    s_trace_vars = hv;
    s_trace_marker = marker;
    s_trace_hand_up = t != nullptr ? t->hand_up : G1_BOMB_HAND_UP;
    for (std::uint32_t i = 0; i < 3; ++i) {
        s_game_marker[i] = game::peek<float>(hv + marker + 4u * i);
    }
}

void marker_trace_after(const G1Weapon* w) {
    if (s_trace_vars == 0) {
        return;
    }
    std::string s = std::string("marker ") + w->name + " | camera";
    const game::gaddr cam = game::level_at(game::disc().game_camera);  // relocated when used, never at load
    if (game::valid(cam)) {
        put_floats(s, cam + OMNI_GAME_CAMERA_EYE, 3);
        s += " pitch";
        put_floats(s, cam + OMNI_GAME_CAMERA_PITCH, 1);
        s += " yaw";
        put_floats(s, cam + OMNI_GAME_CAMERA_YAW, 1);
    }
    s += " | hero";
    put_floats(s, game::hero_at(OMNI_HERO_POS), 2);
    put_floats(s, game::hero_at(OMNI_HERO_POS_Z), 1);
    char b[96];
    std::snprintf(b, sizeof b, " | game %.3f %.3f %.3f | drawn", static_cast<double>(s_game_marker[0]),
                  static_cast<double>(s_game_marker[1]), static_cast<double>(s_game_marker[2]));
    s += b;
    put_floats(s, s_trace_vars + s_trace_marker, 3);
    // How far across the drawn marker is from his hand (the vanilla throw's start) and from his feet.
    float hand[3];
    bomb_glove::hand_point(s_trace_hand_up, hand);
    const float mx = game::peek<float>(s_trace_vars + s_trace_marker), my = game::peek<float>(s_trace_vars + s_trace_marker + 4);
    const float hx = game::peek<float>(game::hero_at(OMNI_HERO_POS)), hy = game::peek<float>(game::hero_at(OMNI_HERO_POS + 4));
    std::snprintf(b, sizeof b, " | %s: %.3f across from his hand, %.3f from his feet", tags::has(tags::Tag::Aiming) ? "aiming" : "not aiming",
                  static_cast<double>(std::hypot(mx - hand[0], my - hand[1])), static_cast<double>(std::hypot(mx - hx, my - hy)));
    s += b;
    game::mod().info(s);
    s_trace_vars = 0;
}

// ---- each glove's update ----

// Whether a glove item has anything to do here.
bool needed(int item) {
    const G1Weapon* w = g1_weapon_by_item(item);
    return (s_set.at_once && g1_marked(w, G1_MARK_GLOVE_RELEASE))
           || (s_set.passive_camera && (g1_marked(w, G1_MARK_AIMS_WITH_LOOK) || g1_glove_throw(item) != nullptr))
           || (s_set.no_classic_lock && g1_marked(w, G1_MARK_PICKS_ENEMY))
           || modified_bomb_runs(item);
}

bool s_taken = false;  // the gloves' hooks taken (at the start, connect.h)

bool any_needed() {
    return needed(G1_ITEM_BOMB_GLOVE) || needed(G1_ITEM_MINE_GLOVE) || needed(G1_ITEM_GLOVE_OF_DOOM)
           || needed(G1_ITEM_DECOY_GLOVE);
}

// Each hook is one glove's update, so it names its item (1.2.230: moby +0x24 is the class's data, not its number).
template <int Item, class Original>
void on_glove(Original& original, std::uint32_t glove) {
    const G1Weapon* w = g1_weapon_by_item(Item);
    // Only in play (1.2.233): in the menus (no level, the pause screen) a glove's update may run on a glove whose
    // values are not a thrower's; nothing here touches it then. Nothing to do for this glove now (its settings
    // off; the hook is taken whatever they are, connect.h): the game's own update.
    if (w == nullptr || !needed(Item) || !game::valid(glove) || !tags::has(tags::Tag::Playing)) {
        original(glove);
        return;
    }
    const bool bomb = modified_bomb_runs(w->item);
    // No lock-on outside the aim (the Active Camera (Vanilla), or the passive camera not aiming): the glove's own
    // enemy pick undone (its game code is the Bomb Glove's).
    const bool unpick = s_set.no_classic_lock && g1_marked(w, G1_MARK_PICKS_ENEMY) && !tags::has(tags::Tag::Aiming);
    at_once_before(w);
    look_before(w);
    land_before(w, glove);
    marker_trace_before(w, glove);
    if (bomb) {
        bomb_glove::before_glove(glove);
    }
    if (unpick) {
        bomb_glove::unpick_before(glove, s_trace);
    }
    original(glove);
    look_after();
    land_after(w);
    if (unpick) {
        bomb_glove::unpick_after();
    }
    if (bomb) {
        bomb_glove::after_glove(glove);
    }
    at_once_after(w, glove);
    marker_trace_after(w);
}

}  // namespace

bool load(openrac::Mod& mod, const Settings& settings, bool trace, std::string& why) {
    s_set = settings;
    s_trace = trace;
    if (!connect::first()) {
        // A setting changed while playing (connect.h): what a throw under way keeps stays.
        return s_taken && any_needed();
    }
    s_throw_kind = 0;
    s_throw_prev = -1;
    s_let_go = false;
    s_timer_at = 0;
    s_look_at = 0;
    s_held = 0;
    s_said_lands = nullptr;
    s_taken = false;
    try {
        // Every glove's hook, whatever the settings (connect.h): each asks needed() each time.
        mod.hook<hp::Moby_BombGlove_Update>([](auto original, std::uint32_t g) { on_glove<G1_ITEM_BOMB_GLOVE>(original, g); });
        mod.hook<hp::Moby_MineGlove_Update>([](auto original, std::uint32_t g) { on_glove<G1_ITEM_MINE_GLOVE>(original, g); });
        mod.hook<hp::Moby_GloveOfDoom_Update>([](auto original, std::uint32_t g) { on_glove<G1_ITEM_GLOVE_OF_DOOM>(original, g); });
        mod.hook<hp::Moby_DecoyGlove_Update>([](auto original, std::uint32_t g) { on_glove<G1_ITEM_DECOY_GLOVE>(original, g); });
    } catch (const openrac::Error& e) {
        why = std::string(" Gloves: unavailable (") + e.what() + ").";
        return false;
    }
    s_taken = true;
    return any_needed();
}

}  // namespace omni_controls::rac1::gloves