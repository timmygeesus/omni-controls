// SPDX-License-Identifier: GPL-3.0-or-later
//
// "Modified Suck Cannon" (modified_suck_cannon, suck_cannon.h), with the profile G1_SHOT_STRAIGHT (weapons.h). How the
// game fires and flies its shots: docs-archive/SUCK-CANNON.md.
//
// The shot is the mod's own projectile (projectile.h), and the enemy the cannon fires rides on it:
// - at the fire: the gun's own target search finds nothing (the level's moby update list is empty for
//   that one update), so the game picks no target; the enemy leaves at its class's full size; the
//   velocity the gun gave it, less Ratchet's own movement (the gun adds hero +0x100, L00 0x2DC874),
//   times G1Shot::speed and suck_cannon_speed, is the projectile's; it starts where the gun put the enemy (the
//   gun's joint); the mod drives the enemy (moby_drive): its own update, and with it the game's whole flight
//   (gravity, homing, growing, sweep, bouncing, its own moves such as a hover), no longer runs;
// - with suck_cannon_arc, at the fire it is aimed, at that speed, in an arc onto where it should land (launch,
//   below); else it flies straight along the gun's aim;
// - each level tick, after it: the projectile flies (its arc, falling, or straight), re-aimed at the crosshair's
//   enemy if it has one; the game's line test checks the way (past Ratchet, his gun and the other shots'
//   enemies); the enemy is put with its body's middle (its drawn joints) on the line (measure_body);
// - it bursts where it hits something, and with suck_cannon_range_burst also in the air once over
//   G1_SUCK_SHOT_REACH from Ratchet (the game's own range). An object it hits is sent the game's own hit (G1_SUCK_SHOT_*). The enemy is then let
//   go, stopped, at the point (its place there), and the game's own flight bursts it on the next tick as
//   too slow (sparks, debris, its deletion: the game's). One that hits nothing (a pit) is removed
//   quietly once G1_SUCK_SHOT_FALL_MOST below Ratchet or after G1_SUCK_SHOT_LIFE_MOST;
// - with "Suck Cannon blast" (suck_cannon_blast), where it ends the mod's blast hits what is around it, as
//   the game's explosions do (G1Blast): the normal cannon's as big as its shot's hit ball, the gold one's the
//   game's own gold blast (weapons.h G1_SUCK_BLAST_*); the game's own gold blast (the burst, next tick) is taken
//   back (on_moby_hit), so it doesn't add up.
// The game finds a flight record through a getter of the enemy's class, which the mod can't call
// (planet code). The mod finds it once, when the cannon fires: the place among the enemy's variables
// (or a pointer among them) whose mode goes from held to fired, with a life written.
#include "rac1/suck_cannon.h"

#include "openrac/games/rac1.hpp"

#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/keeps_target.h"
#include "rac1/lob.h"
#include "rac1/lock_cam.h"
#include "rac1/projectile.h"
#include "rac1/tags.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace omni_controls::rac1::suck_cannon {

using game::hero_at;
using game::peek;
using game::poke;

namespace {

namespace hp = ::openrac::rac1;

bool s_trace = false;
bool s_on = false;                  // setting modified_suck_cannon (its hook taken whatever it is, connect.h)
bool s_blast = false;               // setting suck_cannon_blast
bool s_face_camera = false;         // setting suck_cannon_face_camera
ShotSettings s_shot;                // settings suck_cannon_arc, suck_cannon_speed, suck_cannon_range_burst
bool s_arc_line = false;            // Debug setting arc_lines
float s_shot_speed = 0.0f;          // the last shot's speed, units a tick at frame scale 1 (0: none fired yet)
bool s_infinite = false;            // Debug setting suck_infinite_ammo
bool s_infinite_on = false;         // ...switched on (the End key switches it)
bool s_pull_aim = false;            // setting suck_cannon_pull_aim
bool s_pulled_at = false;           // ...the pull's pitch was given this tick
float s_pull_pitch = 0.0f;          // ...and what it was
bool s_take_back = false;           // ...and the game's own gold blast is taken back (on_moby_hit held)

// The profile this setting gives the Suck Cannon's shots.
constexpr const G1Shot& kShot = G1_SHOT_STRAIGHT;

// A stopped enemy's hit sphere while the game bursts it: so small that the burst's own sweep touches
// nothing (the mod has already sent the hit).
constexpr float kBurstRadius = 0.01f;
// The Debug ball on a shot in flight (suck_shot_ball; the projectile itself is a point).
constexpr float kShotBall = 0.1f;

// The shots in flight, each with the enemy it carries.
constexpr int kFlyingMax = G1_SUCK_CANNON_SLOTS_GOLD;
struct Flying {
    openrac::gaddr moby = 0;    // the enemy it carries
    openrac::gaddr cls = 0;     // its class, to know the moby wasn't reused for another object
    openrac::gaddr record = 0;  // its flight record
    int slot = -1;              // its slot (driven by the mod)
    float body[3] = {};         // its body's middle from its place (measure_body)
    int joints = 0;             // how many of its joints were read last (the trace's)
    bool hidden = false;        // hidden for its first picture (suck_cannon_fired_pose)
    float cull_radius = 0.0f;   // its culling sphere's radius (place_on_shot)
    int drawn = -1;             // the trace's: drawn in the last picture (1, 0; -1 not known yet)
    // The last reading, for the trace only (1.2.287): all from its place as it was when read.
    struct Reading {
        float place[3] = {};  // its place (+0x10) when read
        float mid[3] = {};    // the joints' box middle
        float box[3] = {};    // the box's size
        float mean[3] = {};   // the joints' average
        float root[3] = {};   // joint 0
        bool used = false;    // taken (not over kBodyFar)
    } reading;
    float turn[3][3] = {};      // its turn (rows forward, side, up; each of length 1): read at the fire, or the camera's way
    float row_len[3] = {};      // its rows' lengths (its size), kept when the turn is written
    float own_body[3] = {};     // its body's middle from its place in its own rows (the spin turns it with it)
    float axis[3] = {};         // what it turns round, fixed at the fire (spin_axis, suck_cannon_spin_way)
    float roll = 0.0f;          // how far it has turned round it
    projectile::Shot shot;
    int ticks = 0;
    openrac::gaddr target = 0;      // the enemy it heads at (0: none)
    openrac::gaddr target_cls = 0;  // its class, to know it wasn't reused
    float target_height = 0.0f;     // where on it
};
Flying s_flying[kFlyingMax];

// The shots just let go, by their enemy's slot: the game bursts them next tick, and its gold blast's
// hits (attacker that slot) are taken back. Kept a few ticks, then forgotten.
constexpr int kBurstTicks = 4;
struct Bursting {
    int slot = -1;
    int ticks = 0;
};
Bursting s_bursting[kFlyingMax];

// What the line test passes over this tick: Ratchet, the thing in his hand (the gun), the enemies on
// the shots.
int s_hero_slot = -1;
int s_item_slot = -1;
// The target of the shot flying now, while it counts (a fired shot keeps its target, keeps_target.h): the other
// enemies on its way are passed through (keeps_target::passes). 0: none (it hits what it meets).
openrac::gaddr s_kept_target = 0;
int s_passed = 0;  // ...how many it passed this tick (the trace)

bool skip(int slot) {
    if (slot == s_hero_slot || slot == s_item_slot) {
        return true;
    }
    for (const Flying& f : s_flying) {
        if (f.moby != 0 && f.slot == slot) {
            return true;
        }
    }
    if (s_kept_target != 0 && keeps_target::passes(s_kept_target, lock_cam::moby_in_slot(slot))) {
        ++s_passed;
        return true;
    }
    return false;
}

using game::deleted;

// Small vector sums (3 floats each).
float dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

float length(const float* v) {
    return std::sqrt(dot(v, v));
}

void cross(const float* a, const float* b, float* out) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

float frame_scale() {
    const float fs = game::disc().frame_scale != 0 ? game::game_float(game::disc().frame_scale) : 0.0f;
    return fs > 0.5f && fs < 2.0f ? fs : 1.0f;
}

// The Suck Cannon is gold now (the game's own flag; not known = not gold).
bool gold() {
    return game::disc().weapon_gold != 0 && peek<std::uint8_t>(game::disc().weapon_gold + G1_ITEM_SUCK_CANNON) != 0;
}

// The enemy the Suck Cannon fires: the first one in his slots, as the game takes it.
openrac::gaddr first_held() {
    const int slots = gold() ? G1_SUCK_CANNON_SLOTS_GOLD : G1_SUCK_CANNON_SLOTS;
    for (int i = 0; i < slots; ++i) {
        const openrac::gaddr o = peek<std::uint32_t>(hero_at(OMNI_HERO_CARRIED) + 4u * static_cast<std::uint32_t>(i));
        if (o != 0) {
            return game::valid(o) ? o : 0;
        }
    }
    return 0;
}

bool still_held(openrac::gaddr o) {
    for (int i = 0; i < G1_SUCK_CANNON_SLOTS_GOLD; ++i) {
        if (peek<std::uint32_t>(hero_at(OMNI_HERO_CARRIED) + 4u * static_cast<std::uint32_t>(i)) == o) {
            return true;
        }
    }
    return false;
}

// Where an enemy class may keep its flight record: in its variables, or through a pointer among
// them (Veldin 1's two kinds: variables + 0xD0, and the pointer at variables + 0x14).
constexpr std::uint32_t kInlineSpan = 0x300;   // bytes of its variables looked through, 16 at a time
constexpr std::uint32_t kPointerSpan = 0x100;  // bytes of its variables looked through for a pointer
constexpr int kCandidatesMax = 32;

bool record_address(openrac::gaddr a) {
    return game::valid(a) && (a & 15u) == 0;  // the launch writes it 16 bytes at a time
}

// The places that could be the enemy's flight record in mode mode.
int candidates(openrac::gaddr moby, std::int16_t mode, openrac::gaddr* out) {
    const openrac::gaddr vars = peek<std::uint32_t>(moby + OMNI_MOBY_DATA);
    if (!game::valid(vars)) {
        return 0;
    }
    int n = 0;
    auto consider = [&](openrac::gaddr a) {
        if (n < kCandidatesMax && record_address(a) && peek<std::int16_t>(a + OMNI_FLIGHT_MODE) == mode) {
            out[n++] = a;
        }
    };
    for (openrac::gaddr a = (vars + 15u) & ~15u; a < vars + kInlineSpan; a += 16u) {
        consider(a);
    }
    for (std::uint32_t off = 0; off < kPointerSpan; off += 4u) {
        consider(peek<std::uint32_t>(vars + off));
    }
    return n;
}

// Of the places held before the shot, the one the launch made a fired record (0: none, or not one).
openrac::gaddr fired_record(const openrac::gaddr* held, int n) {
    openrac::gaddr found = 0;
    for (int i = 0; i < n; ++i) {
        const std::int32_t life = peek<std::int32_t>(held[i] + OMNI_FLIGHT_LIFE);
        if (peek<std::int16_t>(held[i] + OMNI_FLIGHT_MODE) == G1_FLIGHT_FIRED && life > 0 && life <= G1_FLIGHT_LIFE_MAX) {
            if (found != 0 && found != held[i]) {
                return 0;
            }
            found = held[i];
        }
    }
    return found;
}

// Gives a fired enemy its class's full size (the flight stops growing it there).
void full_size(openrac::gaddr o) {
    const openrac::gaddr cls = peek<std::uint32_t>(o + OMNI_MOBY_CLASS);
    if (game::valid(cls)) {
        poke<float>(o + OMNI_MOBY_SCALE, peek<float>(cls + OMNI_CLASS_SCALE));
    }
}

// Where the enemy's body is drawn from its place: the average of all its joints as last drawn
// (moby_joint_position) less its place, the whole offset. One rule for every enemy, whatever its fired
// animation does (Pokitaru's fish and Gaspar's dogs curl up round their place, Oltanis' robots keep their
// body over it; the game plays each kind's own "fired" sequence, record +0x70 byte 6: docs-archive/SUCK-CANNON.md).
// 1.2.288 (the owner's 1.2.287 log): the drawn joints move exactly with the place tick after tick (no lag
// of the picture), so the part along the line is kept too (1.2.177-1.2.287 dropped it: shots fired up or down
// sat behind the body); and the average, not the box's middle (one far joint, the Oltanis robot's antenna,
// pulled the box's middle up). No joints read (a port without the call, a moby without a skeleton) or an
// average far off (not drawn since the fire): the last offset kept, at first none (its place on the line).
constexpr int kJointsMax = 128;
constexpr int kSpinFrom = 2;  // the spin's first tick: its offset is read up to it, unspun (spin, below)
constexpr int kTraceBodyTick = 25;  // the trace names the offset once, after the fired animation has blended in (20 ticks)
constexpr float kBodyFar = 4.0f;  // a body's middle further than this from its place: not its drawing

void measure_body(Flying& f) {
    float lo[3] = {0, 0, 0};
    float hi[3] = {0, 0, 0};
    float sum[3] = {0, 0, 0};  // the trace's
    int n = 0;
    for (int j = 0; j < kJointsMax; ++j) {
        float p[3];
        if (!game::mod().moby_joint_position(f.slot, j, p)) {
            break;
        }
        for (int i = 0; i < 3; ++i) {
            lo[i] = n == 0 ? p[i] : std::min(lo[i], p[i]);
            hi[i] = n == 0 ? p[i] : std::max(hi[i], p[i]);
            sum[i] += p[i];
            if (j == 0) {
                f.reading.root[i] = p[i];
            }
        }
        ++n;
    }
    f.joints = n;
    f.reading.used = false;
    if (n == 0) {
        return;
    }
    float off[3];
    float off2 = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float place = peek<float>(f.moby + OMNI_MOBY_POS + 4u * i);
        f.reading.place[i] = place;
        f.reading.mid[i] = (lo[i] + hi[i]) * 0.5f;
        f.reading.box[i] = hi[i] - lo[i];
        f.reading.mean[i] = sum[i] / static_cast<float>(n);
        off[i] = f.reading.mean[i] - place;
        off2 += off[i] * off[i];
    }
    if (off2 <= kBodyFar * kBodyFar) {
        if (s_shot.spin <= 0.0f || f.ticks <= kSpinFrom) {  // spinning: its offset turns with it (spin), not read
            for (int i = 0; i < 3; ++i) {
                f.body[i] = off[i];
            }
            for (int r = 0; r < 3; ++r) {
                f.own_body[r] = dot(off, f.turn[r]);
            }
        }
        f.reading.used = true;
    }
}

// "Modified Suck Cannon: fired enemies leave in their flying pose" (suck_cannon_fired_pose, owner 1.2.288: never see a
// fired enemy curl up). The launch starts the kind's fired sequence (record +0x70 byte 6) with a 20-tick blend from
// the pose it had in the gun (MobyStartSequence L00 0x2588B8, memory.h above OMNI_MOBY_ANIM_RATE); the mod drives
// the enemy, so its animation never moves on (the 1.2.287 log: the pose frozen from its 2nd tick), and the first
// picture showed the pose from the gun. Right after the launch the blend is ended: blended from the fired
// sequence's own start key to itself, as the game leaves a finished blend (+0x52 = +0x53; the game's own
// clean-up, 0x250718, then frees the snapshot slot). And it is hidden (moby_hide) for the picture after the fire,
// shown on its first flying tick, in case the picture doesn't follow the fields at once.
bool settle_pose(openrac::gaddr o) {
    const std::uint8_t to = peek<std::uint8_t>(o + OMNI_MOBY_PREV_SEQ);
    const openrac::gaddr cls = peek<std::uint32_t>(o + OMNI_MOBY_CLASS);
    if (to == 0xFF || !game::valid(cls)) {
        return false;
    }
    const openrac::gaddr seq = peek<std::uint32_t>(cls + OMNI_CLASS_SEQS + 4u * to);
    if (!game::valid(seq)) {
        return false;
    }
    poke<std::uint8_t>(o + OMNI_MOBY_SEQ, to);
    poke<std::uint8_t>(o + OMNI_MOBY_FRAME, peek<std::uint8_t>(o + OMNI_MOBY_NEXT));
    poke<std::uint32_t>(o + OMNI_MOBY_FRAME_DATA, peek<std::uint32_t>(o + OMNI_MOBY_NEXT_DATA));
    poke<std::uint8_t>(o + OMNI_MOBY_SEQ_CUES, peek<std::uint8_t>(seq + OMNI_SEQ_TRIGGER_COUNT));
    poke<float>(o + OMNI_MOBY_ANIM_TIME, 0.0f);
    return true;
}

// Trace: a moby's animation fields (blended from > to, keys, fraction, step, key data).
std::string anim_note(openrac::gaddr o) {
    char s[160];
    std::snprintf(s, sizeof s, "seq %#x>%#x key %d>%d t %.3f rate %.3f data %#x>%#x", peek<std::uint8_t>(o + OMNI_MOBY_SEQ),
                  peek<std::uint8_t>(o + OMNI_MOBY_PREV_SEQ), peek<std::uint8_t>(o + OMNI_MOBY_FRAME), peek<std::uint8_t>(o + OMNI_MOBY_NEXT),
                  peek<float>(o + OMNI_MOBY_ANIM_TIME), peek<float>(o + OMNI_MOBY_ANIM_RATE), peek<std::uint32_t>(o + OMNI_MOBY_FRAME_DATA),
                  peek<std::uint32_t>(o + OMNI_MOBY_NEXT_DATA));
    return s;
}

// Trace (1.2.287, to find why fired enemies aren't centred on the shot): the shot's first kTraceEvery ticks one
// line each, then every kTraceStep-th. Every point is given from its place as read (P), in the world and in its
// own rows (front, left, up: its turn is fixed the whole flight), so a lag of the picture behind the place
// shows as a jump along the velocity from tick to tick.
constexpr int kTraceEvery = 30;
constexpr int kTraceStep = 5;

void own(const Flying& f, const float (&w)[3], float (&out)[3]) {
    for (int r = 0; r < 3; ++r) {
        out[r] = dot(w, f.turn[r]);
    }
}

void trace_body(const Flying& f) {
    if (!s_trace || (f.ticks > kTraceEvery && f.ticks % kTraceStep != 0)) {
        return;
    }
    const Flying::Reading& r = f.reading;
    float mid[3], root[3], mean[3], shot[3];
    for (int i = 0; i < 3; ++i) {
        mid[i] = r.mid[i] - r.place[i];
        root[i] = r.root[i] - r.place[i];
        mean[i] = r.mean[i] - r.place[i];
        shot[i] = f.shot.point[i] - r.place[i];
    }
    float om[3], orr[3], oe[3], os[3], ov[3];
    own(f, mid, om);
    own(f, root, orr);
    own(f, mean, oe);
    own(f, shot, os);
    own(f, f.shot.velocity, ov);
    char line[512];
    std::snprintf(line, sizeof line,
                  "suck body t%d (%d joints%s): own rows (front, left, up) from P | v %.3f %.3f %.3f | middle %.2f %.2f %.2f"
                  " | box %.2f %.2f %.2f (world x y z) | mean %.2f %.2f %.2f | joint 0 %.2f %.2f %.2f | shot %.2f %.2f %.2f"
                  " | body (world) %.2f %.2f %.2f",
                  f.ticks, f.joints, f.joints == 0 ? ", none read" : r.used ? "" : ", too far: not used", ov[0], ov[1], ov[2], om[0], om[1],
                  om[2], r.box[0], r.box[1], r.box[2], oe[0], oe[1], oe[2], orr[0], orr[1], orr[2], os[0], os[1], os[2], f.body[0],
                  f.body[1], f.body[2]);
    std::string out = line;
    out += f.hidden ? " | hidden in the last picture" : "";
    if (f.ticks <= 3 || f.ticks == kTraceBodyTick) {
        out += " | " + anim_note(f.moby);
    }
    game::mod().info(out.c_str());
}

// Trace, once a shot (tick kTraceBodyTick): every joint in its own rows from its place, 6 to a line (where the
// box's ends are: an antenna or tail pulls the box's middle off the body).
void trace_joints(const Flying& f) {
    if (!s_trace || f.ticks != kTraceBodyTick) {
        return;
    }
    const Flying::Reading& r = f.reading;
    std::string line;
    char part[64];
    for (int j = 0; j < f.joints; ++j) {
        float p[3];
        if (!game::mod().moby_joint_position(f.slot, j, p)) {
            break;
        }
        const float w[3] = {p[0] - r.place[0], p[1] - r.place[1], p[2] - r.place[2]};
        float o[3];
        own(f, w, o);
        if (j % 6 == 0) {
            line = "suck body joints (front left up):";
        }
        std::snprintf(part, sizeof part, " %d: %.2f %.2f %.2f;", j, o[0], o[1], o[2]);
        line += part;
        if (j % 6 == 5 || j + 1 == f.joints) {
            game::mod().info(line.c_str());
        }
    }
}

// "Modified Suck Cannon: fired enemies face the camera's way" (suck_cannon_face_camera, owner 1.2.286): at the
// fire its turn becomes upright with its front (first row) the way the camera looks, level (the crosshair's
// view: the passive camera's view, else OpenRAC's camera): the turn its flight starts from (the spin, below, turns
// it on from there). Looks only. Off: it keeps the turn the gun gave it (pulled in, the game turns it toward the gun, so it
// faces Ratchet). The rows are the turn it is drawn with (its angles +0x40 stay 0 for a carried enemy).
void read_turn(Flying& f) {
    for (std::uint32_t r = 0; r < 3; ++r) {
        float len2 = 0.0f;
        for (std::uint32_t i = 0; i < 3; ++i) {
            f.turn[r][i] = peek<float>(f.moby + OMNI_MOBY_ROWS + 16u * r + 4u * i);
            len2 += f.turn[r][i] * f.turn[r][i];
        }
        f.row_len[r] = std::sqrt(len2);
        for (std::uint32_t i = 0; i < 3; ++i) {
            f.turn[r][i] = f.row_len[r] > 0.0f ? f.turn[r][i] / f.row_len[r] : (r == i ? 1.0f : 0.0f);
        }
    }
}

// The camera's way, level: its turn for the whole flight. Looking straight up or down: the gun's turn kept.
void face_camera(Flying& f) {
    openrac_camera view;
    if (!s_face_camera || !lock_cam::crosshair_view(view)) {
        return;
    }
    const float flat = std::sqrt(view.forward[0] * view.forward[0] + view.forward[1] * view.forward[1]);
    if (flat <= 0.001f) {
        return;
    }
    const float fx = view.forward[0] / flat;
    const float fy = view.forward[1] / flat;
    const float turn[3][3] = {{fx, fy, 0.0f}, {-fy, fx, 0.0f}, {0.0f, 0.0f, 1.0f}};  // forward, left (up x forward), up
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 3; ++i) {
            f.turn[r][i] = turn[r][i];
        }
    }
}

// "Suck Cannon: fired enemies turn" (suck_cannon_spin_way) at "... (turns a second)" (suck_cannon_spin_speed): a fired
// enemy turns in flight, from its turn above (the camera's way, or the gun's), right-handed round an axis fixed at
// the fire. Which axis is the way's line in k_spin_ways:
// - clockwise (owner 1.2.625, as 1.2.290-1.2.291): the way the camera looks (crosshair_view's forward; no view: the
//   shot's way). Rows are forward, left, up, so round forward its left side rises and its top goes right:
//   clockwise as the player sees it.
// - roll forward (owner 1.2.292): its own left (left x up = forward: its top goes forward and down, head over heels).
// Earlier spins 1.2.178-1.2.285: removed-features/suck_cannon_spin/. Its pose and turn are fixed in flight (the
// 1.2.287 log), so its body's middle in its own rows is read until it starts (tick kSpinFrom: the first picture
// shown is tick 1's) and then turned with it each tick, not read again (read while turning, it would lag).
constexpr float kTwoPi = 6.28318530718f;

// The camera's way at the fire (of length 1); no view: the way the shot flies; neither: false.
bool view_way(const Flying& f, float (&out)[3]) {
    openrac_camera view;
    const bool seen = lock_cam::crosshair_view(view);
    const float* way = seen ? view.forward : f.shot.velocity;
    const float len = length(way);
    if (len <= 0.001f) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = way[i] / len;
    }
    return true;
}

// Its own left (of length 1).
bool own_left(const Flying& f, float (&out)[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = f.turn[1][i];
    }
    return true;
}

struct SpinWayLine {
    SpinWay way;
    const char* value;                             // suck_cannon_spin_way's value
    const char* says;                              // the log's words
    bool (*axis)(const Flying&, float (&)[3]);     // what it turns round, right-handed (false: none to give)
};
constexpr SpinWayLine k_spin_ways[] = {
    {SpinWay::kClockwise, "clockwise", "spins clockwise", view_way},  // the first line is the default
    {SpinWay::kRollForward, "roll_forward", "rolls forward", own_left},
};

const SpinWayLine& spin_way_line(SpinWay way) {
    for (const SpinWayLine& line : k_spin_ways) {
        if (line.way == way) {
            return line;
        }
    }
    return k_spin_ways[0];
}

// The trace's words for a fired enemy's turn.
std::string spin_note() {
    return std::string(", ") + spin_way_line(s_shot.spin_way).says;
}

void spin_axis(Flying& f) {
    if (!spin_way_line(s_shot.spin_way).axis(f, f.axis)) {
        own_left(f, f.axis);
    }
}

// Its turn this tick: rows forward, side, up (each of length 1), turned by roll round axis.
void turn_now(const Flying& f, float (&out)[3][3]) {
    const float c = std::cos(f.roll);
    const float s = std::sin(f.roll);
    for (int r = 0; r < 3; ++r) {
        const float* v = f.turn[r];
        float axv[3];
        cross(f.axis, v, axv);
        const float along = dot(f.axis, v) * (1.0f - c);
        for (int i = 0; i < 3; ++i) {
            out[r][i] = v[i] * c + axv[i] * s + f.axis[i] * along;
        }
    }
}

// Turns it on by this tick's step, its body's middle with it.
void spin(Flying& f, float fs) {
    if (s_shot.spin <= 0.0f || f.ticks < kSpinFrom) {
        return;
    }
    f.roll = std::fmod(f.roll + kTwoPi * s_shot.spin * fs / 60.0f, kTwoPi);
    float rows[3][3];
    turn_now(f, rows);
    for (int i = 0; i < 3; ++i) {
        f.body[i] = f.own_body[0] * rows[0][i] + f.own_body[1] * rows[1][i] + f.own_body[2] * rows[2][i];
    }
}

// With the camera's way or the spin on, writes its turn to the enemy (each row its own length, its size), each tick
// so nothing else turns it.
void write_turn(const Flying& f) {
    if (!s_face_camera && s_shot.spin <= 0.0f) {
        return;
    }
    float rows[3][3];
    turn_now(f, rows);
    for (std::uint32_t r = 0; r < 3; ++r) {
        for (std::uint32_t i = 0; i < 3; ++i) {
            poke<float>(f.moby + OMNI_MOBY_ROWS + 16u * r + 4u * i, rows[r][i] * f.row_len[r]);
        }
    }
}

// Puts the enemy on its shot: its body's middle on the projectile's line, at the point. Its culling sphere
// (OMNI_MOBY_BSPHERE, what decides whether it is on screen) goes with it, round the point (owner 1.2.295: fired
// enemies sometimes vanished in flight, the shot ball still there). The game works the sphere out in the moby's
// own update, which doesn't run while the mod drives it (1.2.169), so it stayed where the gun fired it, and once
// that place left the view the enemy wasn't drawn. Its own update puts it right again once it is let go.
constexpr float kCullLeast = 2.0f;  // the culling sphere's least radius: it holds the whole body, uncurled too

void place_on_shot(Flying& f) {
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(f.moby + OMNI_MOBY_POS + 4u * i, f.shot.point[i] - f.body[i]);
        poke<float>(f.moby + OMNI_MOBY_BSPHERE + 4u * i, f.shot.point[i] * OMNI_MOBY_BSPHERE_SCALE);
    }
    poke<float>(f.moby + OMNI_MOBY_BSPHERE + 12u, f.cull_radius * OMNI_MOBY_BSPHERE_SCALE);
}

// The trace's: once each time it changes, whether the game drew the enemy in the last picture (OpenRAC's
// moby_list: OPENRAC_MOBY_DRAWN = in view, within its draw distance, not hidden).
void trace_drawn(Flying& f, const float hero[3]) {
    if (!s_trace) {
        return;
    }
    for (const openrac_moby& o : game::mod().moby_list()) {
        if (o.slot != f.slot) {
            continue;
        }
        const int drawn = (o.flags & OPENRAC_MOBY_DRAWN) != 0 ? 1 : 0;
        if (drawn != f.drawn) {
            f.drawn = drawn;
            const float d[3] = {f.shot.point[0] - hero[0], f.shot.point[1] - hero[1], f.shot.point[2] - hero[2]};
            char line[200];
            std::snprintf(line, sizeof line, "suck cannon: slot %d %s in the last picture at tick %d (flags %#x%s), %.1f from Ratchet", f.slot,
                          drawn != 0 ? "drawn" : "NOT drawn", f.ticks, o.flags, f.hidden ? ", hidden by the mod" : "", length(d));
            game::mod().info(line);
        }
        return;
    }
}

// The Modified Suck Cannon's arc (owner 1.2.195; 1.2.197: Ratchet's way outside the passive camera; 1.2.199:
// always, the 1.2.195 launcher arc back): every shot keeps the speed it is fired at and falls by
// G1_SUCK_ARC_GRAVITY; at the fire it is tilted to land where the shared rule says (lob.h, within
// G1_SUCK_SHOT_REACH; the crosshair's enemy is re-aimed each tick as it moves, keeping its speed). No
// point known: the gun's own aim, falling. It bursts only on what it hits.
using lob::Lob;

// Where the shot aims to land: the target's aim point.
void target_point(const Flying& f, float (&out)[3]) {
    game::peek3(f.target + OMNI_MOBY_POS, out);
    out[2] += f.target_height;
}

// Sets what the line test passes over (s_hero_slot, s_item_slot) to this tick's.
void note_skips() {
    s_hero_slot = game::mod().moby_slot_of(peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)));
    const openrac::gaddr item = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    s_item_slot = game::valid(item) ? game::mod().moby_slot_of(item) : -1;
}

// Aims a shot (velocity v, from `from`) by the shared rule (lob::launch) within G1_SUCK_SHOT_REACH; returns
// its gravity this tick (every shot falls), which point and the point (aim).
Lob launch(float v[3], const float from[3], openrac::gaddr target, float height, int ignore, float& gravity, float (&aim)[3]) {
    const float fs = frame_scale();
    gravity = G1_SUCK_ARC_GRAVITY * fs * fs;
    note_skips();
    return lob::launch(v, from, target, height, G1_SUCK_SHOT_REACH, gravity, ignore, skip, aim);
}

Lob lob_at_aim(Flying& f) {
    float g = 0.0f;
    float aim[3];
    const Lob lob = launch(f.shot.velocity, f.shot.point, f.target, f.target_height, f.slot, g, aim);
    const float fs = frame_scale();
    f.shot.gravity = g / (fs * fs);
    return lob;
}

// Puts a fired enemy on a projectile of the mod's: the enemy is driven (its own update, the game's
// flight, stops). False when it can't be (another mod drives it): the game flies it then.
bool carry(openrac::gaddr o, openrac::gaddr record) {
    const int slot = game::mod().moby_slot_of(o);
    if (slot < 0 || !game::mod().moby_drive(slot, true)) {
        return false;
    }
    Flying* f = nullptr;
    for (Flying& g : s_flying) {
        if (g.moby == o || (f == nullptr && g.moby == 0)) {
            f = &g;
        }
    }
    if (f == nullptr) {
        f = &s_flying[0];  // all ten in flight: the oldest entry goes (it stays driven till its level ends)
    }
    *f = Flying{};
    f->moby = o;
    f->cls = peek<std::uint32_t>(o + OMNI_MOBY_CLASS);
    f->record = record;
    f->slot = slot;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float carried = kShot.carries ? 0.0f : peek<float>(hero_at(OMNI_HERO_DISPLACEMENT) + 4u * i);
        f->shot.velocity[i] = (peek<float>(record + OMNI_FLIGHT_VELOCITY + 4u * i) - carried) * kShot.speed * s_shot.speed;
        f->shot.point[i] = peek<float>(o + OMNI_MOBY_POS + 4u * i);  // the gun's joint
    }
    f->shot.life = G1_SUCK_SHOT_LIFE_MOST;  // the safety net only: it bursts where it lands
    f->shot.reach = s_shot.range_burst ? G1_SUCK_SHOT_REACH : 0.0f;  // from Ratchet (fly's `from`), as the game's
    s_shot_speed = length(f->shot.velocity) / frame_scale();  // for the arc line's next preview
    poke<std::uint32_t>(record + OMNI_FLIGHT_TARGET, 0);
    float height = 0.0f;
    const openrac::gaddr target = kShot.homes_on_crosshair ? lock_cam::crosshair_target_enemy(height) : 0;
    if (target != 0) {
        f->target = target;
        f->target_cls = peek<std::uint32_t>(target + OMNI_MOBY_CLASS);
        f->target_height = height;
    }
    const Lob lob = s_shot.arc ? lob_at_aim(*f) : Lob::kStraight;  // arc off: gravity 0, the gun's aim
    const float radius = peek<float>(o + OMNI_MOBY_BSPHERE + 12u) / OMNI_MOBY_BSPHERE_SCALE;  // shrunk in the gun
    f->cull_radius = radius > kCullLeast && radius < 100.0f ? radius : kCullLeast;
    read_turn(*f);
    face_camera(*f);
    spin_axis(*f);
    write_turn(*f);
    place_on_shot(*f);
    f->hidden = s_shot.fired_pose && game::mod().moby_hide(slot, true);
    if (s_trace) {
        char line[256];
        // Its speed: units a tick, and the frame scale (60 / ticks a second, if it is what the name says).
        std::snprintf(line, sizeof line, "suck cannon: carries class %#x (slot %d), %.4f a tick at frame scale %.3f%s%s%s",
                      peek<std::int16_t>(o + OMNI_MOBY_OCLASS), slot, length(f->shot.velocity), frame_scale(),
                      target != 0 ? ", heads at the crosshair's enemy" : "", s_shot.arc ? lob::name(lob) : ", straight",
                      s_shot.spin > 0.0f ? spin_note().c_str() : "");
        game::mod().info(line);
    }
    return true;
}

// Lets the enemy go, stopped where its shot ended: the game's flight bursts it next tick (too slow).
// Quietly (it hit nothing: the safety net, owner 1.2.199): put below the game's floor test and shrunk,
// so the game's below-the-world path removes it with no sparks, debris or sound (CarriedMobyUpdate L00
// 0x2DE508: z < G1_FLIGHT_FLOOR bursts with effect argument 0; the burst puts its class's size back).
// Shows a fired enemy hidden for its first picture (suck_cannon_fired_pose).
void show(Flying& f) {
    if (f.hidden) {
        game::mod().moby_hide(f.slot, false);
        f.hidden = false;
    }
}

void let_go(Flying& f, bool quietly) {
    show(f);
    const float* v = f.shot.velocity;
    const float speed = length(v);
    for (std::uint32_t i = 0; i < 3; ++i) {  // its body's middle a little short of the point
        const float back = speed > 0.0f ? v[i] * (0.1f / speed) : 0.0f;
        poke<float>(f.moby + OMNI_MOBY_POS + 4u * i, f.shot.point[i] - back - f.body[i]);
        poke<float>(f.record + OMNI_FLIGHT_VELOCITY + 4u * i, 0.0f);
    }
    if (quietly) {
        const float z = std::min(f.shot.point[2], G1_FLIGHT_FLOOR) - 1.0f;
        poke<float>(f.moby + OMNI_MOBY_POS + 8u, z);
        poke<float>(f.moby + OMNI_MOBY_SCALE, 0.001f);
    }
    poke<std::int16_t>(f.record + OMNI_FLIGHT_MODE, G1_FLIGHT_FIRED);
    poke<std::uint32_t>(f.record + OMNI_FLIGHT_TARGET, 0);
    poke<float>(f.record + OMNI_FLIGHT_RADIUS, kBurstRadius);
    if (peek<std::int32_t>(f.record + OMNI_FLIGHT_LIFE) <= 0) {
        poke<std::int32_t>(f.record + OMNI_FLIGHT_LIFE, 1);
    }
    game::mod().moby_drive(f.slot, false);
}

// "Infinite Suck Cannon ammo" (Debug suck_infinite_ammo, the End key switches it; owner 1.2.200, for testing):
// where a shot ends (after its hit and blast) its enemy goes back into the gun instead of bursting, put
// there as the game puts a pulled enemy in: its slot in hero OMNI_HERO_CARRIED and that slot's number in
// its record (L00 0x2DB5A4), flag 0x1000 off (the step from pulled to held, 0x2DE2E4), mode held, size 0
// (the into-the-gun handler, 0x2DCFD0). The game counts what it holds from the slots each tick
// (UpdateHeroSlots 0x2DBB10). An empty gun waits in state 1, which never looks at the slots: it is put
// to state 0, whose first step goes to holding. False (no free slot): it is let go as usual.
bool recycle(Flying& f) {
    const int slots = gold() ? G1_SUCK_CANNON_SLOTS_GOLD : G1_SUCK_CANNON_SLOTS;
    int free = -1;
    for (int i = 0; i < slots && free < 0; ++i) {
        free = peek<std::uint32_t>(hero_at(OMNI_HERO_CARRIED) + 4u * i) == 0 ? i : -1;
    }
    if (free < 0) {
        return false;
    }
    show(f);
    game::mod().moby_drive(f.slot, false);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(f.moby + OMNI_MOBY_POS + 4u * i, f.shot.point[i]);
        poke<float>(f.record + OMNI_FLIGHT_VELOCITY + 4u * i, 0.0f);
    }
    poke<std::uint32_t>(f.record + OMNI_FLIGHT_TARGET, 0);
    poke<std::int16_t>(f.record + OMNI_FLIGHT_SLOT, static_cast<std::int16_t>(free));
    poke<std::int16_t>(f.record + OMNI_FLIGHT_MODE, G1_FLIGHT_HELD);
    poke<float>(f.moby + OMNI_MOBY_SCALE, 0.0f);
    const std::uint16_t flags = peek<std::uint16_t>(f.moby + OMNI_MOBY_FLAGS);
    poke<std::uint16_t>(f.moby + OMNI_MOBY_FLAGS, static_cast<std::uint16_t>(flags & ~G1_MOBY_FLAG_AIM_TARGET));
    poke<std::uint32_t>(hero_at(OMNI_HERO_CARRIED) + 4u * static_cast<std::uint32_t>(free), f.moby);
    const openrac::gaddr gun = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID)) == G1_ITEM_SUCK_CANNON && game::valid(gun)
        && peek<std::uint8_t>(gun + OMNI_MOBY_STATE) == G1_SUCK_CANNON_EMPTY) {
        poke<std::uint8_t>(gun + OMNI_MOBY_STATE, G1_SUCK_CANNON_START);
    }
    if (s_trace) {
        char line[96];
        std::snprintf(line, sizeof line, "suck cannon: infinite ammo: its enemy back in the gun (slot %d)", free);
        game::mod().info(line);
    }
    return true;
}

// Sends what the shot hit the game's own hit (its update reads it: an enemy takes the damage).
void hit(const Flying& f) {
    openrac_hit h{};
    h.victim = f.shot.hit_slot;
    h.attacker = f.slot;
    h.mask = G1_SUCK_SHOT_HIT_MASK;
    h.damage = G1_SUCK_SHOT_DAMAGE;
    for (int i = 0; i < 3; ++i) {
        h.position[i] = f.shot.point[i];
        h.velocity[i] = f.shot.velocity[i];
    }
    game::mod().moby_hit(h);
}

// The mod's blast where the shot ended (G1_SUCK_BLAST_NORMAL / _GOLD): each thing weapons may aim at
// within it (not Ratchet, not the shot's own enemy) is sent the hit, pushed away from the middle as the
// game's explosions push. Gold, the game's own blast that follows is taken back (s_bursting).
void blast(const Flying& f) {
    const bool is_gold = gold();
    const G1Blast& b = is_gold ? G1_SUCK_BLAST_GOLD : G1_SUCK_BLAST_NORMAL;
    openrac::gaddr found[64];
    const int n = lock_cam::aim_targets_in_sphere(f.shot.point, b.radius, found, 64);
    int sent = 0;
    for (int i = 0; i < n; ++i) {
        const int slot = game::mod().moby_slot_of(found[i]);
        if (slot < 0 || slot == f.slot || slot == s_hero_slot) {
            continue;
        }
        const float dx = peek<float>(found[i] + OMNI_MOBY_POS) - f.shot.point[0];
        const float dy = peek<float>(found[i] + OMNI_MOBY_POS + 4u) - f.shot.point[1];
        const float flat = std::sqrt(dx * dx + dy * dy);
        openrac_hit h{};
        h.victim = slot;
        h.attacker = f.slot;
        h.mask = b.mask;
        h.damage = b.damage;
        for (int k = 0; k < 3; ++k) {
            h.position[k] = f.shot.point[k];
        }
        h.velocity[0] = flat > 0.0f ? dx / flat * b.push_out : b.push_out;  // atan2(0, 0) is 0: along x
        h.velocity[1] = flat > 0.0f ? dy / flat * b.push_out : 0.0f;
        h.velocity[2] = b.push_up;
        sent += game::mod().moby_hit(h) ? 1 : 0;
    }
    if (is_gold && s_take_back) {
        Bursting* slot = &s_bursting[0];
        for (Bursting& g : s_bursting) {
            if (g.slot < 0 || g.slot == f.slot) {
                slot = &g;
                break;
            }
        }
        *slot = Bursting{f.slot, 0};
    }
    if (s_trace) {
        char line[128];
        std::snprintf(line, sizeof line, "suck cannon: %s blast, radius %.2f damage %.1f, hits %d", is_gold ? "gold" : "normal", b.radius,
                      b.damage, sent);
        game::mod().info(line);
    }
}

// A hit the game posts: the game's own gold blast from a shot the mod has blasted already is taken back.
int on_game_hit(void*, const openrac_hit* h) {
    if (h == nullptr || h->mask != G1_SUCK_BLAST_GAME_GOLD.mask || h->attacker < 0) {
        return 0;
    }
    for (const Bursting& g : s_bursting) {
        if (g.slot == h->attacker) {
            if (s_trace) {
                char line[96];
                std::snprintf(line, sizeof line, "suck cannon: the game's gold blast on slot %d taken back", h->victim);
                game::mod().info(line);
            }
            return 1;
        }
    }
    return 0;
}

const char* end_name(projectile::End e) {
    switch (e) {
    case projectile::HIT_LEVEL: return "hit the level";
    case projectile::HIT_MOBY: return "hit an object";
    case projectile::LIFE_OVER: return "in the air too long, removed quietly";
    case projectile::OUT_OF_REACH: return "fell far below Ratchet, removed quietly";
    default: return "flies";
    }
}

// The Suck Cannon's update with the update list hidden from it (its target search finds nothing), put
// back after with anything the game added to it in the meantime kept first.
template <class Original>
void fire_without_target(Original& original, std::uint32_t gun) {
    const openrac::gaddr head_at = game::level_at(game::disc().moby_updates);
    const std::uint32_t head = peek<std::uint32_t>(head_at);
    poke<std::uint32_t>(head_at, 0);
    original(gun);
    const std::uint32_t now = peek<std::uint32_t>(head_at);
    if (now == 0) {
        poke<std::uint32_t>(head_at, head);
    } else {
        openrac::gaddr last = now;
        for (int i = 0; i < 1024; ++i) {
            const std::uint32_t next = peek<std::uint32_t>(last + OMNI_MOBY_UPDATE_NEXT);
            if (!game::valid(next)) {
                break;
            }
            last = next;
        }
        poke<std::uint32_t>(last + OMNI_MOBY_UPDATE_NEXT, head);
    }
}

// "Suck Cannon pulls where the camera looks" (suck_cannon_pull_aim, owner 1.2.189): in third person the
// game aims the pull (SuckCannon_ScanTargets, L00 0x2DB810; its aim 0x2DB700) at hero +0x684's pitch,
// which it works out from his body (-hero +0x580, L00 0x20F01C), so about level: enemies above or below
// stay out of its 12 degrees. For the gun's update only, the pitch is the one from the gun's joint 0
// (where the pull's aim starts) to the crosshair's point (lock_cam::crosshair_pitch, within the pull's
// reach), and +0x22C8 (use the gun's own pitch instead) is 0; both are put back after. The yaw stays the
// game's. Only in the passive camera (owner 1.2.190: not the Active Camera (Vanilla)). First
// person (states 1, 0x1E) already uses the camera: left alone.
struct PullAim {
    bool on = false;
    float pitch = 0.0f;
    std::int16_t from_gun = 0;
};

PullAim aim_pull(std::uint32_t gun) {
    PullAim saved;
    s_pulled_at = false;
    if (!s_pull_aim || !tags::has(tags::Tag::PassiveCamera)) {
        return saved;
    }
    const std::int32_t state = peek<std::int32_t>(hero_at(OMNI_HERO_STATE));
    float from[3];
    float pitch = 0.0f;
    if (state == G1_STATE_LOOK || state == G1_STATE_LOOK_RELEASE_WAIT || !lock_cam::muzzle_point(gun, from)
        || !lock_cam::crosshair_pitch(from, G1_SUCK_REACH, pitch)) {
        return saved;
    }
    saved.on = true;
    saved.pitch = peek<float>(hero_at(OMNI_HERO_ITEM_PITCH));
    saved.from_gun = peek<std::int16_t>(hero_at(OMNI_HERO_ITEM_PITCH_FROM_GUN));
    poke<float>(hero_at(OMNI_HERO_ITEM_PITCH), pitch);
    poke<std::int16_t>(hero_at(OMNI_HERO_ITEM_PITCH_FROM_GUN), 0);
    s_pulled_at = true;
    s_pull_pitch = pitch;
    return saved;
}

void aim_pull_back(const PullAim& saved) {
    if (saved.on) {
        poke<float>(hero_at(OMNI_HERO_ITEM_PITCH), saved.pitch);
        poke<std::int16_t>(hero_at(OMNI_HERO_ITEM_PITCH_FROM_GUN), saved.from_gun);
    }
}

// The Suck Cannon's update. On its firing tick: the shot is fired by the profile.
template <class Original>
void update(Original& original, std::uint32_t gun) {
    if (!game::valid(gun) || peek<std::uint8_t>(gun + OMNI_MOBY_STATE) != G1_SUCK_CANNON_FIRING) {
        original(gun);
        return;
    }
    const openrac::gaddr shot = first_held();
    openrac::gaddr held[kCandidatesMax];
    const int n_held = shot != 0 ? candidates(shot, G1_FLIGHT_HELD, held) : 0;
    const std::string held_anim = s_trace && shot != 0 ? anim_note(shot) : std::string();
    if (kShot.homes) {
        original(gun);
    } else {
        fire_without_target(original, gun);
    }
    if (shot == 0 || still_held(shot)) {
        return;
    }
    if (!kShot.grows) {
        full_size(shot);
    }
    const openrac::gaddr record = fired_record(held, n_held);
    const bool carried = record != 0 && kShot.mod_flies && carry(shot, record);
    if (carried && s_shot.fired_pose) {
        const std::string launched = s_trace ? anim_note(shot) : std::string();
        const bool settled = settle_pose(shot);
        if (s_trace) {
            game::mod().info(("suck cannon: animation in the gun " + held_anim + "; after the launch " + launched
                         + (settled ? "; set to its flying pose " + anim_note(shot) : std::string("; not set (no sequence)")))
                            .c_str());
        }
    } else if (carried && s_trace) {
        game::mod().info(("suck cannon: animation in the gun " + held_anim + "; after the launch " + anim_note(shot)).c_str());
    }
    if (s_trace) {
        char line[128];
        std::snprintf(line, sizeof line, "suck cannon: fired class %#x, flight record %s", peek<std::int16_t>(shot + OMNI_MOBY_OCLASS),
                      record == 0 ? "not found (flies as vanilla)" : carried ? "found" : "found, but not driven (flies as vanilla)");
        game::mod().info(line);
    }
}

// Debug "Arc lines (Slash)" (arc_lines, owner 1.2.196; one setting for every weapon since 1.2.210): the arc a shot fired now would fly, from the
// muzzle to where it would land (launch, as the fire picks it), drawn by the shared arc line (lob.h).
// Worked out in the gun's update (while the aim and the green marker are this tick's) and drawn after the
// level's tick. The Slash key hides and shows it (lob::load_arc_key).
constexpr float kArcSpeedGuess = 0.55f;  // before the first shot: units a tick at frame scale 1 (G1Shot's ~22/s x 1.5)
lob::ArcPreview s_arc;

// Each game tick, the Suck Cannon's test key (only with its setting on): End switches infinite ammo on and off. (F9 until
// 1.2.622: OpenRAC's own volume key.)
void read_keys() {
    static const int ammo_key = openrac::bind_from_name("End");
    if (game::mod().loaded_level() < 0 || game::mod().api().input == nullptr) {
        return;
    }
    const openrac::Input in = game::mod().input();
    if (!in.focused() || in.overlay()) {
        return;
    }
    if (s_infinite && in.pressed(ammo_key)) {
        s_infinite_on = !s_infinite_on;
        game::mod().info(s_infinite_on ? "Infinite Suck Cannon ammo: on" : "Infinite Suck Cannon ammo: off");
    }
}

void preview_arc(std::uint32_t gun) {
    s_arc.clear();
    float from[3];
    if (!lock_cam::muzzle_point(gun, from)) {
        return;
    }
    float height = 0.0f;
    const openrac::gaddr target = kShot.homes_on_crosshair ? lock_cam::crosshair_target_enemy(height) : 0;
    const float fs = frame_scale();
    float v[3];
    for (std::uint32_t i = 0; i < 3; ++i) {  // its length is all launch keeps
        v[i] = i == 0 ? (s_shot_speed > 0.0f ? s_shot_speed : kArcSpeedGuess) * fs : 0.0f;
    }
    float g = 0.0f;
    float aim[3];
    const int hero_slot = game::mod().moby_slot_of(peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)));
    const Lob lob = launch(v, from, target, height, hero_slot, g, aim);
    s_arc.work_out(from, v, g, aim, lob);
}

template <class Original>
void on_update(Original& original, std::uint32_t gun) {
    if (!s_on) {  // off (the hook is taken whatever the setting, connect.h): the game's own gun
        original(gun);
        return;
    }
    const PullAim saved = game::valid(gun) ? aim_pull(gun) : PullAim{};
    update(original, gun);
    aim_pull_back(saved);
    if (s_arc_line && lob::arc_shown() && game::valid(gun)) {
        preview_arc(gun);
    }
}

}  // namespace

bool pull_pitch(float& pitch) {
    if (s_pulled_at) {
        pitch = s_pull_pitch;
    }
    return s_pulled_at;
}

namespace {
bool s_hooked = false;  // its hook taken (at the start, whatever the setting: connect.h)
}  // namespace

SpinWay spin_way_of(const std::string& value) {
    for (const SpinWayLine& line : k_spin_ways) {
        if (value == line.value) {
            return line.way;
        }
    }
    return k_spin_ways[0].way;
}

bool load(openrac::Mod& mod, bool on, bool trace, bool blast_on, bool face_camera_on,
          const ShotSettings& shot, bool arc_line_on, bool infinite_on, bool pull_aim_on, std::string& why) {
    s_trace = trace;
    s_face_camera = face_camera_on;
    s_shot = shot;
    s_arc_line = arc_line_on && shot.arc;  // the arc line shows the arc: none to show with the arc off
    s_infinite = infinite_on;
    s_pull_aim = pull_aim_on;
    if (!connect::first()) {
        // A setting changed while playing (connect.h): the shots in flight fly on. The blast needs nothing from the
        // start (a cannon switched on while playing did no damage until 1.2.632: its blast stayed the start's). Only
        // the gold cannon's hit watch is the start's (one mod alone may hold it): without it the gold shot keeps the
        // game's own blast (s_take_back, where a shot lands).
        s_blast = blast_on;
        s_on = on && s_hooked;
        return s_on;
    }
    s_on = false;
    s_hooked = false;
    s_blast = blast_on;
    s_infinite_on = false;
    s_arc = lob::ArcPreview{};
    s_pulled_at = false;
    s_take_back = false;
    for (Flying& f : s_flying) {
        f = Flying{};
    }
    for (Bursting& g : s_bursting) {
        g = Bursting{};
    }
    if (game::disc().moby_updates == 0) {
        if (on) {
            why = " Modified Suck Cannon: not on this disc yet.";
        }
        return false;
    }
    if (!mod.has_collision_line()) {
        if (on) {
            why = " Modified Suck Cannon: this OpenRAC has no line test.";
        }
        return false;
    }
    try {
        mod.hook<hp::Moby_Suckcannon_Update>([](auto original, std::uint32_t gun) { on_update(original, gun); });
    } catch (const openrac::Error& e) {
        if (on) {
            why = std::string(" Modified Suck Cannon: unavailable (") + e.what() + ").";
        }
        return false;
    }
    s_hooked = true;
    s_on = on;
    if (mod.has_input()) {
        mod.on_frame([] { read_keys(); });  // (asks s_infinite: the End key does nothing with its setting off)
    }
    // Start-only (connect.h): another mod may need the hits, so the watch is taken only when it is on at the start.
    if (on && s_blast && game::disc().weapon_gold != 0) {
        try {
            mod.on_moby_hit(on_game_hit);
            s_take_back = true;
        } catch (const openrac::Error&) {
            // Another mod holds the hits: the gold cannon keeps the game's own blast (no mod blast added to it).
            mod.warn("Suck Cannon blast: another mod watches hits, so the gold Suck Cannon keeps the game's own blast");
        }
    }
    return on;
}

bool busy() {
    for (const Flying& f : s_flying) {
        if (f.moby != 0) {
            return true;
        }
    }
    for (const Bursting& g : s_bursting) {
        if (g.slot >= 0) {
            return true;
        }
    }
    return false;
}

void after_level_tick() {
    for (Bursting& g : s_bursting) {
        if (g.slot >= 0 && ++g.ticks > kBurstTicks) {
            g = Bursting{};
        }
    }
    bool any = false;
    for (const Flying& f : s_flying) {
        any = any || f.moby != 0;
    }
    if (!any) {
        return;
    }
    note_skips();
    float hero[3];
    game::peek3(hero_at(OMNI_HERO_POS), hero);
    const float fs = frame_scale();
    for (Flying& f : s_flying) {
        if (f.moby == 0) {
            continue;
        }
        if (deleted(f.moby) || peek<std::uint32_t>(f.moby + OMNI_MOBY_CLASS) != f.cls) {
            f = Flying{};  // gone (a level change ends the drive too)
            continue;
        }
        ++f.ticks;
        if (f.target != 0 && (deleted(f.target) || peek<std::uint32_t>(f.target + OMNI_MOBY_CLASS) != f.target_cls)) {
            f.target = 0;  // gone: it flies straight on from where it was heading
        }
        if (f.target != 0) {
            float aim[3];
            target_point(f, aim);
            if (f.shot.gravity > 0.0f) {
                projectile::lob_at(f.shot.velocity, f.shot.point, aim, f.shot.gravity * fs * fs);
            } else {
                projectile::head_at(f.shot.velocity, f.shot.point, aim);
            }
        }
        // A fired shot keeps its target (keeps_target.h): while it counts as the Suck Cannon's, the shot flies through
        // other enemies to it, and it shows the red reticle.
        const bool kept = f.target != 0 && lock_cam::live_target(g1_weapon_by_item(G1_ITEM_SUCK_CANNON), f.target);
        s_kept_target = kept ? f.target : 0;
        s_passed = 0;
        projectile::End end = projectile::fly(game::mod(), f.shot, fs, f.slot, skip, hero);
        s_kept_target = 0;
        if (s_trace && s_passed > 0) {
            char line[96];
            std::snprintf(line, sizeof line, "suck cannon: passed through %d other enemies to its target", s_passed);
            game::mod().info(line);
        }
        // Out of reach: past its range from Ratchet (suck_cannon_range_burst: bursts there), or fallen far below
        // him (a pit: the safety net, quietly).
        bool fell = false;
        if (end == projectile::FLYING && f.shot.point[2] < hero[2] - G1_SUCK_SHOT_FALL_MOST) {
            end = projectile::OUT_OF_REACH;
            fell = true;
        }
        if (end == projectile::FLYING) {
            if (kept) {
                keeps_target::note_own_shot(G1_ITEM_SUCK_CANNON, f.target);
            }
            trace_drawn(f, hero);
            measure_body(f);
            trace_body(f);
            trace_joints(f);
            spin(f, fs);
            write_turn(f);
            place_on_shot(f);
            show(f);
            if (s_trace && f.ticks == kTraceBodyTick) {
                char line[256];
                std::snprintf(line, sizeof line,
                              "suck cannon: tick %d, its body's middle is (%.2f, %.2f, up %.2f) from its place (%d joints)",
                              f.ticks, f.body[0], f.body[1], f.body[2], f.joints);
                game::mod().info(line);
            }
            continue;
        }
        const bool at_range = end == projectile::OUT_OF_REACH && !fell;
        const bool landed = end == projectile::HIT_MOBY || end == projectile::HIT_LEVEL || at_range;  // bursts
        if (end == projectile::HIT_MOBY && s_shot.direct_hit) {
            hit(f);
        }
        if (landed && s_blast && (!gold() || s_take_back)) {
            blast(f);
        }
        if (s_trace) {
            const openrac::gaddr victim = end == projectile::HIT_MOBY ? lock_cam::moby_in_slot(f.shot.hit_slot) : 0;
            const float from_hero[3] = {f.shot.point[0] - hero[0], f.shot.point[1] - hero[1], f.shot.point[2] - hero[2]};
            char line[160];
            std::snprintf(line, sizeof line, "suck cannon: shot ends after %d ticks: %s (slot %d class %#x), %.1f from Ratchet", f.ticks,
                          at_range ? "reached its range, bursts in the air" : end_name(end), end == projectile::HIT_MOBY ? f.shot.hit_slot : -1,
                          victim != 0 ? peek<std::int16_t>(victim + OMNI_MOBY_OCLASS) : -1, length(from_hero));
            game::mod().info(line);
        }
        if (!(s_infinite && s_infinite_on && recycle(f))) {
            let_go(f, !landed);
        }
        f = Flying{};
    }
}

int arc_lines(debug_view::Line* out, int max) {
    return s_arc.lines(out, max);
}

int shot_balls(debug_view::Sphere* out, int max) {
    int n = 0;
    for (const Flying& f : s_flying) {
        if (f.moby == 0 || n >= max) {
            continue;
        }
        debug_view::Sphere& s = out[n++];
        for (int i = 0; i < 3; ++i) {
            s.centre[i] = f.shot.point[i];
        }
        s.radius = kShotBall;
        s.rgba = 0x4080FFE0u;  // blue
    }
    return n;
}

}  // namespace omni_controls::rac1::suck_cannon
