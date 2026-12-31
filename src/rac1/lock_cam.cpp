// SPDX-License-Identifier: GPL-3.0-or-later
//
// In the passive camera the guns aim at the crosshair's point (always), and with "Crosshairs"
// (setting lock_camera, a picture only) draw their crosshairs as in their first-person
// view, and the wrench shows its reticle: the drawing is crosshair.cpp's (lock_cam.h).
#include "rac1/lock_cam.h"

#include "rac1/crosshair.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/keeps_target.h"
#include "rac1/swingshot.h"
#include "rac1/tags.h"
#include "rac1/move/angles.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace omni_controls::rac1::lock_cam {

using game::hero_at;
using game::peek;
using game::poke;

namespace {

bool s_trace = false;
openrac::gaddr s_queue = 0;
bool s_on = false;

void say(const char* text) {
    if (s_trace) {
        game::mod().info(text);
    }
}

}  // namespace


// The game's moby_point_position: where a point of a model is in the world, as the weapons ask for
// their muzzle (point 0) when they fire. Found at load; null on a port without it.
using MobyPointCall = void (*)(std::uint32_t moby, std::int32_t point, std::uint32_t out);
MobyPointCall s_moby_point = nullptr;

void load(openrac::Mod& mod, bool trace, const omni_disc& disc) {
    s_moby_point = disc.moby_point ? mod.function<MobyPointCall>(disc.moby_point) : nullptr;
    s_trace = trace;
    s_on = false;
}

void set_reticle_queue(openrac::gaddr reticle_queue) {
    s_queue = reticle_queue;
}

namespace {
openrac_camera s_view{};
bool s_view_on = false;
std::string s_note;  // this tick's aim, for the trace's tick line
}  // namespace

const std::string& note() {
    return s_note;
}

void set_view(const openrac_camera* view) {
    s_view_on = view != nullptr;
    if (view != nullptr) {
        s_view = *view;
    }
}

bool s_probe = false;
std::uint32_t s_ticks = 0;
AimRecord s_aim_rec;

void set_probe(bool on) { s_probe = on; }
std::uint32_t aim_ticks() { return s_ticks; }
const AimRecord& last_aim() { return s_aim_rec; }

void set_on(bool on_now) {
    ++s_ticks;
    if (on_now != s_on) {
        say(on_now ? "lock camera on" : "lock camera off");
    }
    s_on = on_now;
}


Reticles s_reticles = Reticles::Shown;  // (lock_cam.h)

void set_reticles(Reticles mode) {
    s_reticles = mode;
}

constexpr int kItemIds = 64;  // item ids are under this (the tables by item id below)

// Each item's crosshair targeting (lock_cam.h set_crosshair_targeting), by item id.
bool s_crosshair_targeting[kItemIds] = {};

void set_crosshair_targeting(int item, bool on) {
    if (item >= 0 && item < kItemIds) {
        s_crosshair_targeting[item] = on;
    }
}

bool s_target_objects = false;  // setting target_objects (lock_cam.h)

void set_target_objects(bool on) {
    s_target_objects = on;
}

bool s_facing_aim = false;  // setting suck_cannon_facing_aim (lock_cam.h)

void set_facing_aim(bool on) {
    s_facing_aim = on;
}

float s_mouse_cone = 0.0f;  // settings mouse_lock_on_cone / controller_lock_on_cone, degrees (lock_cam.h)
float s_pad_cone = 0.0f;

float s_enemy_size = 1.0f;  // setting enemy_lock_on_size (set_enemy_lock_on_size)

void set_enemy_lock_on_size(float share) {
    s_enemy_size = share;
}

void set_cones(float mouse_degrees, float pad_degrees) {
    s_mouse_cone = mouse_degrees;
    s_pad_cone = pad_degrees;
}

namespace {
// The lock-on cone now, radians: a G1_MARK_PLAYER_CONE weapon's the player's setting for what is in use (controller or
// keyboard and mouse; owner 1.2.561), any other its line's (pad_cone on a controller, else cone).
float cone_now(const G1Weapon* w) {
    const bool pad = game::on_controller();
    if (g1_marked(w, G1_MARK_PLAYER_CONE)) {
        return (pad ? s_pad_cone : s_mouse_cone) * OMNI_RAD_PER_DEG;
    }
    return g1_cone(w, pad);
}
}  // namespace

bool s_laser_marker = false;  // Debug setting suck_laser_marker (lock_cam.h)

void set_laser_marker(bool on) {
    s_laser_marker = on;
}

// ---- Aiming ----

namespace {

constexpr float kGunHeight = 1.0f;

// His middle: his place, kGunHeight over his feet (where the shared aiming rule measures from).
void his_middle(float out[3]) {
    out[0] = peek<float>(hero_at(OMNI_HERO_POS));
    out[1] = peek<float>(hero_at(OMNI_HERO_POS) + 4);
    out[2] = peek<float>(hero_at(OMNI_HERO_POS) + 8) + kGunHeight;
}
constexpr float kMaxBend = 1.3962634f;            // 80 degrees, UYA's limit

// The weapons that aim at their crosshair's point while strafing (their shots along the middle of
// the screen): the ones marked so in the weapon table (data/weapons.h). Every other weapon works
// as without strafing.
bool aims_at_crosshair(const G1Weapon* w) {
    return w != nullptr && w->aim == G1_AIM_CROSSHAIR;
}

// What the weapons may aim at (enemies and crates), an enemy as the game itself tells one, and
// whether it is dead (data/weapons.h has the game's rules).
bool is_aim_target(openrac::gaddr o) {
    return (peek<std::uint16_t>(o + OMNI_MOBY_FLAGS) & G1_MOBY_FLAG_AIM_TARGET) != 0;
}
bool is_enemy(openrac::gaddr o) {
    if ((peek<std::uint16_t>(o + OMNI_MOBY_FLAGS) & G1_MOBY_FLAG_TARGET_RECORD) == 0 || !is_aim_target(o)) {
        return false;
    }
    const openrac::gaddr vars = peek<std::uint32_t>(o + OMNI_MOBY_DATA);
    const openrac::gaddr record = game::valid(vars) ? peek<std::uint32_t>(vars) : 0;
    const openrac::gaddr cls = peek<std::uint32_t>(o + OMNI_MOBY_CLASS);
    return game::valid(record) && !(peek<float>(record) < 0.0f) && game::valid(cls)
           && peek<std::int16_t>(cls + OMNI_CLASS_KIND) == G1_CLASS_KIND_ENEMY;
}
bool is_dead(openrac::gaddr o) {
    return (peek<std::uint8_t>(o + OMNI_MOBY_STATE) & G1_MOBY_STATE_DEAD) != 0;
}

float s_frame_scale = 1.0f;

bool s_aimed = false;
float s_saved_basis[12] = {};
// A launched shot turned to the crosshair (k_g1_launched_shots, weapons.h): the line of the weapon aimed this tick,
// the hero's state before the items' update, and the aim's yaw and pitch (aim_begin), for aim_end.
const G1LaunchedShot* s_launch = nullptr;
openrac_camera s_launch_view{};       // ...the view it was aimed by
float s_launch_point[3] = {0, 0, 0};  // ...and the crosshair's point
bool s_launch_capped = false;         // ...his turn stopped short of it
bool s_launch_level = false;          // outside the aim camera: not aimed, it leaves level the way the mod's camera looks
bool s_launch_mods = false;           // the view is the mod's
bool s_along_on = false;              // shots seen in their own view leave along the view (set_shot_along_view)
bool s_shot_along = false;            // ...and this tick's does
std::int32_t s_launch_state_before = -1;
float s_launch_yaw = 0.0f;
float s_launch_pitch = 0.0f;
bool s_forward_set = false;      // set_rows changed his forward too...
float s_saved_forward[3] = {};   // ...from this
bool s_aim_said = false;

// The enemy the crosshair is on (crosshair_enemy), this tick, for the item crosshair_tick worked for:
// the one answer for the red crosshair and for the crosshair targeting.
struct CrosshairEnemy {
    openrac::gaddr moby = 0;  // 0: none
    float point[3] = {0.0f, 0.0f, 0.0f};  // where the crosshair's line meets it
};
CrosshairEnemy s_enemy;
bool s_own_lock = false;  // a G1_LOOKS_FOR_OWN_LOCK weapon's lock-on this tick (note_own_lock)
bool s_targeting = false;        // from aim_begin to aim_end: the item in hand targets s_enemy
openrac::gaddr s_dev_vars = 0;   // the Devastator's variables, when the crosshair targeting set its lock...
openrac::gaddr s_dev_lock = 0;   // ...to this (0: none)
// The homing rule (owner's, with the crosshair targeting on): a weapon homes only on the enemy its
// green marker was drawn on this tick, else on nothing. weapon_marker records what it drew here (a homing look,
// G1MarkerLook::homes; from
// aim_begin to aim_end); a marker the queue had no room for counts as not drawn. The Blaster's marker
// is the game's own, drawn on its own pick (crosshair_target).
openrac::gaddr s_marked = 0;
// The lock through a gun's wind-up (its ready line's `launch` states, weapons.h; owner 1.2.546): what weapon_marker
// marked on the gun's last ready tick, kept while the gun stays in its launch states (aim_begin clears it otherwise).
// Its shot takes it (crosshair_target_enemy), as the marker isn't drawn then (the ready rule).
openrac::gaddr s_ready_mark = 0;
int s_ready_item = -1;  // ...the item it was marked for
// The green marker rule (owner, 1.2.458): while a green marker is on screen, the crosshair is red, as on an enemy
// (auto-aim and lock-on weapons, the Swingshot: they mark what they will hit without the crosshair on it). Read from
// the reticle queue once the level's tick has queued everything (after_level_tick), the game's markers and the
// mod's alike; the crosshair uses it the next tick.
bool s_green_marker = false;

bool homing_rule(int item) {
    return item >= 0 && item < kItemIds && s_crosshair_targeting[item] && s_reticles != Reticles::Off;
}

// Whether the weapon targets the crosshair's enemy instead of the game's own pick: its line is marked
// so (data/weapons.h), the setting is on and the target reticles aren't off (off: no lock-on at all).
// Whether the weapon has something to fire: the ammo rule (weapons.h): its count in the ammo table, or
// what its marks say (the enemies it holds; never runs out). A weapon with no line, or a disc whose
// ammo table isn't known, counts as loaded.
bool loaded(const G1Weapon* w) {
    if (w == nullptr || g1_marked(w, G1_MARK_NO_AMMO)) {
        return true;
    }
    if (g1_marked(w, G1_MARK_AMMO_HELD)) {
        return peek<std::int32_t>(hero_at(OMNI_HERO_CARRIED_COUNT)) > 0;
    }
    return game::disc().weapon_ammo == 0 || peek<std::int32_t>(game::disc().weapon_ammo + 4u * static_cast<std::uint32_t>(w->item)) > 0;
}

// Whether the weapon's crosshair is the faint one (the faint crosshair rule, weapons.h): out of ammo, nothing else.
bool crosshair_faint(const G1Weapon* w) {
    return !loaded(w);
}

// "Ready to fire" (lock_cam.h ready, k_g1_ready in weapons.h): loaded, in hand, and its line's checks pass.
bool ready_now(const G1Weapon* w) {
    if (!loaded(w)) {
        return false;
    }
    const G1Ready* r = w != nullptr ? g1_ready(w->item) : nullptr;
    if (r == nullptr) {
        return true;
    }
    if (peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID)) != w->item) {
        return false;  // not in hand yet (the crosshair of a coming weapon)
    }
    if (r->use_lock && peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_USE_LOCKED)) != 0) {
        return false;
    }
    if (r->out_ticks) {
        const omni_tick tick = game::read_tick();
        if (peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_OUT_TICKS)) <= omni_g1_ticks(G1_READY_OUT_TICKS, &tick)) {
            return false;
        }
    }
    const openrac::gaddr gun = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (!game::valid(gun)) {
        return false;
    }
    if (r->states != 0) {
        const unsigned state = peek<std::uint8_t>(gun + OMNI_MOBY_STATE);
        if (state >= 32 || (r->states & (1u << state)) == 0) {
            return false;
        }
    }
    if (r->wait >= 0) {
        const openrac::gaddr vars = peek<std::uint32_t>(gun + OMNI_MOBY_DATA);
        // The gun's update takes a tick off its wait before it checks it is 0 (weapons.h), and this is asked before that
        // update: with 1 left it can fire this tick (the fire button held down does).
        if (!game::valid(vars) || peek<std::int32_t>(vars + static_cast<std::uint32_t>(r->wait)) > 1) {
            return false;
        }
    }
    return true;
}

// Whether the gun in hand is in its launch states (its ready line's `launch`: after the fire press, its shot not yet
// left).
bool in_launch() {
    const int id = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    const G1Ready* r = g1_ready(id);
    const openrac::gaddr gun = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (r == nullptr || r->launch == 0 || !game::valid(gun)) {
        return false;
    }
    const unsigned state = peek<std::uint8_t>(gun + OMNI_MOBY_STATE);
    return state < 32 && (r->launch & (1u << state)) != 0;
}

// The lock through a gun's wind-up: the enemy it marked on its last ready tick, while it still counts as its target
// (live_target); else none. aim_begin keeps it only while the gun is in its launch states. The gun's state isn't asked
// here: this is asked as the shot leaves, after the gun's own update, which has already left those states (the Suck
// Cannon's, L00 0x2DCC24).
openrac::gaddr launch_mark() {
    if (s_ready_mark == 0) {
        return 0;
    }
    const int id = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    const G1Weapon* w = g1_weapon_by_item(id);
    return id == s_ready_item && live_target(w, s_ready_mark) ? s_ready_mark : 0;
}

bool targets_by_crosshair(const G1Weapon* w) {
    return w != nullptr && homing_rule(w->item) && g1_marked(w, G1_MARK_CROSSHAIR_TARGET);
}

}  // namespace

void set_frame_scale(float frame_scale) {
    if (frame_scale > 0.5f && frame_scale < 2.0f) {
        s_frame_scale = frame_scale;
    }
}

// ---- The Devastator's lock-on while strafing ----
//
// As devastator_update does in first person: what the weapons may aim at (is_aim_target, enemies
// and crates alike, as the game's own lock) on the line through the crosshair is locked for 20
// ticks, kept while the line stays on it, and handed to the gun as its own lock (G1_DEVASTATOR_LOCK,
// data/weapons.h), which the game only makes in first person: firing, the missiles go to it. For the
// weapons marked G1_MARK_LOCKS_ON (the Devastator: the lock is its variables). With the crosshair
// targeting (by_crosshair), only the crosshair's enemy is locked (s_enemy), while the crosshair is on
// it (no hold, as every homing weapon), at its aim height, and with none locked the gun's own lock is
// cleared: no target of the game's choosing. While the gun is ready (no cooldown, ammo) and the target
// reticles are shown, it gets the green marker (weapon_marker: its line's look, the Blaster's), with its own
// picture, turning only if marked G1_MARK_SPINS.
namespace {
openrac::gaddr s_lock = 0;      // the marked enemy
int s_lock_ticks = 0;           // ticks left
float s_lock_height = 0.0f;     // where on it the line met it, over its place
float s_lock_spin = 0.0f;
}  // namespace

// The moby in slot `slot`, from the level's live list, or 0.
openrac::gaddr moby_in_slot(int slot) {
    openrac::gaddr found = 0;
    if (slot >= 0) {
        game::each_live_moby([&](openrac::gaddr o) {
            if (game::mod().moby_slot_of(o) == slot) {
                found = o;
                return false;
            }
            return true;
        });
    }
    return found;
}

namespace {
// Whether `o` is still one of the level's live mobys (a lock kept across a level change isn't).
bool moby_live(openrac::gaddr o) {
    bool live = false;
    game::each_live_moby([&](openrac::gaddr p) {
        live = p == o;
        return !live;
    });
    return live;
}
}  // namespace

bool moby_sphere(openrac::gaddr o, float centre[3], float& radius) {
    float place[3];
    float gap = 0.0f;
    for (std::uint32_t k = 0; k < 3; ++k) {
        place[k] = peek<float>(o + OMNI_MOBY_POS + 4u * k);
        centre[k] = peek<float>(o + OMNI_MOBY_BSPHERE + 4u * k) / OMNI_MOBY_BSPHERE_SCALE;
        gap += (centre[k] - place[k]) * (centre[k] - place[k]);
    }
    radius = peek<float>(o + OMNI_MOBY_BSPHERE + 12u) / OMNI_MOBY_BSPHERE_SCALE;
    if (radius > 0.01f && radius < 100.0f && gap < 100.0f) {
        return true;
    }
    for (std::uint32_t k = 0; k < 3; ++k) {
        centre[k] = place[k];
    }
    radius = 0.5f;
    return false;
}

// An enemy's lock-on sphere: what the lock-on cone counts of it, and what Show lock-on draws. Its bounding sphere's size
// times the player's Enemy lock-on size (1.2.720; every enemy alike). THE size for locking on: the weapons' hit areas
// and the facing pick outside the aim camera ask moby_sphere, the body itself.
bool lock_on_sphere(openrac::gaddr o, float centre[3], float& radius) {
    const bool read = moby_sphere(o, centre, radius);
    radius *= s_enemy_size;
    return read;
}

int aim_targets_in_sphere(const float centre[3], float radius, openrac::gaddr* out, int max) {
    int n = 0;
    if (max <= 0) {
        return n;
    }
    game::each_live_moby([&](openrac::gaddr o) {
        if (!is_aim_target(o) || is_dead(o)) {
            return true;
        }
        float c[3];
        float r = 0.0f;
        moby_sphere(o, c, r);
        const float dx = c[0] - centre[0];
        const float dy = c[1] - centre[1];
        const float dz = c[2] - centre[2];
        if (dx * dx + dy * dy + dz * dz < (radius + r) * (radius + r)) {
            out[n++] = o;
        }
        return n < max;
    });
    return n;
}

void note_own_lock(bool on) { s_own_lock = on; }

bool live_enemy(openrac::gaddr o) {
    return game::valid(o) && is_enemy(o) && !is_dead(o);
}

bool live_target(const G1Weapon* w, openrac::gaddr o) {
    if (s_target_objects && g1_marked(w, G1_MARK_TARGETS_ANY)) {
        // As the weapon's first-person view marks: anything the game lets weapons aim at (it clears the flag on what
        // breaks or dies, and sets it on what wakes).
        return game::valid(o) && is_aim_target(o) && !is_dead(o);
    }
    return live_enemy(o);
}

namespace {
float look_reach(const G1Weapon* w, int item_id);  // below

// Show lock-on's rings hidden behind the level and objects (owner 1.2.568), kept cheap: 1.2.566 tested 60 places of
// every enemy in the level each tick (about 10 frames a second). Now only the enemies the weapon in hand could pick are
// drawn (in front of the view, within its lock-on reach), 8 places a ring are tested, and at most kSeenBudget of them
// are re-tested a tick, in turn; the others keep their last answer.
constexpr int kSeenBudget = 3;              // enemies re-tested a tick (24 line tests each)
constexpr float kSeenReachScale = 2.0f;     // rings out to twice the weapon's lock-on reach (owner 1.2.569)
constexpr float kSeenReachDefault = 30.0f;  // a weapon with no reach of its own (or none in hand)
constexpr float kSeenFront = 0.34f;         // in front: within about 70 degrees of the view's middle (cosine)
constexpr float kSeenSlack = 0.05f;         // a place on a surface (a ring's bottom on the floor) still shows
struct Seen {
    openrac::gaddr moby = 0;
    std::uint32_t hidden = 0;
};
Seen s_seen[debug_view::kSphereMax];
int s_seen_count = 0;
int s_seen_turn = 0;  // where this tick's re-tests start in the drawn list

std::uint32_t hidden_places(const debug_view::Sphere& s, const openrac_camera& view, int self) {
    std::uint32_t hidden = 0;
    for (int ring = 0; ring < 3; ++ring) {
        for (int k = 0; k < debug_view::kSphereTested; ++k) {
            float p[3];
            debug_view::sphere_point(s, ring, static_cast<float>(k) / debug_view::kSphereTested, p);
            const float d[3] = {p[0] - view.eye[0], p[1] - view.eye[1], p[2] - view.eye[2]};
            const float far = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            openrac_line_hit hit{};
            if (game::mod().collision_line(view.eye, p, hit, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, self) && hit.hit) {
                const float h[3] = {hit.point[0] - view.eye[0], hit.point[1] - view.eye[1], hit.point[2] - view.eye[2]};
                if (std::sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]) < far - kSeenSlack) {
                    hidden |= 1u << (ring * debug_view::kSphereTested + k);
                }
            }
        }
    }
    return hidden;
}
}  // namespace

int enemy_spheres(debug_view::Sphere* out, int max) {
    int n = 0;
    openrac_camera view;
    if (max <= 0 || !crosshair_view(view)) {
        s_seen_count = 0;
        return n;
    }
    const int item = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    float reach = look_reach(g1_weapon_by_item(item), item) * kSeenReachScale;
    if (reach <= 0.0f) {
        reach = kSeenReachDefault;
    }
    float middle[3];
    his_middle(middle);
    const float fl = std::sqrt(view.forward[0] * view.forward[0] + view.forward[1] * view.forward[1]
                               + view.forward[2] * view.forward[2]);
    openrac::gaddr drawn[debug_view::kSphereMax];
    game::each_live_moby([&](openrac::gaddr o) {
        if (!live_enemy(o)) {
            return true;
        }
        // What the lock-on cone counts (cone_enemies): its bounding sphere's size round its target point (its place at
        // its aim height, where its target reticle sits), not round the sphere's own centre (owner 1.2.564).
        float p[3];
        game::peek3(o + OMNI_MOBY_POS, p);
        p[2] += aim_height(o);
        const float hx = p[0] - middle[0], hy = p[1] - middle[1], hz = p[2] - middle[2];
        const float d[3] = {p[0] - view.eye[0], p[1] - view.eye[1], p[2] - view.eye[2]};
        const float dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const float ahead = fl > 0.0f ? (d[0] * view.forward[0] + d[1] * view.forward[1] + d[2] * view.forward[2]) / fl
                                      : 0.0f;
        if (hx * hx + hy * hy + hz * hz > reach * reach || dist <= 0.0f || ahead < kSeenFront * dist) {
            return true;  // one the weapon couldn't pick: no ring
        }
        debug_view::Sphere& s = out[n];
        drawn[n] = o;
        ++n;
        float centre[3];
        const bool read = lock_on_sphere(o, centre, s.radius);
        for (int k = 0; k < 3; ++k) {
            s.centre[k] = p[k];
        }
        s.rgba = read ? 0x40FF40C0u     // green
                      : 0xFFFF40C0u;    // its sphere unreadable: the cone counts 0.5 round it, drawn yellow
        s.hidden = 0;
        for (int i = 0; i < s_seen_count; ++i) {  // its last answer
            if (s_seen[i].moby == o) {
                s.hidden = s_seen[i].hidden;
                break;
            }
        }
        return n < max;
    });
    // This tick's re-tests, in turn round the drawn list.
    const int tests = n < kSeenBudget ? n : kSeenBudget;
    for (int j = 0; j < tests; ++j) {
        const int i = (s_seen_turn + j) % n;
        out[i].hidden = hidden_places(out[i], view, game::mod().moby_slot_of(drawn[i]));
    }
    s_seen_turn = n > 0 ? (s_seen_turn + tests) % n : 0;
    s_seen_count = n;
    for (int i = 0; i < n; ++i) {
        s_seen[i].moby = drawn[i];
        s_seen[i].hidden = out[i].hidden;
    }
    return n;
}

// Where weapons aim on a moby, over its place: its target record's aim height, else the default (as
// the Blaster's marker, GetFlaggedPvarWord L00 0x25D390).
float aim_height(openrac::gaddr o) {
    if ((peek<std::uint16_t>(o + OMNI_MOBY_FLAGS) & G1_MOBY_FLAG_TARGET_RECORD) == 0) {
        return G1_TARGET_HEIGHT_DEFAULT;
    }
    const openrac::gaddr vars = peek<std::uint32_t>(o + OMNI_MOBY_DATA);
    const openrac::gaddr record = game::valid(vars) ? peek<std::uint32_t>(vars) : 0;
    return game::valid(record) ? peek<float>(record + OMNI_TARGET_AIM_HEIGHT) : G1_TARGET_HEIGHT_DEFAULT;
}
// The green marker on a weapon's target: one rule for every weapon the mod draws one for (the Suck Cannon,
// the Devastator, the Swingshot). Its line's marker column says how it looks (g1_marker_look, weapons.h):
// the homing weapons' is the Blaster's own (Moby_Blaster_Update draws the Blaster's): at the target's aim
// height, sized by its distance from the camera (before the height is added); the Swingshot's is its
// first-person one. Every marker shows its weapon's crosshair picture (g1_crosshair, as the game's own markers
// do; owner 1.2.256), turned only with G1_MARK_SPINS.
namespace {
// Queues a picture placed at a point in the world (EffectQueue_Add, L00 0x1EE2E0, with a place, as it fills kinds
// 31..39): drawn there facing the camera, `scale` its size on screen. `w4` is the place's 4th word (the game copies
// a moby's whole place). False when the queue is full.
bool queue_at(openrac::gaddr item, const float (&point)[3], float w4, float scale, std::uint32_t colour, int kind,
              float spin) {
    const int n = s_queue != 0 ? peek<std::int32_t>(s_queue + G1_RETICLE_COUNT) : -1;
    if (n < 0 || n >= G1_RETICLE_QUEUE_MOST) {
        return false;
    }
    const openrac::gaddr e = s_queue + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(n);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(e + 4 * i, point[i]);
    }
    poke<float>(e + G1_RETICLE_POINT_W, w4);
    crosshair::queue_entry(s_queue, n, scale, colour, kind, spin, item, true);  // placed at the point
    return true;
}

// Queues a picture in the middle of the screen (no place: as the strafing crosshair, crosshair.cpp's queue_reticle),
// still and unturned, `scale` its size. False when the queue is full.
bool queue_middle(openrac::gaddr item, float scale, std::uint32_t colour, int kind) {
    const int n = s_queue != 0 ? peek<std::int32_t>(s_queue + G1_RETICLE_COUNT) : -1;
    if (n < 0 || n >= G1_RETICLE_QUEUE_MOST) {
        return false;
    }
    crosshair::queue_entry(s_queue, n, scale, colour, kind, 0.0f, item, false);  // no place: the middle
    return true;
}

// Queues a marker placed on the target: at its place raised by `height`, its place's 4th word copied.
bool queue_placed(openrac::gaddr item, openrac::gaddr target, float height, float scale, std::uint32_t colour,
                  int kind, float spin) {
    if (target == 0) {
        return false;
    }
    float point[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        point[i] = peek<float>(target + OMNI_MOBY_POS + 4u * i) + (i == 2 ? height : 0.0f);
    }
    return queue_at(item, point, peek<float>(target + OMNI_MOBY_POS + 12u), scale, colour, kind, spin);
}

void weapon_marker(openrac::gaddr item, const G1Weapon* w, const openrac_camera& view, openrac::gaddr target) {
    // No marker while it can't fire (the ready rule, lock_cam.h).
    if (!ready_now(w)) {
        return;
    }
    s_ready_item = w != nullptr ? w->item : -1;  // the lock through its wind-up: what it marks on this ready tick
    s_ready_mark = 0;
    if (target == 0) {
        return;
    }
    const G1MarkerLook& look = g1_marker_look(w);
    // An enemy a kept shot still flies at stays red until the shot ends (keeps_target draws it), never green; but it is
    // still the lock, as a green one (owner 1.2.516: a red reticle can be fired at and the shot locks on too).
    // Target reticles hidden (owner 1.2.529): the same lock, only no picture.
    if (keeps_target::flown_at(target) || s_reticles == Reticles::Hidden) {
        if (look.homes) {
            s_marked = target;
            s_ready_mark = target;
        }
        return;
    }
    float scale = look.size;
    if (look.by_distance) {
        float p[3];
        game::peek3(target + OMNI_MOBY_POS, p);
        const float dx = p[0] - view.eye[0], dy = p[1] - view.eye[1], dz = p[2] - view.eye[2];
        scale = g1_marker_scale(dx, dy, dz);
    }
    const float height = look.at_aim_height ? aim_height(target) : 0.0f;
    const float spin = g1_marked(w, G1_MARK_SPINS) ? s_lock_spin : 0.0f;
    if (queue_placed(item, target, height, scale, look.colour, crosshair::picture(w), spin) && look.homes) {
        s_marked = target;  // the homing rule: what got the marker
        s_ready_mark = target;
    }
}

void devastator_lock(openrac::gaddr item, const openrac_camera& view, const openrac_line_hit& hit, bool by_crosshair) {
    // The locked one lasts 20 ticks, or until it dies (its state's high bit) or leaves the level.
    if (s_lock != 0 && (--s_lock_ticks <= 0 || !moby_live(s_lock) || is_dead(s_lock))) {
        s_lock = 0;
    }
    if (by_crosshair) {
        // As every homing weapon: the crosshair's enemy while the crosshair is on it, no hold after.
        if (s_enemy.moby != 0 && s_enemy.moby != s_lock && s_trace) {
            char line[96];
            std::snprintf(line, sizeof line, "devastator lock: the crosshair's enemy, class %#x",
                          peek<std::int16_t>(s_enemy.moby + OMNI_MOBY_OCLASS));
            game::mod().info(line);
        }
        s_lock = s_enemy.moby;
        s_lock_ticks = static_cast<int>(G1_DEVASTATOR_LOCK_TIME / s_frame_scale + 0.5f);  // the gun's own lock time, rewritten each tick
        s_lock_height = s_lock != 0 ? aim_height(s_lock) : 0.0f;
    } else if (hit.hit && hit.moby >= 0) {
        const openrac::gaddr o = moby_in_slot(hit.moby);
        if (o != 0 && is_aim_target(o)) {
            if (o != s_lock && s_trace) {
                char line[96];
                std::snprintf(line, sizeof line, "devastator lock: slot %d class %#x", hit.moby,
                              peek<std::int16_t>(o + OMNI_MOBY_OCLASS));
                game::mod().info(line);
            }
            s_lock = o;
            s_lock_ticks = static_cast<int>(G1_DEVASTATOR_LOCK_TIME / s_frame_scale + 0.5f);
            s_lock_height = hit.point[2] - peek<float>(o + OMNI_MOBY_POS + 8);
        }
    }
    s_lock_spin = std::remainder(s_lock_spin - OMNI_TURN * s_frame_scale / 240.0f, OMNI_TURN);
    const G1Weapon* gun = g1_weapon_by_item(G1_ITEM_DEVASTATOR);
    const openrac::gaddr vars = peek<std::uint32_t>(item + OMNI_MOBY_DATA);
    if (!game::valid(vars)) {
        return;
    }
    // When its green marker shows: ready to fire (the ready rule, lock_cam.h).
    const bool can_mark = ready_now(gun);
    if (by_crosshair) {
        // The homing rule: the gun's lock is what got its green marker this tick (hidden: what would have), else none.
        if (s_lock != 0 && can_mark) {
            weapon_marker(item, gun, view, s_lock);
        }
        s_dev_vars = vars;  // aim_end puts this back if the game's own search chose another
        s_dev_lock = s_marked;
        poke<std::uint32_t>(vars + G1_DEVASTATOR_LOCK, s_dev_lock);
        if (s_dev_lock != 0) {
            poke<std::int32_t>(vars + G1_DEVASTATOR_LOCK_TICKS, s_lock_ticks);
            poke<float>(vars + G1_DEVASTATOR_LOCK_HEIGHT, s_lock_height);
        }
        return;
    }
    if (s_lock == 0) {
        return;
    }
    // The gun's own lock, as its first-person code sets it: firing, the missiles follow it.
    poke<std::uint32_t>(vars + G1_DEVASTATOR_LOCK, s_lock);
    poke<std::int32_t>(vars + G1_DEVASTATOR_LOCK_TICKS, s_lock_ticks);
    poke<float>(vars + G1_DEVASTATOR_LOCK_HEIGHT, s_lock_height);
    // Something to fire: ammo and no cooldown. weapon_marker draws its marker (the
    // reticles shown) or only marks it (hidden).
    if (can_mark) {
        weapon_marker(item, gun, view, s_lock);
    }
}
}  // namespace

float s_saved_ground = 0.0f;

// The gun's muzzle: its model's point 0, asked of the game as the weapons ask when they fire.
bool muzzle_point(openrac::gaddr gun, float out[3]) {
    if (!s_moby_point) {
        return false;
    }
    openrac::StackFrame room(game::mod(), 16);
    s_moby_point(gun, 0, room.address());
    for (int i = 0; i < 3; ++i) {
        out[i] = peek<float>(room.address() + 4u * i);
        if (!std::isfinite(out[i])) {
            return false;
        }
    }
    return true;
}

namespace {
// After the items' update, with the crosshair targeting: in third person the Devastator, firing,
// searches for a target of its own (L00 0x2B39F4..0x2B3CCC: nearest its aim, crates too) and writes
// it as its lock, which has no hook. When it chose another than the mod's lock, the mod's goes back,
// and the missiles it just sent at the game's choice (their variables +0x18) go to the mod's (or fly
// on without a target).
void devastator_keep_lock() {
    const openrac::gaddr vars = s_dev_vars;
    s_dev_vars = 0;
    const openrac::gaddr picked = peek<std::uint32_t>(vars + G1_DEVASTATOR_LOCK);
    if (picked == s_dev_lock) {
        return;
    }
    poke<std::uint32_t>(vars + G1_DEVASTATOR_LOCK, s_dev_lock);
    int missiles = 0;
    if (picked != 0) {
        game::each_live_moby([&](openrac::gaddr o) {
            if (peek<std::int16_t>(o + OMNI_MOBY_OCLASS) != G1_CLASS_DEVASTATOR_MISSILE) {
                return true;
            }
            const openrac::gaddr pv = peek<std::uint32_t>(o + OMNI_MOBY_DATA);
            if (game::valid(pv) && peek<std::uint32_t>(pv + G1_DEVASTATOR_MISSILE_TARGET) == picked) {
                poke<std::uint32_t>(pv + G1_DEVASTATOR_MISSILE_TARGET, s_dev_lock);
                ++missiles;
            }
            return true;
        });
    }
    if (s_trace) {
        char line[120];
        std::snprintf(line, sizeof line, "devastator: the game's own pick (class %#x) undone, %d missile(s) turned",
                      game::valid(picked) ? peek<std::int16_t>(picked + OMNI_MOBY_OCLASS) : 0,
                      missiles);
        game::mod().info(line);
    }
}
}  // namespace

// ---- The aiming rule every weapon shares ----
//
// 1. The crosshair's line: from the camera through the middle of the screen.
// 2. Looked along only from Ratchet's distance on: anything between the camera and him (a ledge,
//    a crate), and he himself, is ignored.
// 3. The first thing it hits, but no further than the weapon's range (the wrench ~8 units, guns
//    80); hitting nothing, the point on the line exactly that range from where the shot leaves.
// 4. The weapon fires from its hand or gun straight at that point.
struct CrosshairPoint {
    float point[3] = {0, 0, 0};
    const char* hit = "none";  // "level", "moby" (an enemy or object), or "none" (the range's point)
    openrac_line_hit line{};
};

namespace {
CrosshairPoint crosshair_point(const openrac_camera& v, const float from[3], float range) {
    CrosshairPoint out;
    const float* eye = v.eye;
    const float* f = v.forward;

    // How far along the line Ratchet is (his middle, 1.0 above his feet).
    float body[3];
    his_middle(body);
    float t_start = (body[0] - eye[0]) * f[0] + (body[1] - eye[1]) * f[1] + (body[2] - eye[2]) * f[2];
    t_start = std::fmax(t_start, 0.0f);

    // How far along the line the weapon's range reaches, measured from where the shot leaves.
    const float rel[3] = {eye[0] - from[0], eye[1] - from[1], eye[2] - from[2]};
    const float b = f[0] * rel[0] + f[1] * rel[1] + f[2] * rel[2];
    const float c = rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2] - range * range;
    float t_end = b * b - c >= 0.0f ? -b + std::sqrt(b * b - c) : t_start + range;
    t_end = std::fmax(t_end, t_start);

    float start[3];
    for (int i = 0; i < 3; ++i) {
        start[i] = eye[i] + f[i] * t_start;
        out.point[i] = eye[i] + f[i] * t_end;
    }
    if (t_end - t_start > 1e-3f) {
        const int self = game::mod().moby_slot_of(peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)));
        if (game::mod().collision_line(start, out.point, out.line, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, self)
            && out.line.hit) {
            out.hit = out.line.moby >= 0 ? "moby" : "level";
            for (int i = 0; i < 3; ++i) {
                out.point[i] = out.line.point[i];
            }
        }
    }
    return out;
}
}  // namespace

// The one camera every crosshair rule looks through (lock_cam.h).
bool crosshair_view(openrac_camera& out) {
    out = openrac_camera{};
    out.size = sizeof out;
    if (s_view_on) {
        out = s_view;
        return true;
    }
    return game::mod().camera_view(out);
}

bool crosshair_aim_point(const float from[3], float range, float out[3]) {
    openrac_camera view;
    if (!crosshair_view(view)) {
        return false;
    }
    const CrosshairPoint cp = crosshair_point(view, from, range);
    for (int i = 0; i < 3; ++i) {
        out[i] = cp.point[i];
    }
    return true;
}

bool crosshair_pitch(const float from[3], float range, float& pitch) {
    float point[3];
    if (!crosshair_aim_point(from, range, point)) {
        return false;
    }
    const float dx = point[0] - from[0], dy = point[1] - from[1], dz = point[2] - from[2];
    const float whole = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (whole < 1e-4f) {
        return false;
    }
    pitch = std::atan2(dz, whole);
    return std::isfinite(pitch);
}

// Changing weapons: the old item is deleted and the new one made several ticks later, with none in
// hand (+0x10B4 not 2) between. So that the crosshair changes at once, it is the coming item's from
// the moment one is asked for. The game's switch (level 00's program, PAL): the item asked for is
// at +0x20B8; taken up, it becomes the one selected, +0x20D4, and +0x20B8 is zeroed (L00 0x210BC8,
// 0x210D5C); the new moby is made from +0x20D4 a little later (L00 0x20F17C). So a change is under
// way while either names an item other than the one last in hand.
// The crosshair's owner: the game draws no queued crosshair whose moby is deleted (state 0xFD or
// 0xFE, L00 0x1EE460), as the old weapon's is (L00 0x2103D4), and uses the owner for nothing else.
// Between weapons Ratchet's own moby is given, which is always there.
int s_last_id = -1;    // the item last in hand...
int s_last_class = 0;  // ...and its class

// Each item id's class as learnt whenever the item is in hand (gold weapons have their own); before
// that, the weapon table's (data/weapons.h). 0: not known yet.
std::int16_t s_item_class[kItemIds] = {};

// Whether the item is its gold version (the disc's weapon_gold flags; not known: no).
bool item_gold(int id) {
    return game::disc().weapon_gold != 0 && id > 0 && id < kItemIds
           && peek<std::uint8_t>(game::disc().weapon_gold + static_cast<std::uint32_t>(id)) != 0;
}

namespace {
int class_of_item(int id) {
    if (s_item_class[id] != 0) {
        return s_item_class[id];
    }
    const G1Weapon* w = g1_weapon_by_item(id);
    return w != nullptr ? w->oclass : 0;
}
}  // namespace

// The live enemy the crosshair's line meets within the weapon's reach (its line in data/weapons.h),
// by the shared aiming rule, or none. An enemy is as the game's R.Y.N.O. lock-on tells one (is_enemy);
// a dead one doesn't count. Crates and other objects count only for a G1_MARK_TARGETS_ANY weapon with
// target_objects on (live_target, owner 1.2.509; never before, the owner's choice 1.2.116). One answer for "Crosshair turns red on enemies" (a picture) and the
// crosshair targeting (crosshair_targeting).
bool s_enemy_noted = false;  // this tick's trace note is written (the crosshair may be queued twice)

namespace {
// The crosshair's line within the weapon's reach, from his middle (the shared aiming rule). False: no camera view,
// or the weapon has no reach.
// How far from his middle the crosshair looks for what it is on (its line, its lock-on cone): the weapon's reach; for a
// weapon with a hit area, a little further, the hit area deciding (in_hit_area): its own reach (the Walloper's 1.6 from
// his middle) keeps only the line's stretch at his head's height, over enemies before him (1.2.556).
float look_reach(const G1Weapon* w, int item_id) {
    const G1HitArea* area = w != nullptr ? g1_hit_area(w->item) : nullptr;
    return area != nullptr ? area->look : g1_reach(w, item_gold(item_id));
}

bool crosshair_line(const G1Weapon* w, int item_id, CrosshairPoint& cp) {
    const float reach = look_reach(w, item_id);
    if (w == nullptr || reach <= 0.0f) {
        return false;
    }
    openrac_camera view;
    if (!crosshair_view(view)) {
        return false;
    }
    float middle[3];
    his_middle(middle);
    cp = crosshair_point(view, middle, reach);
    return true;
}

// The hit-area rule (k_g1_hit_areas, data/weapons.h; owner 1.2.552): whether a sphere (centre, radius) reaches one of
// the weapon's hit spheres round him now, on the flat (height left to the caller).
bool touches_hit_spheres(const G1HitArea* a, const float centre[3], float radius) {
    const float x = peek<float>(hero_at(OMNI_HERO_POS)), y = peek<float>(hero_at(OMNI_HERO_POS) + 4);
    const float facing = peek<float>(hero_at(OMNI_HERO_FACING));
    const float side = a->side * (3.14159265f / 180.0f);
    const float touch = (a->radius + radius) * (a->radius + radius);
    for (int i = -1; i <= 1; ++i) {
        if (i != 0 && a->side <= 0.0f) {
            continue;
        }
        const float way = facing + static_cast<float>(i) * side;
        const float d[2] = {centre[0] - (x + a->ahead * std::cos(way)), centre[1] - (y + a->ahead * std::sin(way))};
        if (d[0] * d[0] + d[1] * d[1] <= touch) {
            return true;
        }
    }
    return false;
}

// ...whether the strike would hit an enemy (owner 1.2.557: "the base of an enemy"): its feet (its place) between a step
// below his feet and the spheres' top, and its body (bounding sphere) reaching a sphere on the flat. Its whole height
// counts then (red on its head too); one floating above never counts, wherever the crosshair is on it. A weapon with no
// hit area: yes (its reach alone tells).
bool in_hit_area(const G1Weapon* w, openrac::gaddr o) {
    const G1HitArea* a = w != nullptr ? g1_hit_area(w->item) : nullptr;
    if (a == nullptr) {
        return true;
    }
    const float feet = peek<float>(o + OMNI_MOBY_POS + 8)
                       - peek<float>(hero_at(OMNI_HERO_POS) + 8);
    if (feet < a->feet_low || feet > a->feet_high) {
        return false;
    }
    float c[3];
    float r = 0.0f;
    moby_sphere(o, c, r);
    return touches_hit_spheres(a, c, r);
}

// The moby the line met (0: none).
openrac::gaddr moby_met(const CrosshairPoint& cp) {
    return cp.line.hit && cp.line.moby >= 0 ? moby_in_slot(cp.line.moby) : 0;
}

// Whether the moby the crosshair's line met counts as the weapon's target (live_target: a live enemy, or with
// target_objects anything a G1_MARK_TARGETS_ANY weapon may aim at).
bool target_met(const G1Weapon* w, openrac::gaddr o) {
    return o != 0 && live_target(w, o);
}
}  // namespace

bool crosshair_aim(int item_id, CrosshairAim& out) {
    CrosshairPoint cp;
    const G1Weapon* w = g1_weapon_by_item(item_id);
    if (!crosshair_line(w, item_id, cp)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out.point[i] = cp.point[i];
    }
    out.hit = cp.line.hit != 0;
    const openrac::gaddr o = moby_met(cp);
    out.enemy = target_met(w, o) ? o : 0;
    return true;
}

int cone_enemies(int item_id, openrac::gaddr* out, int max, float* off) {
    const G1Weapon* w = g1_weapon_by_item(item_id);
    const float cone = cone_now(w);
    if (max <= 0) {
        return 0;
    }
    if (cone <= 0.0f) {
        // The line alone: the red crosshair's enemy.
        CrosshairAim aim;
        if (!crosshair_aim(item_id, aim) || aim.enemy == 0) {
            return 0;
        }
        out[0] = aim.enemy;
        if (off != nullptr) {
            off[0] = 0.0f;
        }
        return 1;
    }
    openrac_camera view;
    const float reach = look_reach(w, item_id);
    if (reach <= 0.0f || !crosshair_view(view)) {
        return 0;
    }
    float middle[3];
    his_middle(middle);
    const float fl = std::sqrt(view.forward[0] * view.forward[0] + view.forward[1] * view.forward[1]
                               + view.forward[2] * view.forward[2]);
    if (fl <= 0.0f) {
        return 0;
    }
    int n = 0;
    float gaps[64];
    openrac::gaddr found[64];
    game::each_live_moby([&](openrac::gaddr o) {
        if (!live_enemy(o)) {
            return true;
        }
        float p[3];
        game::peek3(o + OMNI_MOBY_POS, p);
        p[2] += aim_height(o);
        // Within the weapon's reach from his middle (as its line reaches).
        const float hx = p[0] - middle[0], hy = p[1] - middle[1], hz = p[2] - middle[2];
        if (hx * hx + hy * hy + hz * hz > reach * reach) {
            return true;
        }
        // Round from the crosshair's line, as seen from the eye; its bounding sphere counts, as the line meets its
        // body.
        const float d[3] = {p[0] - view.eye[0], p[1] - view.eye[1], p[2] - view.eye[2]};
        const float dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dist <= 0.0f) {
            return true;
        }
        const float ahead = (d[0] * view.forward[0] + d[1] * view.forward[1] + d[2] * view.forward[2]) / fl;
        const float gap = std::acos(std::fmax(-1.0f, std::fmin(1.0f, ahead / dist)));
        float c[3];
        float r = 0.0f;
        lock_on_sphere(o, c, r);
        const float body = std::atan2(std::fmin(r, dist), dist);
        if (ahead <= 0.0f || gap - body > cone) {
            return true;
        }
        // Nothing of the level between the eye and it.
        openrac_line_hit hit{};
        if (game::mod().collision_line(view.eye, p, hit, OPENRAC_LINE_LEVEL, -1) && hit.hit) {
            const float wx = hit.point[0] - view.eye[0], wy = hit.point[1] - view.eye[1], wz = hit.point[2] - view.eye[2];
            if (std::sqrt(wx * wx + wy * wy + wz * wz) < dist - G1_CONE_WALL_SLACK) {
                return true;
            }
        }
        // Kept in order, nearest the line first.
        const float key = std::fmax(0.0f, gap - body);
        int at = n;
        while (at > 0 && gaps[at - 1] > key) {
            if (at < 64) {
                gaps[at] = gaps[at - 1];
                found[at] = found[at - 1];
            }
            --at;
        }
        if (at < 64) {
            gaps[at] = key;
            found[at] = o;
            if (n < 64) {
                ++n;
            }
        }
        return true;
    });
    const int count = n < max ? n : max;
    for (int i = 0; i < count; ++i) {
        out[i] = found[i];
        if (off != nullptr) {
            off[i] = gaps[i];
        }
    }
    return count;
}

int cone_lines(debug_view::Line* out, int max) {
    if (max <= 0) {
        return 0;
    }
    const int item = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    const G1Weapon* w = g1_weapon_by_item(item);
    const float cone = cone_now(w);
    const float reach = look_reach(w, item);  // as far as the cone looks (cone_enemies)
    openrac_camera view;
    if (cone <= 0.0f || reach <= 0.0f || !crosshair_view(view)) {
        return 0;
    }
    // The cone's far end: as far from the eye as his middle is, plus the reach.
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)) - view.eye[0];
    const float hy = peek<float>(hero_at(OMNI_HERO_POS) + 4) - view.eye[1];
    const float hz = peek<float>(hero_at(OMNI_HERO_POS) + 8) + kGunHeight - view.eye[2];
    const float far = std::sqrt(hx * hx + hy * hy + hz * hz) + reach;
    const float spread = std::tan(cone);
    constexpr int kRound = 24;     // segments a ring
    constexpr int kSpokes = 8;     // lines along its side
    constexpr float kNear = 3.0f;  // its start, ahead of the eye
    const float rings[] = {kNear, far * 0.25f, far * 0.5f, far * 0.75f, far};
    auto at = [&](float d, float turn, float p[3]) {
        const float r = d * spread;
        const float c = std::cos(turn) * r;
        const float s = std::sin(turn) * r;
        for (int k = 0; k < 3; ++k) {
            p[k] = view.eye[k] + view.forward[k] * d + view.left[k] * c + view.up[k] * s;
        }
    };
    constexpr std::uint32_t kColour = 0x40FF40FFu;  // green, as the lock-on markers
    int n = 0;
    for (float d : rings) {
        for (int i = 0; i < kRound && n < max; ++i) {
            debug_view::Line& l = out[n++];
            at(d, OMNI_TURN * static_cast<float>(i) / kRound, l.from);
            at(d, OMNI_TURN * static_cast<float>(i + 1) / kRound, l.to);
            l.rgba = kColour;
        }
    }
    for (int i = 0; i < kSpokes && n < max; ++i) {
        debug_view::Line& l = out[n++];
        at(kNear, OMNI_TURN * static_cast<float>(i) / kSpokes, l.from);
        at(far, OMNI_TURN * static_cast<float>(i) / kSpokes, l.to);
        l.rgba = kColour;
    }
    return n;
}

namespace {
CrosshairEnemy crosshair_enemy(const G1Weapon* w, int item_id) {
    if (cone_now(w) > 0.0f) {
        // A weapon with a lock-on cone (on this device): the cone's first enemy, nearest the crosshair's line, its aim
        // point the place the crosshair is on (the shared rule, cone_enemies).
        // The cone catches enemies only; with none in it, a weapon that targets anything (live_target) still takes
        // what the crosshair's line is right on (a crate, a button), as without the cone.
        // A weapon with a hit area: the nearest to the line of those it would hit (in_hit_area; yes for any other).
        openrac::gaddr in_cone[8] = {};
        const int n = cone_enemies(item_id, in_cone, 8);
        for (int i = 0; i < n; ++i) {
            const openrac::gaddr o = in_cone[i];
            if (!in_hit_area(w, o)) {
                continue;
            }
            CrosshairEnemy found;
            found.moby = o;
            game::peek3(o + OMNI_MOBY_POS, found.point);
            found.point[2] += aim_height(o);
            return found;
        }
        if (!s_target_objects || !g1_marked(w, G1_MARK_TARGETS_ANY)) {
            return {};
        }
    }
    CrosshairPoint cp;
    if (!crosshair_line(w, item_id, cp)) {
        return {};
    }
    const openrac::gaddr o = moby_met(cp);
    if (o == 0) {
        return {};
    }
    const bool enemy = target_met(w, o) && in_hit_area(w, o);  // a weapon with a hit area: one it would hit
    if (s_trace && o != 0 && !s_enemy_noted) {
        s_enemy_noted = true;
        const openrac::gaddr cls = peek<std::uint32_t>(o + OMNI_MOBY_CLASS);
        const int kind = game::valid(cls) ? peek<std::int16_t>(cls + OMNI_CLASS_KIND) : -1;
        char note[96];
        std::snprintf(note, sizeof note, " | crosshair on class %#x kind %d%s%s",
                      peek<std::int16_t>(o + OMNI_MOBY_OCLASS), kind, is_aim_target(o) ? " aimable" : "",
                      enemy ? (is_enemy(o) ? " (enemy)" : " (target)")
                            : (target_met(w, o) ? " (out of its hit area)" : ""));
        s_note += note;
    }
    CrosshairEnemy found;
    if (enemy) {
        found.moby = o;
        for (int i = 0; i < 3; ++i) {
            found.point[i] = cp.line.point[i];
        }
    }
    return found;
}
}  // namespace

// Debug "Suck Cannon laser marker" (suck_laser_marker, owner 1.2.270, a test to build on): in the passive camera
// (the passive camera), with the Suck Cannon in hand, a second copy of its crosshair picture for where the
// invisible laser ends: crosshair_point from the gun's muzzle within G1_SUCK_SHOT_REACH (the first thing it meets;
// meeting nothing, its end in the air, half see-through), the point the Modified Suck Cannon's arc aims at (lob::land_point); only while the gun
// holds an enemy to fire (loaded). It is sized
// by its distance (owner: "size 2"), bigger as the point comes nearer: the crosshair's own size at its nearest (by
// Ratchet; owner 1.2.274), a third of it at its furthest (laser_scale, owner 1.2.278). The point lies on the line through the screen's
// middle, so it is drawn there, still: only its size changes (owner 1.2.275). The crosshair in the middle stays
// (owner 1.2.273); the marker takes its colour (crosshair::colour_of: white, red on the crosshair's enemy; owner
// 1.2.272, was blue).
namespace {
// Its size at `d` from the camera, Ratchet `near` from it along the line (both units in the world): the crosshair's
// (1) at near, kLaserSmallest at the laser's furthest (G1_SUCK_SHOT_REACH past him), object-like between (by
// 1 / distance, as a thing in the world shrinks: fast near, slow far). Owner's pick of six tried (1.2.276-1.2.277:
// smallest 25 / 33 / 50%, even steps by distance or object-like).
constexpr float kLaserSmallest = 0.33f;
// Its colour word's alpha (AABBGGRR) when the laser meets nothing: half of the PS2's full alpha 0x80 (owner: 50%).
// Unchecked in game: the crosshairs' own colours carry 0xFF; if OpenRAC reads 0xFF as full, this shows about 25%.
constexpr std::uint32_t kLaserFarAlpha = 0x40000000u;

float laser_scale(float near, float d) {
    near = std::fmax(near, 0.5f);
    const float last = near / (near + G1_SUCK_SHOT_REACH);
    const float t = std::fmin(std::fmax((near / d - last) / (1.0f - last), 0.0f), 1.0f);  // 1 by him, 0 at the furthest
    return kLaserSmallest + (1.0f - kLaserSmallest) * t;
}

void laser_marker(openrac::gaddr owner, int id, std::uint32_t colour) {
    if (id != G1_ITEM_SUCK_CANNON || owner == 0 || !tags::has(tags::Tag::PassiveCamera)
        || !loaded(g1_weapon_by_item(id))) {  // nothing to fire: none (owner 1.2.279)
        return;
    }
    if (peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY)) != owner) {
        return;  // changing items: Ratchet holds the crosshair, not the gun
    }
    openrac_camera view;
    if (!crosshair_view(view)) {
        return;
    }
    float from[3];
    if (!muzzle_point(owner, from)) {
        his_middle(from);
    }
    // Aimed at nothing (the sky, or past its reach): at the laser's end in the air (so about its smallest), half
    // see-through, as the shot goes on past it (owner 1.2.281; none 1.2.271-1.2.278 and 1.2.280, solid 1.2.279).
    const CrosshairPoint cp = crosshair_point(view, from, G1_SUCK_SHOT_REACH);
    if (std::string(cp.hit) == "none") {
        colour = (colour & 0x00FFFFFFu) | kLaserFarAlpha;
    }
    const float(&point)[3] = cp.point;
    const float dx = point[0] - view.eye[0], dy = point[1] - view.eye[1], dz = point[2] - view.eye[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(d > 0.01f)) {
        return;
    }
    // Its size: the crosshair's (scale 1) at Ratchet's distance along the line (where the laser starts, crosshair_point:
    // a point right by him, e.g. a wall he stands at; owner 1.2.274), the chosen smallest at the furthest.
    const float* f = view.forward;
    const float near = (peek<float>(hero_at(OMNI_HERO_POS)) - view.eye[0]) * f[0]
                       + (peek<float>(hero_at(OMNI_HERO_POS) + 4) - view.eye[1]) * f[1]
                       + (peek<float>(hero_at(OMNI_HERO_POS) + 8) + kGunHeight - view.eye[2]) * f[2];
    const float scale = laser_scale(near, d);
    // Drawn in the middle of the screen, where the point always is: only its size moves (owner 1.2.275; placed at the
    // point in the world, 1.2.270-1.2.274, it shook a little as the camera moved).
    queue_middle(owner, scale, colour, G1_RETICLE_SUCK_CANNON);
}

// The crosshair (a picture only): the item in hand's, or the coming item's while weapons change
// (above). A coming item whose class isn't known yet keeps the last crosshair until it is in hand.
void crosshair_tick() {
    openrac::gaddr owner = 0;
    int class_for = 0;
    int id_for = 0;  // ...and its item id
    const openrac::gaddr item = game::ready_item();
    if (item != 0) {
        const int id = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
        owner = item;
        class_for = peek<std::int16_t>(item + OMNI_MOBY_OCLASS);
        id_for = id;
        if (id > 0 && id < kItemIds) {
            s_item_class[id] = static_cast<std::int16_t>(class_for);
        }
        s_last_id = id;
        s_last_class = class_for;
    } else if (s_last_id >= 0) {
        const int asked = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ASKED));
        const int coming = asked != 0 ? asked : peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_SELECTED));
        if (coming > 0 && coming < kItemIds && coming != G1_ITEM_NONE && coming != s_last_id) {
            owner = peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY));
            class_for = class_of_item(coming) != 0 ? class_of_item(coming) : s_last_class;
            id_for = class_of_item(coming) != 0 ? coming : s_last_id;
            if (s_trace) {
                char note[80];
                std::snprintf(note, sizeof note, " | changing item %d>%d (asked %d) crosshair of %#x", s_last_id,
                              coming, asked, class_for);
                s_note = note;
            }
        }
    }
    const bool view_on = s_on;
    // The crosshair's enemy, worked out when the red crosshair or the crosshair targeting wants it.
    const G1Weapon* w = g1_weapon_by_class(class_for);
    // The ammo rule (owner 1.2.560, as 1.2.279-1.2.547): out of ammo it can't fire, so no red (its usual colour). Reloading
    // changes nothing (owner 1.2.547).
    const bool red = crosshair::enemy_colour() && w != nullptr && w->turns_red && crosshair::picture(w) != G1_CROSSHAIR_NONE
                     && loaded(w);
    // What the crosshair is on: one answer, by what the item's line says it looks for (g1_looks_for,
    // weapons.h). The crosshair turns red on it.
    const bool here = view_on && owner != 0;
    const G1LooksFor looks = g1_looks_for(w);
    // The crosshair's enemy, for the red crosshair (an item that looks for enemies) or the crosshair targeting.
    s_enemy = here && ((red && looks == G1_LOOKS_FOR_ENEMIES) || targets_by_crosshair(w)) ? crosshair_enemy(w, id_for)
                                                                                         : CrosshairEnemy{};
    bool on = false;
    openrac::gaddr swing_point = 0;  // the Swingshot's, for its green marker too (the target reticles shown)
    switch (looks) {
    case G1_LOOKS_FOR_ENEMIES:
        on = s_enemy.moby != 0;
        break;
    case G1_LOOKS_FOR_OWN_LOCK:
        on = s_own_lock;
        break;
    case G1_LOOKS_FOR_SWING_POINTS: {
        swing_point = here && (red || s_reticles == Reticles::Shown) ? swingshot::crosshair_target() : 0;
        on = swing_point != 0;
        break;
    }
    }
    s_own_lock = false;
    on = on || s_green_marker;  // the green marker rule
    const bool faint = here && crosshair_faint(w);  // the faint crosshair rule (data/weapons.h)
    if (s_trace && faint) {
        s_note += " | crosshair faint: no ammo";
    }
    crosshair::tick(s_ticks, view_on, s_queue, s_frame_scale, owner, class_for, red && on, faint);
    if (s_laser_marker && here) {
        laser_marker(owner, id_for, crosshair::colour_of(class_for));  // white, red on the crosshair's enemy
    }
    // The Swingshot's green marker on its target, as its first-person view queues it (L00 0x2C75F4 / 0x2C7638).
    openrac_camera view;
    if (swing_point != 0 && s_reticles == Reticles::Shown && crosshair_view(view)) {
        weapon_marker(owner, w, view, swing_point);
    }
}
}  // namespace
openrac::gaddr crosshair_enemy_now(float point[3]) {
    const int id = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    const G1Weapon* w = game::ready_item() != 0 ? g1_weapon_by_item(id) : nullptr;
    // As crosshair_tick's rule for s_enemy, less what is only the picture's (the red crosshair's own setting).
    if (w == nullptr || !w->turns_red || w->crosshair == G1_CROSSHAIR_NONE || !loaded(w)
        || !(g1_looks_for(w) == G1_LOOKS_FOR_ENEMIES || targets_by_crosshair(w))) {
        return 0;
    }
    const CrosshairEnemy found = crosshair_enemy(w, id);
    if (found.moby == 0) {
        return 0;
    }
    game::peek3(found.moby + OMNI_MOBY_POS, point);
    point[2] += aim_height(found.moby);
    return found.moby;
}

void crosshair_held() {
    crosshair_tick();  // the same tick count: it neither grows nor shrinks while held
}

bool crosshair_target(openrac::gaddr& target) {
    // The homing rule: in the passive camera, the crosshair's enemy (its marker drawn with the reticles shown, not
    // with them hidden: the same lock, owner 1.2.529); outside it (homing_rule_on: strafing only) the game's own pick.
    if (!homing_rule_on(G1_ITEM_BLASTER) || !s_targeting) {  // (asked by the Blaster's pick)
        return false;
    }
    target = s_enemy.moby;
    if (s_trace && target != 0) {
        s_note += " | auto-aim on the crosshair's enemy";
    }
    return true;
}

openrac::gaddr crosshair_target_enemy(float& height) {
    height = 0.0f;
    // The homing rule: only what got the marker this tick (green, or red: keeps_target), or, through the gun's
    // wind-up, what it marked on its last ready tick (launch_mark).
    const openrac::gaddr o = s_targeting && s_marked != 0 ? s_marked : launch_mark();
    if (o == 0) {
        return 0;
    }
    height = aim_height(o);
    return o;
}

openrac::gaddr marked_enemy() {
    return s_marked;
}

float lock_spin() {
    return s_lock_spin;
}

bool has_ammo(const G1Weapon* weapon) { return loaded(weapon); }

bool homing_rule_on(int item) {
    // Strafing only (owner 1.2.481): outside it the weapons target as the original game does (G1Outside).
    return homing_rule(item) && s_on;
}

namespace {
// The heading a gun aims along outside strafing, as the game reads it for its items (the Suck Cannon's pull, L00
// 0x2DB700): in first person the game camera's yaw and pitch (its pitch negated), else the item's own (hero
// ITEM_YAW, and the gun's pitch or the hero's ITEM_PITCH). (suck_cone.cpp reads the same, with its pull's pitch.)
bool item_heading(openrac::gaddr gun, float& yaw, float& pitch) {
    const std::int32_t state = peek<std::int32_t>(hero_at(OMNI_HERO_STATE));
    if (state == G1_STATE_LOOK || state == G1_STATE_LOOK_RELEASE_WAIT) {
        const openrac::gaddr cam = game::level_at(game::disc().game_camera);
        yaw = peek<float>(cam + OMNI_GAME_CAMERA_YAW);
        pitch = -peek<float>(cam + OMNI_GAME_CAMERA_PITCH);
    } else {
        yaw = peek<float>(hero_at(OMNI_HERO_ITEM_YAW));
        pitch = peek<std::int16_t>(hero_at(OMNI_HERO_ITEM_PITCH_FROM_GUN)) == 1 ? peek<float>(gun + OMNI_MOBY_PITCH)
                                                                                   : peek<float>(hero_at(OMNI_HERO_ITEM_PITCH));
    }
    return std::isfinite(yaw) && std::isfinite(pitch);
}

// Whether nothing of the level stands between `from` and `to` (a hit within G1_CONE_WALL_SLACK of `to` is the
// target's own floor or skin).
bool level_clear(const float from[3], const float to[3]) {
    openrac_line_hit hit{};
    if (!game::mod().collision_line(from, to, hit, OPENRAC_LINE_LEVEL, -1) || !hit.hit) {
        return true;
    }
    const float wx = hit.point[0] - from[0], wy = hit.point[1] - from[1], wz = hit.point[2] - from[2];
    const float tx = to[0] - from[0], ty = to[1] - from[1], tz = to[2] - from[2];
    return std::sqrt(wx * wx + wy * wy + wz * wz) >= std::sqrt(tx * tx + ty * ty + tz * tz) - G1_CONE_WALL_SLACK;
}

// The facing rule (G1_OUTSIDE_FACING): the Blaster's own pick (G1_FACING_ANGLE, weapons.h) for a weapon the game
// gives none: the nearest live enemy whose aim point is within the weapon's reach of `from` and within
// G1_FACING_ANGLE of the gun's heading (past it, less the angle its size takes), with a clear line to it from the
// camera's eye and from `from`. 0: none.
openrac::gaddr facing_enemy(const G1Weapon* w, int item_id, openrac::gaddr gun, const float from[3],
                            const openrac_camera& view) {
    float yaw = 0.0f, pitch = 0.0f;
    const float reach = g1_reach(w, item_gold(item_id));
    if (reach <= 0.0f || !item_heading(gun, yaw, pitch)) {
        return 0;
    }
    // The heading as the game measures it: the height gap over the whole distance is tan(pitch).
    const float s = std::fmax(-1.0f, std::fmin(1.0f, std::tan(pitch)));
    const float flat = std::sqrt(1.0f - s * s);
    const float dir[3] = {flat * std::cos(yaw), flat * std::sin(yaw), s};
    openrac::gaddr best = 0;
    float best_d = reach;
    game::each_live_moby([&](openrac::gaddr o) {
        if (!live_enemy(o)) {
            return true;
        }
        float p[3];
        game::peek3(o + OMNI_MOBY_POS, p);
        p[2] += aim_height(o);
        const float d[3] = {p[0] - from[0], p[1] - from[1], p[2] - from[2]};
        const float dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dist <= 0.0f || dist > best_d) {
            return true;
        }
        float gap = std::acos(std::fmax(-1.0f, std::fmin(1.0f, (d[0] * dir[0] + d[1] * dir[1] + d[2] * dir[2]) / dist)));
        if (gap > G1_FACING_ANGLE) {
            float c[3];
            float r = 0.0f;
            moby_sphere(o, c, r);
            if (r < dist) {
                gap = std::fmax(0.0f, gap - std::asin(r / dist));
            }
        }
        if (gap >= G1_FACING_ANGLE || !level_clear(view.eye, p) || !level_clear(from, p)) {
            return true;
        }
        best = o;
        best_d = dist;
        return true;
    });
    return best;
}

// Outside strafing, a G1_OUTSIDE_FACING weapon in hand (with Suck Cannon aims like the Blaster on, the reticles
// not off, something to fire): its green marker (hidden: only its lock) on facing_enemy, and it homes on that (the homing rule's s_marked,
// crosshair_target_enemy), from aim_begin to aim_end.
void facing_targeting() {
    if (!s_facing_aim || s_reticles == Reticles::Off) {
        return;
    }
    const openrac::gaddr item = game::ready_item();
    if (item == 0) {
        return;
    }
    const G1Weapon* w = g1_weapon_by_class(peek<std::int16_t>(item + OMNI_MOBY_OCLASS));
    openrac_camera view;
    if (g1_outside(w) != G1_OUTSIDE_FACING || !ready_now(w) || !crosshair_view(view)) {
        return;
    }
    float from[3];
    if (!muzzle_point(item, from)) {
        his_middle(from);
    }
    s_targeting = true;
    weapon_marker(item, w, view, facing_enemy(w, w->item, item, from, view));
}


// Turns his rotation rows (hero +0x640, which rac1's weapons fire along) to this yaw and pitch for the
// items' update; aim_end puts them back. With 'forward' (G1_MARK_AIM_FORWARD), his ready-made
// forward (hero +0x670, worked out from the rows before the items' update) too. Returns whether his
// rows hold his axes as columns.
bool set_rows(float facing, float yaw, float pitch, bool forward) {
    const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw);
    const float axes[3][3] = {{cp * cy, cp * sy, sp}, {-sy, cy, 0.0f}, {-sp * cy, -sp * sy, cp}};
    // His rows hold his axes as rows or as columns: whichever has his facing in its first.
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 4; ++i) {
            s_saved_basis[4 * r + i] = peek<float>(hero_at(OMNI_HERO_BASIS) + 16u * r + 4u * i);
        }
    }
    const float fx = std::cos(facing), fy = std::sin(facing);
    const float as_rows = s_saved_basis[0] * fx + s_saved_basis[1] * fy;
    const float as_cols = s_saved_basis[0] * fx + s_saved_basis[4] * fy;
    const bool cols = as_cols > as_rows;
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 3; ++i) {
            poke<float>(hero_at(OMNI_HERO_BASIS) + 16u * r + 4u * i, cols ? axes[i][r] : axes[r][i]);
        }
    }
    // On a slope the guns take half the ground's pitch off their own (the Blaster's
    // pitch -= ground_pitch * 0.5, visibomb_and_pyrocitor.c), so the shot dipped below the crosshair
    // going up or down hill. For the items' update the ground counts as flat.
    s_saved_ground = peek<float>(hero_at(OMNI_HERO_GROUND_PITCH));
    poke<float>(hero_at(OMNI_HERO_GROUND_PITCH), 0.0f);
    if (s_trace && std::fabs(s_saved_ground) > 0.02f) {
        char g[48];
        std::snprintf(g, sizeof g, " slope %.0f ignored", s_saved_ground * OMNI_DEG_PER_RAD);
        s_note += g;
    }
    if (forward) {
        for (int i = 0; i < 3; ++i) {
            s_saved_forward[i] = peek<float>(hero_at(OMNI_HERO_FORWARD) + 4u * i);
            poke<float>(hero_at(OMNI_HERO_FORWARD) + 4u * i, axes[0][i]);
        }
    }
    s_forward_set = forward;
    s_aimed = true;
    return cols;
}


// Outside the aim camera, with the mod's camera shown: a shot he steers in its own view leaves the way the camera looks
// (turn_launched_shot, after the items' update).
void launch_with_the_view() {
    const openrac::gaddr item = s_along_on && s_view_on ? game::ready_item() : 0;
    const G1Weapon* weapon =
        item != 0 ? g1_weapon_by_class(peek<std::int16_t>(item + OMNI_MOBY_OCLASS)) : nullptr;
    if (weapon == nullptr || g1_launched_shot(weapon->item) == nullptr) {
        return;
    }
    s_launch = g1_launched_shot(weapon->item);
    s_launch_level = s_launch_mods = true;
    s_launch_view = s_view;
    s_launch_state_before = peek<std::int32_t>(hero_at(OMNI_HERO_STATE));
}
}  // namespace

namespace {
// Debug laser: the aim point alone, so it shows whatever is in hand (a gun's record below
// replaces it).
void probe_aim_point() {
    openrac_camera v;
    if (crosshair_view(v)) {
        AimRecord r;
        r.tick = s_ticks;
        r.valid = true;
        float middle[3];
        his_middle(middle);
        const CrosshairPoint cp = crosshair_point(v, middle, OMNI_AIM_DISTANCE_GUN);
        r.hit = cp.hit;
        for (int i = 0; i < 3; ++i) {
            r.cam_up[i] = v.up[i];
        }
        for (int i = 0; i < 3; ++i) {
            r.aim_point[i] = cp.point[i];
        }
        s_aim_rec = r;
    }
}

// Debug laser: the wrench in hand (item 8) under the passive camera's view: its throw's aim, live.
void probe_wrench_aim(openrac::gaddr item) {
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS) + 4);
    const float hz = peek<float>(hero_at(OMNI_HERO_POS) + 8);
    float hand[3] = {peek<float>(item + OMNI_MOBY_POS), peek<float>(item + OMNI_MOBY_POS + 4),
                     peek<float>(item + OMNI_MOBY_POS + 8)};
    const char* from = "hand";
    if (!((hand[0] - hx) * (hand[0] - hx) + (hand[1] - hy) * (hand[1] - hy) + (hand[2] - hz) * (hand[2] - hz)
          < 9.0f)) {
        hand[0] = hx, hand[1] = hy, hand[2] = hz + kGunHeight;
        from = "feet";
    }
    const CrosshairPoint aim = crosshair_point(s_view, hand, OMNI_AIM_DISTANCE_WRENCH);
    AimRecord r;
    r.tick = s_ticks;
    r.valid = true;
    r.hit = aim.hit;
    r.shot = true;
    r.wrench = true;
    r.from_kind = from;
    for (int i = 0; i < 3; ++i) {
        r.from[i] = hand[i];
        r.to[i] = aim.point[i];
        r.aim_point[i] = aim.point[i];
        r.cam_up[i] = s_view.up[i];
    }
    s_aim_rec = r;
}

// Where a shot leaves from, into `origin`, and its name for the trace: the muzzle (the gun model's point 0, where
// the game spawns the shot); else the gun's own place; else his feet + 1.0 if neither is near him (hx, hy, hz).
const char* shot_origin(openrac::gaddr item, float hx, float hy, float hz, float out[3]) {
    auto near_him = [&](const float p[3]) {
        const float ox = p[0] - hx, oy = p[1] - hy, oz = p[2] - hz;
        return ox * ox + oy * oy + oz * oz < 9.0f;
    };
    float origin[3] = {peek<float>(item + OMNI_MOBY_POS), peek<float>(item + OMNI_MOBY_POS + 4),
                       peek<float>(item + OMNI_MOBY_POS + 8)};
    const char* from = "gun";
    float muzzle[3];
    if (muzzle_point(item, muzzle) && near_him(muzzle)) {
        for (int i = 0; i < 3; ++i) {
            origin[i] = muzzle[i];
        }
        from = "muzzle";
    } else if (!near_him(origin)) {
        origin[0] = hx, origin[1] = hy, origin[2] = hz + kGunHeight;
        from = "feet";
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = origin[i];
    }
    return from;
}
}  // namespace

void aim_begin() {
    aim_end();
    s_note.clear();
    s_enemy_noted = false;
    if (!in_launch()) {
        s_ready_mark = 0;  // the lock through a wind-up lasts only while the gun stays in its launch states
    }
    crosshair_tick();
    if (!s_on) {
        s_aim_said = false;
        facing_targeting();  // outside strafing: the game's own targeting, but for a G1_OUTSIDE_FACING weapon
        launch_with_the_view();
        return;
    }
    if (s_probe) {
        probe_aim_point();
    }
    const openrac::gaddr item = game::ready_item();
    if (item == 0) {
        return;
    }
    const int oclass = peek<std::int16_t>(item + OMNI_MOBY_OCLASS);
    // The wrench in hand (item 8) under the passive camera's view: its throw's aim, live, for the laser.
    if (s_probe && s_view_on && peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID)) == G1_ITEM_WRENCH) {
        probe_wrench_aim(item);
    }
    const G1Weapon* weapon = g1_weapon_by_class(oclass);
    s_targeting = targets_by_crosshair(weapon);  // the Blaster's pick (game.cpp) asks crosshair_target
    if (!aims_at_crosshair(weapon)) {  // the wrench, gadgets and the other weapons: as without strafing
        return;
    }

    openrac_camera view;
    if (!crosshair_view(view)) {
        return;
    }

    // From the muzzle, the gun's own place or his feet (shot_origin).
    const float facing = peek<float>(hero_at(OMNI_HERO_FACING));
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS) + 4);
    const float hz = peek<float>(hero_at(OMNI_HERO_POS) + 8);
    float origin[3];
    const char* from = shot_origin(item, hx, hy, hz, origin);
    const float gx = origin[0], gy = origin[1], gz = origin[2];

    // At the point the shared rule gives (guns' range 80).
    const float gun[3] = {gx, gy, gz};
    const CrosshairPoint aim = crosshair_point(view, gun, OMNI_AIM_DISTANCE_GUN);
    const char* what = aim.hit;
    const float* target = aim.point;
    // The Devastator's lock-on: unless the target reticles are off; its green marker only with them
    // shown (weapon_marker).
    if (g1_marked(weapon, G1_MARK_LOCKS_ON) && s_reticles != Reticles::Off) {
        devastator_lock(item, view, aim.line, s_targeting);
    }
    if (s_targeting && s_reticles != Reticles::Off && g1_marked(weapon, G1_MARK_TARGET_MARKER) && ready_now(weapon)) {
        weapon_marker(item, weapon, view, s_enemy.moby);
    }

    // The yaw (within UYA's 80 degrees of his facing) and pitch his rows take.
    const float dx = target[0] - gx, dy = target[1] - gy, dz = target[2] - gz;
    const float reach = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float flat = std::sqrt(dx * dx + dy * dy);
    float yaw = flat > 1e-4f ? std::atan2(dy, dx) : facing;
    const float off = std::remainder(yaw - facing, OMNI_TURN);
    if (std::fabs(off) > kMaxBend) {
        yaw = facing + (off > 0.0f ? kMaxBend : -kMaxBend);
    }
    const float pitch = std::atan2(dz, std::fmax(flat, 1e-4f));
    if (s_trace) {
        char note[200];
        std::snprintf(note, sizeof note, " | aim %s %.1f from %s %.2f %.2f %.2f pitch %.0f bend %.0f%s", what, reach,
                      from, gx - hx, gy - hy, gz - hz, pitch * OMNI_DEG_PER_RAD,
                      std::remainder(yaw - facing, OMNI_TURN) * OMNI_DEG_PER_RAD, std::fabs(off) > kMaxBend ? " capped" : "");
        s_note += note;  // after the crosshair's own notes (crosshair_tick, this tick)
    }
    const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw);
    if (s_probe) {
        AimRecord r;
        r.tick = s_ticks;
        r.valid = true;
        r.hit = what;
        r.shot = true;
        r.from_kind = from;
        r.capped = std::fabs(off) > kMaxBend;
        for (int i = 0; i < 3; ++i) {
            r.cam_up[i] = view.up[i];
        }
        const float from_pos[3] = {gx, gy, gz};
        const float dir[3] = {cp * cy, cp * sy, sp};
        const float len = reach;
        for (int i = 0; i < 3; ++i) {
            r.aim_point[i] = target[i];
            r.from[i] = from_pos[i];
            r.to[i] = from_pos[i] + dir[i] * len;
        }
        s_aim_rec = r;
    }

    const bool cols = set_rows(facing, yaw, pitch, g1_marked(weapon, G1_MARK_AIM_FORWARD));
    s_launch = g1_launched_shot(weapon->item);
    s_launch_state_before = peek<std::int32_t>(hero_at(OMNI_HERO_STATE));
    s_launch_yaw = yaw;
    s_launch_pitch = pitch;
    s_launch_view = view;
    s_launch_level = false;
    s_launch_mods = s_view_on;
    s_launch_capped = std::fabs(off) > kMaxBend;
    for (int i = 0; i < 3; ++i) {
        s_launch_point[i] = target[i];
    }

    if (!s_aim_said && s_trace) {
        char line[160];
        std::snprintf(line, sizeof line, "lock camera aim: his axes as %s, pitch %.0f deg, gun class %#x",
                      cols ? "columns" : "rows", pitch * OMNI_DEG_PER_RAD, oclass);
        game::mod().info(line);
        s_aim_said = true;
    }
}

namespace {
// The launched shot's own camera (its pointer at `at`), turned as the shot was: there at once and at rest, so its view
// doesn't swing and tilt after the shot (weapons.h, k_g1_launched_shots).
void turn_shot_camera(openrac::gaddr at, float pitch, float yaw, float yaw_before) {
    const openrac::gaddr cam = game::valid(at) ? peek<std::uint32_t>(at) : 0;
    const openrac::gaddr vars = game::valid(cam) ? peek<std::uint32_t>(cam + OMNI_CAMERA_VARS) : 0;
    if (!game::valid(vars)) {
        return;
    }
    constexpr std::uint32_t kYaw = 0, kViewPitch = 4 * 3;  // (of the five)
    const double turned = std::remainder(static_cast<double>(peek<float>(cam + OMNI_ORBIT_YAW)) + yaw - yaw_before,
                                         6.283185307179586);
    poke<float>(cam + OMNI_ORBIT_YAW, static_cast<float>(turned));
    poke<float>(cam + OMNI_ORBIT_VIEW_PITCH, pitch);
    poke<float>(vars + OMNI_ORBIT_GOAL + kViewPitch, pitch);
    poke<float>(vars + OMNI_ORBIT_SPEED + kYaw, 0.0f);
    poke<float>(vars + OMNI_ORBIT_SPEED + kViewPitch, 0.0f);
    poke<float>(vars + OMNI_ORBIT_TURN + 4, pitch);
    poke<float>(vars + OMNI_ORBIT_TURN + 8, yaw);
}

// Whether the shot at `at` may go along the view instead of from the gun to the crosshair's point: the crosshair's line
// near by, clear between the two, and free for a while beyond it.
bool shot_line_free(const float at[3]) {
    constexpr float kNear = 2.5f, kBeyond = 3.0f;
    const openrac_camera& v = s_launch_view;
    if (!s_along_on || !s_launch_mods || s_launch_capped) {
        return false;
    }
    float ahead = 0.0f, point = 0.0f, off = 0.0f, on_line[3];
    for (int i = 0; i < 3; ++i) {
        ahead += (at[i] - v.eye[i]) * v.forward[i];
        point += (s_launch_point[i] - v.eye[i]) * v.forward[i];
    }
    for (int i = 0; i < 3; ++i) {
        on_line[i] = v.eye[i] + v.forward[i] * ahead;
        off += (at[i] - on_line[i]) * (at[i] - on_line[i]);
    }
    if (!(ahead > 0.5f) || !(point > ahead + kBeyond) || !(off < kNear * kNear)) {
        return false;
    }
    openrac_line_hit hit{};
    return !(game::mod().collision_line(at, on_line, hit, OPENRAC_LINE_LEVEL, -1) && hit.hit);
}

// The same for a level shot (outside the aim camera): from its place across the view, level the way the camera looks. In
// the way within 3 units: it leaves as vanilla's, the way he faces.
bool shot_way_free(const float at[3], float yaw) {
    constexpr float kNear = 2.5f, kBeyond = 3.0f;
    const openrac_camera& v = s_launch_view;
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float aside = -(at[0] - v.eye[0]) * sy + (at[1] - v.eye[1]) * cy;  // + to the view's left
    const float ahead = (at[0] - v.eye[0]) * cy + (at[1] - v.eye[1]) * sy;
    if (!(std::fabs(aside) < kNear) || !(ahead > 0.5f)) {
        return false;
    }
    const float from[3] = {at[0] + sy * aside, at[1] - cy * aside, at[2]};
    const float to[3] = {from[0] + cy * kBeyond, from[1] + sy * kBeyond, at[2]};
    openrac_line_hit hit{};
    return !(game::mod().collision_line(at, from, hit, OPENRAC_LINE_LEVEL, -1) && hit.hit)
           && !(game::mod().collision_line(from, to, hit, OPENRAC_LINE_LEVEL, -1) && hit.hit);
}

// A launched shot turned to the crosshair (k_g1_launched_shots): launched this tick (he has just entered its steering
// state) and his steered shot is of its class: its yaw and pitch (the up angle negated, as the game keeps it) become the
// crosshair aim's. The player steers it from there.
void turn_launched_shot() {
    const G1LaunchedShot* l = s_launch;
    s_launch = nullptr;
    s_shot_along = false;
    if (l == nullptr || s_launch_state_before == l->steer_state
        || peek<std::int32_t>(hero_at(OMNI_HERO_STATE)) != l->steer_state) {
        return;
    }
    const openrac::gaddr shot = peek<std::uint32_t>(hero_at(OMNI_HERO_STEERED_SHOT));
    if (!game::valid(shot) || peek<std::int16_t>(shot + OMNI_MOBY_OCLASS) != l->shot_class) {
        return;
    }
    const float at[3] = {peek<float>(shot + OMNI_MOBY_POS), peek<float>(shot + OMNI_MOBY_POS + 4),
                         peek<float>(shot + OMNI_MOBY_POS + 8)};
    if (s_launch_level) {
        s_launch_yaw = std::atan2(s_launch_view.forward[1], s_launch_view.forward[0]);
        s_launch_pitch = -peek<float>(shot + OMNI_MOBY_PITCH);  // (the game's own: level)
        s_shot_along = shot_way_free(at, s_launch_yaw);
        if (!s_shot_along) {
            if (s_trace) {
                game::mod().info("launched shot: something is in the camera's way, it leaves the way he faces");
            }
            return;
        }
    } else if (shot_line_free(at)) {
        s_shot_along = true;
        s_launch_yaw = std::atan2(s_launch_view.forward[1], s_launch_view.forward[0]);
        s_launch_pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, s_launch_view.forward[2])));
    }
    const float yaw_before = peek<float>(shot + OMNI_MOBY_ANGLES + 8);
    poke<float>(shot + OMNI_MOBY_PITCH, -s_launch_pitch);
    poke<float>(shot + OMNI_MOBY_ANGLES + 8, s_launch_yaw);
    turn_shot_camera(peek<std::uint32_t>(shot + OMNI_MOBY_DATA) + l->camera, -s_launch_pitch, s_launch_yaw, yaw_before);
    if (s_trace) {
        char line[128];
        std::snprintf(line, sizeof line, "launched shot %#x turned to the %s: yaw %.0f pitch %.0f", shot,
                      s_launch_level ? "camera's way, level" : s_shot_along ? "crosshair, along the view" : "crosshair", s_launch_yaw * OMNI_DEG_PER_RAD, s_launch_pitch * OMNI_DEG_PER_RAD);
        game::mod().info(line);
    }
}
}  // namespace

void set_shot_along_view(bool on) { s_along_on = on; }
bool shot_goes_along_view() { return s_shot_along; }
bool shot_goes_level() { return s_launch_level; }

void aim_end() {
    turn_launched_shot();
    s_targeting = false;
    s_marked = 0;
    if (s_dev_vars != 0) {
        devastator_keep_lock();
    }
    if (!s_aimed) {
        return;
    }
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 3; ++i) {
            poke<float>(hero_at(OMNI_HERO_BASIS) + 16u * r + 4u * i, s_saved_basis[4 * r + i]);
        }
    }
    // The game may have measured the ground again in the meantime: only our 0 is put back.
    if (peek<float>(hero_at(OMNI_HERO_GROUND_PITCH)) == 0.0f) {
        poke<float>(hero_at(OMNI_HERO_GROUND_PITCH), s_saved_ground);
    }
    if (s_forward_set) {
        for (int i = 0; i < 3; ++i) {
            poke<float>(hero_at(OMNI_HERO_FORWARD) + 4u * i, s_saved_forward[i]);
        }
        s_forward_set = false;
    }
    s_aimed = false;
}

// ---- The wrench throw (strafe + Square) under the passive camera ----
//
// rac1's aimed throw (launch_hero_wrench, the look state's) flies along gCameraLvl's yaw (+0x158)
// and its pitch (+0x154, negated, plus 0.122 rad), unless the wrench has a target of its own. For
// the throw's tick those two are set to point from the wrench in his hand at the shared aiming
// rule's point (crosshair_point, at the wrench's ~8 unit range; no lift), and put back after: in an
// empty room it turns round right on the crosshair, from any angle.
namespace {
openrac::gaddr s_fly_moby = 0;
float s_fly_from[3] = {0, 0, 0};
float s_fly_far = 0.0f;
int s_fly_ticks = 0;
bool s_fly_seen = false;

openrac::gaddr s_game_camera = 0;
bool s_throw_aimed = false;
float s_throw_saved[2] = {0, 0};
constexpr float kThrowLift = 0.12217305f;  // what the game adds to the pitch
}  // namespace

void set_game_camera(openrac::gaddr game_camera) {
    s_game_camera = game_camera;
}

void throw_aim_begin() {
    throw_aim_end();
    // Without the passive camera's view the game's own camera direction is used, as in first person.
    if (!s_view_on || s_game_camera == 0) {
        return;
    }

    // Where it leaves: the wrench in his hand, or his feet + 1.0 if the hand's place looks wrong.
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS) + 4);
    const float hz = peek<float>(hero_at(OMNI_HERO_POS) + 8);
    float from[3] = {hx, hy, hz + kGunHeight};
    const char* from_kind = "feet";
    const openrac::gaddr item = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (game::valid(item)) {
        const float x = peek<float>(item + OMNI_MOBY_POS), y = peek<float>(item + OMNI_MOBY_POS + 4);
        const float z = peek<float>(item + OMNI_MOBY_POS + 8);
        if ((x - hx) * (x - hx) + (y - hy) * (y - hy) + (z - hz) * (z - hz) < 9.0f) {
            from[0] = x, from[1] = y, from[2] = z;
            from_kind = "hand";
        }
    }

    // The shared rule at the wrench's range: what the crosshair is on within 8 units, else the
    // crosshair's line exactly 8 units out (in an empty room it turns round right on the crosshair).
    CrosshairPoint aim = crosshair_point(s_view, from, OMNI_AIM_DISTANCE_WRENCH);
    // ...and, as every weapon with a lock-on cone (1.2.670, owner: "it needs to follow the same logic"): at the enemy
    // the crosshair is red on (crosshair_enemy: the cone's nearest to the line), its aim point.
    const CrosshairEnemy locked = crosshair_enemy(g1_weapon_by_item(G1_ITEM_WRENCH), G1_ITEM_WRENCH);
    if (locked.moby != 0) {
        for (int i = 0; i < 3; ++i) {
            aim.point[i] = locked.point[i];
        }
        aim.hit = "the lock-on cone's enemy";
    }
    const float dir[3] = {aim.point[0] - from[0], aim.point[1] - from[1], aim.point[2] - from[2]};
    const float yaw = std::atan2(dir[1], dir[0]);
    const float pitch = std::atan2(dir[2], std::fmax(std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]), 1e-4f));

    // The game flies it at -(+0x154) plus its lift: the lift is cancelled, so it goes exactly there.
    s_throw_saved[0] = peek<float>(s_game_camera + OMNI_GAME_CAMERA_PITCH);
    s_throw_saved[1] = peek<float>(s_game_camera + OMNI_GAME_CAMERA_YAW);
    poke<float>(s_game_camera + OMNI_GAME_CAMERA_PITCH, kThrowLift - pitch);
    poke<float>(s_game_camera + OMNI_GAME_CAMERA_YAW, yaw);
    s_throw_aimed = true;

    s_fly_moby = game::valid(item) ? item : 0;
    for (int i = 0; i < 3; ++i) {
        s_fly_from[i] = from[i];
    }
    s_fly_far = 0.0f;
    s_fly_ticks = 0;
    s_fly_seen = false;

    if (s_trace) {
        char line[160];
        std::snprintf(line, sizeof line, "wrench aim: %s, %.1f units out, yaw %.0f, pitch %.0f, from %s", aim.hit,
                      std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]), yaw * OMNI_DEG_PER_RAD,
                      pitch * OMNI_DEG_PER_RAD, from_kind);
        game::mod().info(line);
    }
}

void throw_aim_facing() {
    throw_aim_end();
    if (s_game_camera == 0) {
        return;
    }
    const float facing = peek<float>(hero_at(OMNI_HERO_FACING));
    s_throw_saved[0] = peek<float>(s_game_camera + OMNI_GAME_CAMERA_PITCH);
    s_throw_saved[1] = peek<float>(s_game_camera + OMNI_GAME_CAMERA_YAW);
    poke<float>(s_game_camera + OMNI_GAME_CAMERA_PITCH, kThrowLift);  // pitch 0: level
    poke<float>(s_game_camera + OMNI_GAME_CAMERA_YAW, facing);
    s_throw_aimed = true;
    if (s_trace) {
        char line[96];
        std::snprintf(line, sizeof line, "wrench aim: along his facing, yaw %.0f", facing * OMNI_DEG_PER_RAD);
        game::mod().info(line);
    }
}

void throw_aim_end() {
    if (!s_throw_aimed) {
        return;
    }
    poke<float>(s_game_camera + OMNI_GAME_CAMERA_PITCH, s_throw_saved[0]);
    poke<float>(s_game_camera + OMNI_GAME_CAMERA_YAW, s_throw_saved[1]);
    s_throw_aimed = false;
}

// The throw's flight, for the trace: how far the wrench got from where it left his hand.

void throw_track() {
    if (s_fly_moby == 0 || !s_trace) {
        return;
    }
    const bool flying = peek<std::uint8_t>(s_fly_moby + OMNI_MOBY_STATE) == G1_WRENCH_FLYING;
    if (flying) {
        s_fly_seen = true;
        ++s_fly_ticks;
        float d2 = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float d = peek<float>(s_fly_moby + OMNI_MOBY_POS + 4u * i) - s_fly_from[i];
            d2 += d * d;
        }
        s_fly_far = std::fmax(s_fly_far, std::sqrt(d2));
    }
    if ((!flying && s_fly_seen) || s_fly_ticks > 600 || (!s_fly_seen && ++s_fly_ticks > 30)) {
        char line[120];
        std::snprintf(line, sizeof line, "wrench flew: %.1f units at most, %d ticks out and back%s", s_fly_far,
                      s_fly_ticks, s_fly_seen ? "" : " (never seen flying)");
        game::mod().info(line);
        s_fly_moby = 0;
    }
}

// ---- Target reticles hidden or off ----

namespace {
// Whether a green marker is queued: an entry placed in the world (a crosshair has no place) in a green marker's colour.
bool green_marker_queued() {
    if (!game::valid(s_queue)) {
        return false;
    }
    const int n = peek<std::int32_t>(s_queue + G1_RETICLE_COUNT);
    for (int i = 0; i < n && i < 4; ++i) {
        const openrac::gaddr e = s_queue + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(i);
        if (peek<std::int16_t>(e + G1_RETICLE_PLACED) != 0 && g1_green_marker(peek<std::uint32_t>(e + G1_RETICLE_COLOUR))) {
            return true;
        }
    }
    return false;
}
}  // namespace

void after_level_tick() {
    // The green marker rule: shown only with the reticles shown (hidden, below, they never reach the screen).
    s_green_marker = s_reticles == Reticles::Shown && green_marker_queued();
    if (s_reticles == Reticles::Shown || !game::valid(s_queue)) {
        return;
    }

    // The green target markers leave the queue; the rest keep their order.
    const int n = peek<std::int32_t>(s_queue + G1_RETICLE_COUNT);
    if (n > 0 && n <= 4) {
        int kept = 0;
        for (int i = 0; i < n; ++i) {
            const openrac::gaddr e = s_queue + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(i);
            const std::uint32_t colour = peek<std::uint32_t>(e + G1_RETICLE_COLOUR);
            const std::int32_t kind = peek<std::int32_t>(e + G1_RETICLE_PICTURE);
            const bool placed = peek<std::int16_t>(e + G1_RETICLE_PLACED) != 0;
            const bool marker = placed && colour == G1_COLOUR_MARKER_GREEN
                                && (kind == G1_RETICLE_BLASTER || kind == G1_RETICLE_RYNO || kind == G1_RETICLE_DEVASTATOR);
            if (marker) {
                continue;
            }
            if (kept != i) {
                const openrac::gaddr to = s_queue + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(kept);
                for (std::uint32_t w = 0; w < G1_RETICLE_ENTRY; w += 4) {
                    poke<std::uint32_t>(to + w, peek<std::uint32_t>(e + w));
                }
            }
            ++kept;
        }
        if (kept != n) {
            poke<std::int32_t>(s_queue + G1_RETICLE_COUNT, kept);
        }
    }

    // Off: the Devastator's missiles (G1_CLASS_DEVASTATOR_MISSILE) fly on without a target (pvars +0x18).
    if (s_reticles == Reticles::Off) {
        game::each_live_moby([&](openrac::gaddr o) {
            if (peek<std::int16_t>(o + OMNI_MOBY_OCLASS) != G1_CLASS_DEVASTATOR_MISSILE) {
                return true;
            }
            const openrac::gaddr pv = peek<std::uint32_t>(o + OMNI_MOBY_DATA);
            if (game::valid(pv) && peek<std::uint32_t>(pv + G1_DEVASTATOR_MISSILE_TARGET) != 0) {
                poke<std::uint32_t>(pv + G1_DEVASTATOR_MISSILE_TARGET, 0);
            }
            return true;
        });
    }
}

}  // namespace omni_controls::rac1::lock_cam
