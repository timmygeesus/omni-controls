// SPDX-License-Identifier: GPL-3.0-or-later
//
// "Modified Bomb Glove" (bomb_glove.h). Steers the game's own code (Moby192Update L00 0x2C39D0,
// the bomb's HeroBombUpdate 0x2AEDD0).
//
// In the passive camera (two aims, setting bomb_glove_aim, owner 2026-12-16: Floor as below, `floor_mode`;
// Crosshair, `crosshair_mode`: what the screen's middle looks at within the glove's reach, the enemy only with the
// crosshair on him, lock_cam::crosshair_aim; everything after the aim is shared):
// 1. The glove's update sees a look button held (gloves.cpp, G1_MARK_AIMS_WITH_LOOK: L1 in OMNI_PAD_HELD, put back
//    after unless the update wrote it), so the game takes its aimed branch and its spinning marker (1.2.202).
// 2. After the glove's update the held bomb's velocity (OMNI_BOMB_VELOCITY, which the game's landing marker,
//    0x2AE6B0, and its throw, 0x2AE278, read) is the mod's (`aim`; the game's own aim jumped, 1.2.203): the point
//    where the screen's middle meets something within G1_BOMB_AIM_REACH of the game's throw point by his hand
//    (lock_cam::crosshair_aim_point), kept within the vanilla throw's radius round Ratchet (`reach`, across;
//    owner 1.2.225); a live enemy within G1_BOMB_SNAP of that point and within that radius (`snap_enemy`) takes
//    its place, at its aim height. Thrown with the game's own lob (`throw_at`: across at G1_BOMB_AIM_SPEED, the
//    game's 8.5, owner 1.2.227; up enough to come down there with the game's gravity, G1_BOMB_FALL). The owner's 1.2.204 (owner 1.2.224: back to it after 1.2.205-1.2.223).
// 3. In flight (the bomb's update, as 1.2.201): before the game's update the mod re-aims it each tick (the same lob) at its
//    enemy where he is now, keeping its speed (`home`), and writes its velocity; its own line test
//    (projectile::fly) looks one tick ahead and on a touch marks the bomb landed (OMNI_BOMB_LANDED 1), so the
//    game's own line test, the same step, sets it off (a landed bomb goes off on any touch; an unlanded one's
//    first ground touch only stops it, 0x2AF4BC). Left to the game: one its own test stopped first, or not set off
//    within kAskedMost.
// 4. Debug "Arc lines" (arc_lines, shown with the Slash key): the same flight from the throw point, a tick at
//    a time, to its first touch; red when that is a live enemy, else white.
// 5. While the aim has snapped to an enemy, the game's own spinning landing marker is drawn red (owner 1.2.241,
//    replacing 1.2.212's ring). The marker is the held bomb's draw callback (AddDrawCallback L00 0x1F9760 at
//    0x2AECC8, callback 0x2ADE90): two additive quads (effect pictures 17 and 18, ALPHA 0x8000000048) in the
//    colour 0x80808080, a constant in its code, through FX_DrawWorldQuad with a matrix whose row 3 is the
//    marker's point (OMNI_BOMB_MARKER). The mod's FX_DrawWorldQuad hook (`on_world_quad`) rewrites the four
//    colour words of those quads before the game's. Research: side-session notes glove-marker-draw.md.
//
// In the Active Camera (Vanilla) (owner 1.2.209: no lock-on there; its own setting since 1.2.231, "Gloves: no lock-on
// in the Active Camera (Vanilla)", asked by gloves.cpp for a G1_MARK_PICKS_ENEMY glove): the game's own throw, but its enemy
// pick (the unaimed throw's, within 15: L00 0x2C4074..0x2C4220) and its lead on what the path meets
// (OMNI_BOMB_LEAD_*, 0x2AE328) are undone (`unpick_before` / `unpick_after`). Needs no hook of its own.
#include "rac1/bomb_glove.h"

#include <cmath>
#include <cstdio>


#include "openrac/games/rac1.hpp"

#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/lob.h"
#include "rac1/lock_cam.h"
#include "rac1/projectile.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::bomb_glove {

void hand_point(float up, float out[3]);  // below

namespace {

namespace hp = ::openrac::rac1;

bool s_trace = false;
bool s_modified = false;     // on (the setting, and the bomb's hook taken)
bool s_hooked = false;       // the bomb's hook taken (at the start, whatever the setting: connect.h)
bool s_said = false;         // the trace said it once this aim
bool s_said_follow = false;  // ...that the Active Camera (Vanilla)'s pick was undone, once this aim
bool s_arc_on = false;       // Debug: the arc line (arc_lines)
bool s_crosshair = false;    // the aim: Crosshair, else Floor (bomb_glove_aim)

constexpr int kAskedMost = 3;      // ticks the game is given to set off a bomb the mod saw touch something
constexpr int kArcTicks = 120;     // the arc line's longest flight
constexpr std::uint32_t kArcWhite = 0xFFFFFFFFu;
constexpr std::uint32_t kArcRed = 0xFF2020FFu;
// The red marker: the marker's quads' colour words (0xAABBGGRR, 0x80 = normal on the PS2, above it brighter; the
// game's 0x80808080): the crosshair's red (owner, 1.2.245), its alpha 0x80 so the blend's As is the picture's own
// alpha (TEX0's TCC is set, 0x1F96A0), full where the picture is.
constexpr std::uint32_t kMarkerRed = (G1_COLOUR_RED & 0x00FFFFFFu) | 0x80000000u;
constexpr std::uint32_t kMarkerAlphaLo = 0x48u;  // its quads' ALPHA (record +0x88): Cs x As + Cd, FIX 0x80
constexpr std::uint32_t kMarkerAlphaHi = 0x80u;
// The red marker's ALPHA (owner, 1.2.246: fully opaque): (Cs - Cd) x As + Cd, a normal blend that covers the floor
// where the picture is, instead of adding light to it.
constexpr std::uint32_t kMarkerOpaqueLo = 0x44u;
constexpr float kMarkerNear = 0.1f;  // a quad's matrix place this near the marker's point is the marker's
// The mod's landing marker (place_marker): lifted this far off the surface it touches (owner, 1.2.248: the white
// marker sank under the floor at times); its normal lies this far after its place in the vars (all four gloves).
constexpr float kMarkerLift = 0.1f;
constexpr std::uint32_t kMarkerNormalAfter = OMNI_BOMB_MARKER_NORMAL - OMNI_BOMB_MARKER;

// ---- what the line tests pass over: Ratchet, the glove, the bombs ----

int s_hero_slot = -1;
int s_item_slot = -1;
int s_held_slot = -1;  // the bomb in the glove

constexpr int kBombsMax = 8;
struct Bomb {
    game::gaddr moby = 0;
    std::uint32_t cls = 0;
    int slot = -1;
    projectile::Shot shot;        // its velocity (units a tick at this frame scale) and gravity
    int ticks = 0;
    int asked = 0;  // ticks since the mod saw it touch something (0: not yet)
    game::gaddr target = 0;       // the enemy it was thrown at (0: none)
    std::uint32_t target_cls = 0;
    float target_height = 0.0f;   // its aim height
};
Bomb s_bombs[kBombsMax];

bool skip(int slot) {
    if (slot < 0) {
        return false;
    }
    if (slot == s_hero_slot || slot == s_item_slot || slot == s_held_slot) {
        return true;
    }
    for (const Bomb& b : s_bombs) {
        if (b.moby != 0 && b.slot == slot) {
            return true;
        }
    }
    return false;
}

void note_skips() {
    auto& mod = game::mod();
    s_hero_slot = mod.moby_slot_of(game::peek<std::uint32_t>(game::hero_at(OMNI_HERO_MOBY)));
    const game::gaddr item = game::peek<std::uint32_t>(game::hero_at(OMNI_HERO_ITEM_MOBY));
    s_item_slot = game::valid(item) ? mod.moby_slot_of(item) : -1;
}

bool deleted(game::gaddr o) {
    const std::uint8_t state = game::peek<std::uint8_t>(o + OMNI_MOBY_STATE);
    return state == G1_MOBY_STATE_DELETED || state == G1_MOBY_STATE_DELETING;
}

void place_of(game::gaddr o, float out[3]) {
    for (std::uint32_t i = 0; i < 3; ++i) {
        out[i] = game::peek<float>(o + OMNI_MOBY_POS + 4u * i);
    }
}

void write_velocity(game::gaddr vars, const float v[3]) {
    for (std::uint32_t i = 0; i < 3; ++i) {
        game::poke<float>(vars + OMNI_BOMB_VELOCITY + 4u * i, v[i]);
    }
}

// The game's speed and gravity this tick: units a tick, and units a tick a tick (as projectile::fly counts
// gravity: at frame scale 1, times its square).
struct Pace {
    float fs = 1.0f;
    float ft = 0.0f;
    float speed = 0.0f;
    float fall = 0.0f;      // taken off its upward speed each tick
    float gravity = 0.0f;   // fall / fs^2, for projectile::Shot
};

Pace pace() {
    const omni_tick t = game::read_tick();
    Pace p;
    p.fs = t.fs > 0.0f ? t.fs : 1.0f;
    p.ft = t.ft;
    p.speed = t.ft * G1_BOMB_AIM_SPEED;
    p.fall = t.ft2 * G1_BOMB_FALL;
    p.gravity = p.fall / (p.fs * p.fs);
    return p;
}

// ---- the aim, each glove update ----

// The aim's enemy (0: none), and its aim height.
game::gaddr s_target = 0;
float s_target_height = 0.0f;

void throw_from(float out[3]) {
    hand_point(G1_BOMB_HAND_UP, out);
}

// The vanilla throw's radius round Ratchet (owner 1.2.225), across: 8.5, gold + 2.5 (x the gold byte, 0x2C3CE0).
float reach() {
    const auto gold_at = game::disc().weapon_gold;
    const bool gold = gold_at != 0
                      && game::peek<std::uint8_t>(game::mod().relocate(gold_at + G1_ITEM_BOMB_GLOVE)) != 0;
    return G1_BOMB_THROW_REACH + (gold ? G1_BOMB_THROW_REACH_GOLD_EXTRA : 0.0f);
}

void hero_place(float out[3]) {
    out[0] = game::peek<float>(game::hero_at(OMNI_HERO_POS));
    out[1] = game::peek<float>(game::hero_at(OMNI_HERO_POS + 4));
    out[2] = game::peek<float>(game::hero_at(OMNI_HERO_POS_Z));
}

float across(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
}

// A point in the air moved straight down onto what is under it, within G1_BOMB_DROP_MOST; nothing there: left where
// it is (aimed at the air, a fast throw flies through the point and comes down far beyond it).
void drop_to_ground(float point[3]) {
    projectile::Shot down;
    for (int i = 0; i < 3; ++i) {
        down.point[i] = point[i];
    }
    down.velocity[2] = -G1_BOMB_DROP_MOST;
    const projectile::End end = projectile::fly(game::mod(), down, 1.0f, s_hero_slot, skip, nullptr);
    if (end == projectile::HIT_LEVEL || end == projectile::HIT_MOBY) {
        for (int i = 0; i < 3; ++i) {
            point[i] = down.point[i];
        }
    }
}

// The lock-on (owner 1.2.204): the live enemy whose aim point (its place, at its aim height) lies nearest the aim
// point, within G1_BOMB_SNAP of it, and within reach() across of Ratchet (owner 1.2.225: never past the vanilla
// radius); else 0.
game::gaddr snap_enemy(const float point[3], float& height) {
    float hero[3];
    hero_place(hero);
    const float most = reach();
    game::gaddr near[32];
    const int n = lock_cam::aim_targets_in_sphere(point, G1_BOMB_SNAP, near, 32);
    game::gaddr best = 0;
    float best_d2 = G1_BOMB_SNAP * G1_BOMB_SNAP;
    for (int i = 0; i < n; ++i) {
        if (!lock_cam::live_enemy(near[i])) {
            continue;
        }
        float at[3];
        place_of(near[i], at);
        if (across(at, hero) > most) {
            continue;  // outside the vanilla throw's radius round him
        }
        const float h = lock_cam::aim_height(near[i]);
        at[2] += h;
        const float d2 = (at[0] - point[0]) * (at[0] - point[0]) + (at[1] - point[1]) * (at[1] - point[1])
                         + (at[2] - point[2]) * (at[2] - point[2]);
        if (d2 <= best_d2) {
            best_d2 = d2;
            best = near[i];
            height = h;
        }
    }
    return best;
}
// The game's own lob (as its throw, 0x2C3790; owner 1.2.227): across toward `to` at the speed, and up just enough to
// come down on it after the ticks that takes (it moves, then falls by p.fall, as projectile::fly and the game fly
// it). Used for the throw and, each tick in flight, for the homing. No cap on the rise (the game caps it at a level
// landing at its reach): a higher point is still reached.
void throw_at(float v[3], const float from[3], const float to[3], const Pace& p) {
    projectile::throw_across(v, from, to, p.speed, p.fall, game::peek<float>(game::hero_at(OMNI_HERO_FACING)));
}

// ---- the arc line (Debug) ----

debug_view::Line s_arc[kArcTicks];
int s_arc_count = 0;

void work_out_arc(const float from[3], const float v[3], const Pace& p) {
    s_arc_count = 0;
    projectile::Shot shot;
    for (int i = 0; i < 3; ++i) {
        shot.point[i] = from[i];
        shot.velocity[i] = v[i];
    }
    shot.gravity = p.gravity;
    for (int t = 0; t < kArcTicks; ++t) {
        debug_view::Line& line = s_arc[s_arc_count++];
        for (int i = 0; i < 3; ++i) {
            line.from[i] = shot.point[i];
        }
        const projectile::End end = projectile::fly(game::mod(), shot, p.fs, s_hero_slot, skip, nullptr);
        for (int i = 0; i < 3; ++i) {
            line.to[i] = shot.point[i];
        }
        line.rgba = kArcWhite;
        if (end != projectile::FLYING) {
            if (end == projectile::HIT_MOBY && lock_cam::live_enemy(lock_cam::moby_in_slot(shot.hit_slot))) {
                for (int k = 0; k < s_arc_count; ++k) {
                    s_arc[k].rgba = kArcRed;
                }
            }
            break;
        }
    }
}
// ---- the landing marker ----

bool s_red_on = false;  // the held bomb's marker is drawn red (snapped)
game::gaddr s_red_bomb = 0;  // that bomb
game::gaddr s_red_vars = 0;  // its vars (its marker's point at +OMNI_BOMB_MARKER, read when drawn)
// A bomb thrown while its marker was red keeps it red while the game still draws it (1.2.247: it flashed white on
// the throw), until the bomb is deleted or its vars change.
game::gaddr s_thrown_bomb = 0;
game::gaddr s_thrown_vars = 0;

// Whether a bomb's marker may still be drawn: not deleted, the same vars.
bool marker_alive(game::gaddr bomb, game::gaddr vars) {
    return bomb != 0 && !deleted(bomb) && game::peek<std::uint32_t>(bomb + OMNI_MOBY_DATA) == vars;
}

// The held bomb's marker red (bomb 0: its own colours again). A red bomb no longer held was thrown: its marker
// stays red (s_thrown_*).
void mark_red(game::gaddr bomb) {
    if (s_red_on && s_red_bomb != bomb && marker_alive(s_red_bomb, s_red_vars)
        && game::peek<std::uint8_t>(s_red_bomb + OMNI_MOBY_STATE) != G1_BOMB_HELD) {
        s_thrown_bomb = s_red_bomb;
        s_thrown_vars = s_red_vars;
    }
    if (s_thrown_bomb != 0 && !marker_alive(s_thrown_bomb, s_thrown_vars)) {
        s_thrown_bomb = 0;
        s_thrown_vars = 0;
    }
    const game::gaddr vars = bomb != 0 ? game::peek<std::uint32_t>(bomb + OMNI_MOBY_DATA) : 0;
    s_red_on = game::valid(vars);
    s_red_bomb = s_red_on ? bomb : 0;
    s_red_vars = s_red_on ? vars : 0;
}

// Whether a quad's matrix place is on a bomb's marker point.
bool on_marker(std::uint32_t matrix, game::gaddr vars) {
    if (!game::valid(vars)) {
        return false;
    }
    float gap = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float d = game::peek<float>(matrix + 0x30u + 4u * i) - game::peek<float>(vars + OMNI_BOMB_MARKER + 4u * i);
        gap += d * d;
    }
    return gap < kMarkerNear * kMarkerNear;
}

// FX_DrawWorldQuad: a quad of the held bomb's marker (its ALPHA, its matrix's place on the marker's point) is
// given the red colour words before the game's draws it. The record is the callback's own, on its stack.
template <class Original>
void on_world_quad(Original& original, std::uint32_t quad, std::uint32_t matrix, std::int32_t mode) {
    if ((s_red_on || s_thrown_bomb != 0) && game::reachable(quad, 0x90u) && game::reachable(matrix, 0x40u)
        && game::peek<std::uint32_t>(quad + 0x88u) == kMarkerAlphaLo
        && game::peek<std::uint32_t>(quad + 0x8Cu) == kMarkerAlphaHi) {
        if ((s_red_on && on_marker(matrix, s_red_vars))
            || (s_thrown_bomb != 0 && marker_alive(s_thrown_bomb, s_thrown_vars) && on_marker(matrix, s_thrown_vars))) {
            for (std::uint32_t i = 0; i < 4; ++i) {
                game::poke<std::uint32_t>(quad + 0x40u + 4u * i, kMarkerRed);
            }
            game::poke<std::uint32_t>(quad + 0x88u, kMarkerOpaqueLo);
        }
    }
    original(quad, matrix, mode);
}
}  // namespace

// Where a glove throws from: a point by his hand, `up` over his place (every throwing glove's own sum, the
// Bomb's 0x2C3C2C, Mine's 0x2C30AC, Doom's 0x2C8958, Decoy's 0x2D36B8; G1_BOMB_HAND_TURN / _OUT are all four's).
// Steady while he walks, unlike the held thing, which his hand's animation moves.
void hand_point(float up, float out[3]) {
    const float fx = game::peek<float>(game::hero_at(OMNI_HERO_FORWARD));
    const float fy = game::peek<float>(game::hero_at(OMNI_HERO_FORWARD + 4));
    const float yaw = std::atan2(fy, fx) + G1_BOMB_HAND_TURN;
    out[0] = game::peek<float>(game::hero_at(OMNI_HERO_POS)) + std::cos(yaw) * G1_BOMB_HAND_OUT;
    out[1] = game::peek<float>(game::hero_at(OMNI_HERO_POS + 4)) + std::sin(yaw) * G1_BOMB_HAND_OUT;
    out[2] = game::peek<float>(game::hero_at(OMNI_HERO_POS_Z)) + up;
}

// Where a throw (from `from`, velocity v units a tick, falling by `fall` a tick) first touches something, flown a tick
// at a time with the game's line test, as the Debug arc line; the held thing (0: none) skipped. False: nothing
// touched within kArcTicks.
static bool first_touch(std::uint32_t held, const float from[3], const float v[3], float fall, projectile::Shot& shot) {
    const omni_tick tick = game::read_tick();
    const float fs = tick.fs > 0.0f ? tick.fs : 1.0f;
    for (int i = 0; i < 3; ++i) {
        shot.point[i] = from[i];
        shot.velocity[i] = v[i];
    }
    shot.gravity = fall / (fs * fs);
    s_held_slot = game::valid(held) ? game::mod().moby_slot_of(held) : -1;  // not the thing itself, at his hand
    bool touched = false;
    for (int t = 0; t < kArcTicks && !touched; ++t) {
        const projectile::End end = projectile::fly(game::mod(), shot, fs, s_hero_slot, skip, nullptr);
        if (end == projectile::HIT_LEVEL || end == projectile::HIT_MOBY) {
            touched = true;
        } else if (end != projectile::FLYING) {
            break;
        }
    }
    s_held_slot = -1;
    return touched;
}

// The landing marker (at `marker` in the held thing's vars) put where its throw first touches something
// (first_touch). On flat ground that is the aim point; a wall or ledge in the way, there. Nothing touched within
// kArcTicks: the game's marker stays. Every throwing glove (gloves.cpp).
void place_marker(std::uint32_t held, std::uint32_t marker, const float from[3], const float v[3], float fall) {
    const game::gaddr vars = game::valid(held) ? game::peek<std::uint32_t>(held + OMNI_MOBY_DATA) : 0;
    if (!game::valid(vars)) {
        return;
    }
    projectile::Shot shot;
    if (!first_touch(held, from, v, fall, shot)) {
        return;
    }
    // Lifted off the surface along its normal (the exact touch point sat in or under the drawn floor; the game's own
    // marker, short of the curve, sits 0.1-0.4 above it), and tilted to that surface (the normal follows the place,
    // `marker` + 0x10 for every glove, as OMNI_BOMB_MARKER_NORMAL).
    const float n2 = shot.normal[0] * shot.normal[0] + shot.normal[1] * shot.normal[1] + shot.normal[2] * shot.normal[2];
    const bool unit = n2 > 0.25f && n2 < 2.25f;
    const float scale = unit ? 1.0f / std::sqrt(n2) : 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float n = unit ? shot.normal[i] * scale : (i == 2 ? 1.0f : 0.0f);
        game::poke<float>(vars + marker + 4u * i, shot.point[i] + n * kMarkerLift);
        if (unit) {
            game::poke<float>(vars + marker + kMarkerNormalAfter + 4u * i, n);
        }
    }
}

// The passive camera's landing point for a glove's throw from `from` (shared by every throwing glove, gloves.cpp):
// where the screen's middle points within G1_BOMB_AIM_REACH; past `most` across of the throw point (his hand, as the
// game measures its own throws: 0x2C3D1C, so it lands where the vanilla throw does; owner 1.2.341, it was measured
// from his feet, 0.86 short and to one side), where its line leaves that radius, dropped onto the ground (owner
// 1.2.225). False: no camera view.
bool aim_point(const float from[3], float most, float point[3], bool* capped) {
    if (capped != nullptr) {
        *capped = false;
    }
    if (!lock_cam::crosshair_aim_point(from, G1_BOMB_AIM_REACH, point)) {
        return false;
    }
    note_skips();
    const float gap = across(point, from);
    if (gap > most && gap > 1e-3f) {
        if (capped != nullptr) {
            *capped = true;
        }
        const float t = most / gap;
        for (int i = 0; i < 3; ++i) {
            point[i] = from[i] + (point[i] - from[i]) * t;
        }
        drop_to_ground(point);
    }
    return true;
}

namespace {

// ---- the glove ----

// The bomb the glove holds (its vars' bomb, in its held state), else 0.
game::gaddr held_bomb(std::uint32_t glove) {
    if (!game::valid(glove)) {
        return 0;
    }
    const game::gaddr vars = game::peek<std::uint32_t>(glove + OMNI_MOBY_DATA);
    if (!game::valid(vars)) {
        return 0;
    }
    const game::gaddr bomb = game::peek<std::uint32_t>(vars + OMNI_GLOVE_BOMB);
    return game::valid(bomb) && game::peek<std::uint8_t>(bomb + OMNI_MOBY_STATE) == G1_BOMB_HELD ? bomb : 0;
}

// The game's own unaimed throw with no enemy picked (0x2C3D1C, 0x2C3790): onto the point G1_BOMB_THROW_REACH along
// `row` from his hand (the game's: his first row), across at G1_BOMB_THROW_SPEED, up by the game's own solver
// (0x25BC48: t = the straight distance / speed, up = (dz + fall t^2 / 2) / t; owner 1.2.345: the whole-tick sum used
// before threw a little lower, 0.13 short), capped as the game caps it (fall x reach / speed / 2). The point is at
// his hand's height, so it lands past G1_BOMB_THROW_REACH (about 9.3 from the hand on flat ground).
void vanilla_throw(float v[3], const Pace& p, const float row[3]) {
    const float dx = row[0] * G1_BOMB_THROW_REACH;
    const float dy = row[1] * G1_BOMB_THROW_REACH;
    const float dz = row[2] * G1_BOMB_THROW_REACH;
    const float across = std::sqrt(dx * dx + dy * dy);
    const float speed = p.ft * G1_BOMB_THROW_SPEED;
    const float yaw = across > 1e-4f ? std::atan2(dy, dx) : game::peek<float>(game::hero_at(OMNI_HERO_FACING));
    v[0] = std::cos(yaw) * speed;
    v[1] = std::sin(yaw) * speed;
    const float t = std::sqrt(across * across + dz * dz) / speed;  // ticks to get there
    v[2] = t > 0.0f ? (dz + p.fall * t * t * 0.5f) / t : 0.0f;
    const float most = p.fall * (G1_BOMB_THROW_REACH / speed) * 0.5f;
    if (v[2] > most) {
        v[2] = most;
    }
}

// The game's own unaimed throw with no enemy picked, along his first row (vanilla_throw).
void plain_throw(float v[3], const Pace& p) {
    float row[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        row[i] = game::peek<float>(game::hero_at(OMNI_HERO_BASIS + 4u * i));
    }
    vanilla_throw(v, p, row);
}

// The two aims (owner 2026-12-16, docs-archive/BOMB-GLOVE-MODES.md, setting bomb_glove_aim): where the throw goes
// and the enemy it is thrown at (0: none; height: his aim height). False: no camera view.
// Floor (1.2.204-1.2.248): the screen's middle, but no further across than where the vanilla throw toward it lands
// (owner 1.2.345): past that, that landing point, and `vanilla` is the throw (`capped`). So aimed to the furthest the
// throw and its marker are the vanilla throw's, turned to the crosshair's way; a little nearer, a lob onto the
// point (throw_at) landing on it: no step between the two. Nothing touched (a drop ahead): the vanilla radius, the
// line dropped to the ground (aim_point). Then an enemy near that point (snap_enemy).
constexpr float kNoCap = 1.0e6f;

bool floor_mode(game::gaddr bomb, const float from[3], const Pace& p, float point[3], game::gaddr& enemy,
                float& height, bool& capped, float vanilla[3]) {
    capped = false;
    if (!aim_point(from, kNoCap, point)) {
        return false;
    }
    float row[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        row[i] = game::peek<float>(game::hero_at(OMNI_HERO_BASIS + 4u * i));
    }
    const float gx = point[0] - from[0], gy = point[1] - from[1];
    const float gap = std::sqrt(gx * gx + gy * gy);
    if (gap > 1e-3f) {
        const float level = std::sqrt(row[0] * row[0] + row[1] * row[1]);
        row[0] = gx / gap * level;
        row[1] = gy / gap * level;
    }
    vanilla_throw(vanilla, p, row);
    projectile::Shot land;
    if (first_touch(bomb, from, vanilla, p.fall, land)) {
        if (gap >= across(land.point, from)) {
            capped = true;
            for (int i = 0; i < 3; ++i) {
                point[i] = land.point[i];
            }
        }
    } else if (!aim_point(from, reach(), point)) {
        return false;
    }
    enemy = snap_enemy(point, height);
    return true;
}

// Crosshair: what the screen's middle looks at within the glove's reach from his middle (its line's reach column,
// 8.5 / gold 11, any direction), and the enemy only when the crosshair is right on him: the shared rule
// (lock_cam::crosshair_aim, as the other weapons'). Nothing met: the reach's end, dropped onto the ground below
// it, so it never lands further than the vanilla throw.
bool crosshair_mode(float point[3], game::gaddr& enemy, float& height) {
    lock_cam::CrosshairAim aim;
    if (!lock_cam::crosshair_aim(G1_ITEM_BOMB_GLOVE, aim)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        point[i] = aim.point[i];
    }
    enemy = aim.enemy;
    if (enemy != 0) {
        height = lock_cam::aim_height(enemy);
    } else if (!aim.hit) {
        note_skips();
        drop_to_ground(point);
    }
    return true;
}

// After the glove's update: this tick's aim, written into the bomb it held before it (still held, or thrown
// this tick), and the arc.
void aim(game::gaddr bomb) {
    s_arc_count = 0;
    const Pace p = pace();
    float from[3];
    throw_from(from);
    float point[3];
    game::gaddr enemy = 0;
    float height = 0.0f;
    bool capped = false;
    float vanilla[3] = {0.0f, 0.0f, 0.0f};
    if (p.speed <= 0.0f || !(s_crosshair ? crosshair_mode(point, enemy, height)
                                         : floor_mode(bomb, from, p, point, enemy, height, capped, vanilla))) {
        s_target = 0;
        mark_red(0);
        return;  // no camera view: the game's own aim stays
    }
    if (enemy != 0) {
        place_of(enemy, point);
        point[2] += height;
    }
    if (s_trace && (enemy != 0) != (s_target != 0)) {
        game::mod().info(enemy != 0 ? "bomb glove: snaps to an enemy" : "bomb glove: aims at the screen's middle");
    }
    s_target = enemy;
    s_target_height = height;
    lock_cam::note_own_lock(enemy != 0);  // the crosshair is red with the marker (G1_LOOKS_FOR_OWN_LOCK)

    // Red on a bomb still in the glove; one thrown this tick while red keeps its red marker (mark_red).
    mark_red(enemy != 0 && bomb != 0 && game::peek<std::uint8_t>(bomb + OMNI_MOBY_STATE) == G1_BOMB_HELD ? bomb : 0);
    // At its furthest (floor_mode, no enemy) it is the vanilla throw itself toward the crosshair, its marker placed by
    // the same rule as when not aiming (`unaimed_marker`): aimed to the end and let go, it only turns from the
    // crosshair's way to his facing (owner 1.2.345; 1.2.343 let the game draw it, which judders: its marker is
    // worked out in pieces that shift from tick to tick; 1.2.344 threw along his facing, which he keeps standing).
    const bool vanilla_end = capped && enemy == 0;
    float v[3];
    if (vanilla_end) {
        for (int i = 0; i < 3; ++i) {
            v[i] = vanilla[i];
        }
    } else {
        throw_at(v, from, point, p);
    }
    if (bomb != 0) {
        const game::gaddr vars = game::peek<std::uint32_t>(bomb + OMNI_MOBY_DATA);
        if (game::valid(vars)) {
            write_velocity(vars, v);
            // On the floor point (not an enemy's body: the game's marker shows where it meets him), while held.
            if (enemy == 0 && game::peek<std::uint8_t>(bomb + OMNI_MOBY_STATE) == G1_BOMB_HELD) {
                place_marker(bomb, OMNI_BOMB_MARKER, from, v, p.fall);
            }
        }
    }
    if (s_arc_on && lob::arc_shown()) {
        s_held_slot = bomb != 0 ? game::mod().moby_slot_of(bomb) : -1;
        work_out_arc(from, v, p);
        s_held_slot = -1;
    }
}

// ---- the glove's update (gloves.cpp hooks it and calls these round the game's) ----

game::gaddr s_glove_bomb = 0;   // the bomb the glove held before its update
game::gaddr s_glove_vars = 0;   // its vars

// The Active Camera (Vanilla), before the game's update: no lead (the throw reads these this update: its path's
// enemy, worked out in the bomb's update before).
void follow_camera_before() {
    if (game::valid(s_glove_vars)) {
        game::poke<std::uint32_t>(s_glove_vars + OMNI_BOMB_LEAD_TARGET, 0);
        game::poke<std::int32_t>(s_glove_vars + OMNI_BOMB_LEAD_TICKS, 0);
    }
}

// The Active Camera (Vanilla), after it: the game's throw, its enemy pick undone.
void follow_camera_after() {
    const game::gaddr picked_at = game::hero_at(OMNI_HERO_GLOVE_TARGET);
    if (game::peek<std::uint32_t>(picked_at) == 0) {
        return;  // nothing picked: the game's own throw is already the plain one
    }
    game::poke<std::uint32_t>(picked_at, 0);
    const Pace p = pace();
    if (!game::valid(s_glove_vars) || p.ft <= 0.0f) {
        return;
    }
    float v[3];
    plain_throw(v, p);
    if (game::peek<std::uint8_t>(s_glove_bomb + OMNI_MOBY_STATE) == G1_BOMB_FLYING) {
        // Thrown this update: the throw also carries his displacement when grinding or on a moving thing
        // (0x2AE2E4..0x2AE318).
        if (game::peek<std::int32_t>(game::hero_at(OMNI_HERO_CONTROL_MODE)) == G1_MODE_GRIND
            || game::peek<std::uint32_t>(game::hero_at(OMNI_HERO_PLATFORM)) != 0) {
            for (std::uint32_t i = 0; i < 3; ++i) {
                v[i] += game::peek<float>(game::hero_at(OMNI_HERO_DISPLACEMENT + 4u * i));
            }
        }
    }
    write_velocity(s_glove_vars, v);
    if (s_trace && !s_said_follow) {
        s_said_follow = true;
        game::mod().info("bomb glove: the game's enemy pick undone (Active Camera (Vanilla))");
    }
}
// ---- the bomb in flight ----

Bomb* find(game::gaddr o) {
    for (Bomb& b : s_bombs) {
        if (b.moby == o) {
            return &b;
        }
    }
    return nullptr;
}

// Its first update in flight, thrown in the passive camera: the mod flies it from here.
Bomb* start(game::gaddr o, game::gaddr vars, const Pace& p) {
    Bomb* b = nullptr;
    for (Bomb& c : s_bombs) {
        if (c.moby == 0 || deleted(c.moby)) {
            b = &c;
            break;
        }
    }
    if (b == nullptr) {
        return nullptr;  // eight in flight: the game flies this one
    }
    *b = Bomb{};
    b->moby = o;
    b->cls = game::peek<std::uint32_t>(o + OMNI_MOBY_CLASS);
    b->slot = game::mod().moby_slot_of(o);
    place_of(o, b->shot.point);
    for (std::uint32_t i = 0; i < 3; ++i) {
        b->shot.velocity[i] = game::peek<float>(vars + OMNI_BOMB_VELOCITY + 4u * i);  // the mod's throw
    }
    b->shot.gravity = p.gravity;
    if (s_target != 0) {
        b->target = s_target;
        b->target_cls = game::peek<std::uint32_t>(s_target + OMNI_MOBY_CLASS);
        b->target_height = s_target_height;
    }
    if (s_trace) {
        char line[96];
        std::snprintf(line, sizeof line, "bomb glove: throws (slot %d)%s", b->slot,
                      s_target != 0 ? ", homing on its enemy" : "");
        game::mod().info(line);
    }
    return b;
}

// Homing (owner 1.2.204, back in 1.2.224): each tick the bomb is re-aimed with the throw's lob (`throw_at`, owner
// 1.2.227) at its enemy where he is now (his aim height). Standing still, that is the point it was thrown at, so its
// path doesn't change. Dead, deleted or gone: it flies on as it is.
void home(Bomb& b, const Pace& p) {
    if (b.target == 0) {
        return;
    }
    if (deleted(b.target) || game::peek<std::uint32_t>(b.target + OMNI_MOBY_CLASS) != b.target_cls
        || !lock_cam::live_enemy(b.target)) {
        b.target = 0;
        return;
    }
    float to[3];
    place_of(b.target, to);
    to[2] += b.target_height;
    throw_at(b.shot.velocity, b.shot.point, to, p);
}
template <class Original>
void on_bomb(Original& original, std::uint32_t o) {
    Bomb* b = game::valid(o) ? find(o) : nullptr;
    // Off (the hook is taken whatever the setting, connect.h): the game's own flight, except a bomb it already
    // flies (it was switched off at a quiet moment, so none should be).
    if (!game::valid(o) || (!s_modified && b == nullptr)) {
        original(o);
        return;
    }
    if (b != nullptr && game::peek<std::uint32_t>(o + OMNI_MOBY_CLASS) != b->cls) {
        *b = Bomb{};  // the slot was reused for something else
        b = nullptr;
    }
    const game::gaddr vars = game::peek<std::uint32_t>(o + OMNI_MOBY_DATA);
    if (game::peek<std::uint8_t>(o + OMNI_MOBY_STATE) != G1_BOMB_FLYING || !game::valid(vars)) {
        if (b != nullptr) {
            *b = Bomb{};
        }
        original(o);
        return;
    }
    const Pace p = pace();
    if (b == nullptr) {
        // Only a bomb thrown with the mod's aim (while aiming in the passive camera), before it touched anything.
        if (!tags::has(tags::Tag::Aiming) || game::peek<std::int16_t>(vars + OMNI_BOMB_LANDED) != 0) {
            original(o);
            return;
        }
        b = start(o, vars, p);
        if (b == nullptr) {
            original(o);
            return;
        }
    }
    ++b->ticks;
    place_of(o, b->shot.point);  // the game's place is the bomb's
    b->shot.gravity = p.gravity;
    if (b->asked == 0) {
        home(*b, p);
    }
    note_skips();
    projectile::Shot ahead = b->shot;
    const projectile::End end = projectile::fly(game::mod(), ahead, p.fs, b->slot, skip, nullptr);
    write_velocity(vars, b->shot.velocity);
    if (end == projectile::HIT_LEVEL || end == projectile::HIT_MOBY) {
        ++b->asked;
        game::poke<std::int16_t>(vars + OMNI_BOMB_LANDED, 1);  // any touch sets a landed bomb off
    }
    const bool landed_before = game::peek<std::int16_t>(vars + OMNI_BOMB_LANDED) != 0;
    original(o);
    if (game::peek<std::uint8_t>(o + OMNI_MOBY_STATE) != G1_BOMB_FLYING) {
        if (s_trace) {
            char line[96];
            std::snprintf(line, sizeof line, "bomb glove: goes off after %d ticks%s", b->ticks,
                          b->asked > 0 ? " (the mod's test touched)" : " (the game's own touch or fuse)");
            game::mod().info(line);
        }
        *b = Bomb{};
        return;
    }
    if ((!landed_before && game::peek<std::int16_t>(vars + OMNI_BOMB_LANDED) != 0) || b->asked > kAskedMost) {
        if (s_trace) {
            game::mod().info(b->asked > kAskedMost ? "bomb glove: the game didn't set it off: left to the game"
                                                   : "bomb glove: the game's own test stopped it: left to the game");
        }
        *b = Bomb{};
        return;
    }
    if (b->asked == 0) {
        b->shot.velocity[2] -= p.fall;  // it falls (the game's own fall, 0x2AF2D0)
    }
}

}  // namespace

void unpick_before(std::uint32_t glove, bool trace) {
    s_trace = s_trace || trace;
    s_glove_bomb = held_bomb(glove);
    s_glove_vars = s_glove_bomb != 0 ? game::peek<std::uint32_t>(s_glove_bomb + OMNI_MOBY_DATA) : 0;
    follow_camera_before();
}

void unpick_after() {
    follow_camera_after();
}

void before_glove(std::uint32_t glove) {
    if (!s_modified) {
        return;
    }
    s_glove_bomb = held_bomb(glove);
    s_glove_vars = s_glove_bomb != 0 ? game::peek<std::uint32_t>(s_glove_bomb + OMNI_MOBY_DATA) : 0;
}

// The passive camera, not aiming: the game's own throw (its velocity in the held bomb, as the glove's update and the
// unpick left it), its marker placed by the mod's rule (place_marker), as while aiming. The game's own marker is
// worked out in pieces short of the curve and shifts as they move, so the two never matched (owner 1.2.344).
void unaimed_marker() {
    if (!tags::has(tags::Tag::PassiveCamera) || !game::valid(s_glove_vars)
        || game::peek<std::uint8_t>(s_glove_bomb + OMNI_MOBY_STATE) != G1_BOMB_HELD) {
        return;
    }
    const Pace p = pace();
    if (p.ft <= 0.0f) {
        return;
    }
    float from[3];
    throw_from(from);
    float v[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        v[i] = game::peek<float>(s_glove_vars + OMNI_BOMB_VELOCITY + 4u * i);
    }
    place_marker(s_glove_bomb, OMNI_BOMB_MARKER, from, v, p.fall);
}

void after_glove(std::uint32_t /*glove*/) {
    if (!s_modified) {
        return;
    }
    if (!tags::has(tags::Tag::Aiming)) {
        s_said = false;
        s_target = 0;
        mark_red(0);
        s_arc_count = 0;
        unaimed_marker();
        return;
    }
    s_said_follow = false;
    aim(s_glove_bomb);  // the passive camera: its own look shown by gloves.cpp (G1_MARK_AIMS_WITH_LOOK)
    if (s_trace && !s_said) {
        s_said = true;
        game::mod().info(s_crosshair ? "bomb glove: aims with the passive camera (crosshair)"
                                     : "bomb glove: aims with the passive camera (floor)");
    }
}

bool load(openrac::Mod& mod, bool on, bool trace, bool arc_line, bool crosshair, std::string& why) {
    s_trace = trace;
    s_crosshair = crosshair;
    s_arc_on = arc_line;
    if (!connect::first()) {
        // A setting changed while playing (connect.h): on or off, the bombs it flies keep flying.
        s_modified = on && s_hooked;
        return s_modified;
    }
    s_modified = false;
    s_hooked = false;
    s_arc_count = 0;
    s_said = false;
    s_said_follow = false;
    s_target = 0;
    s_glove_bomb = 0;
    s_glove_vars = 0;
    for (Bomb& b : s_bombs) {
        b = Bomb{};
    }
    if (!mod.has_collision_line()) {
        if (on) {
            why = " Modified Bomb Glove: this OpenRAC has no line test.";
        }
        return false;
    }
    try {
        mod.hook<hp::Moby_Class121_Update>([](auto original, std::uint32_t bomb) { on_bomb(original, bomb); });
    } catch (const openrac::Error& e) {
        if (on) {
            why = std::string(" Modified Bomb Glove: unavailable (") + e.what() + ").";
        }
        return false;
    }
    try {
        mod.hook<hp::FX_DrawWorldQuad>([](auto original, std::uint32_t quad, std::uint32_t matrix, std::int32_t mode) {
            on_world_quad(original, quad, matrix, mode);
        });
    } catch (const openrac::Error& e) {
        mod.warn(std::string("Modified Bomb Glove: no red landing marker (") + e.what() + ").");
    }
    s_red_on = false;
    s_red_bomb = 0;
    s_red_vars = 0;
    s_thrown_bomb = 0;
    s_thrown_vars = 0;
    s_hooked = true;
    s_modified = on;
    return on;
}
bool busy() {
    for (const Bomb& b : s_bombs) {
        if (b.moby != 0) {
            return true;
        }
    }
    return s_thrown_bomb != 0;
}

int arc_lines(debug_view::Line* out, int max) {
    const int n = s_arc_count < max ? s_arc_count : max;
    for (int i = 0; i < n; ++i) {
        out[i] = s_arc[i];
    }
    return n;
}

}  // namespace omni_controls::rac1::bomb_glove
