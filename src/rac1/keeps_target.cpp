// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: a fired shot keeps its target (keeps_target.h).
#include "rac1/keeps_target.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

#include "openrac/games/rac1.hpp"
#include "rac1/connect.h"
#include "rac1/crosshair.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"
#include "rac1/world_markers.h"

namespace omni_controls::rac1::keeps_target {

namespace {

namespace hp = ::openrac::rac1;
using game::gaddr;
using game::peek;
using game::poke;
using game::valid;

openrac::Mod* s_mod = nullptr;
bool s_on = false;
bool s_hooked = false;  // the shots' hook taken (at the start, whatever the setting: connect.h)
bool s_trace = false;
bool s_through = false;  // flying through other enemies (the disc's coll_result known)

// The mod's own shots (projectile.h) flying at a target, as their modules report them (note_own_shot): gathered during
// a tick, and kept from its end (after_level_tick) until the next tick's end: drawn red, and asked by flown_at.
struct OwnShot {
    int item = 0;
    gaddr target = 0;
};
constexpr int kOwnShots = 16;
OwnShot s_own_next[kOwnShots];
int s_own_next_count = 0;
OwnShot s_own[kOwnShots];
int s_own_count = 0;

// A shot fired with a marked enemy, while it flies.
struct Shot {
    gaddr shot = 0;
    gaddr target = 0;
    const G1KeptShot* kind = nullptr;
    int number = 0;          // counted from load, for the trace
    std::int32_t life = 0;   // its ticks left at its last update
    std::uint32_t seen = 0;  // the level tick of its last update (s_tick)
};
constexpr int kShots = 16;
Shot s_shots[kShots];
int s_numbered = 0;
std::uint32_t s_tick = 1;  // level ticks, one more after each (after_level_tick)

// This tick, around the item update.
const G1KeptShot* s_kind = nullptr;  // the weapon in hand's line, while the rule is in force
gaddr s_marked = 0;                  // its green marker's enemy this tick (0: none)
gaddr s_gun_vars = 0;                // the gun's variables...
bool s_ready = false;                // ...and whether it could fire before the update
// Fired: the shots' first updates (the next tick's) take this enemy up as their target.
const G1KeptShot* s_pending_kind = nullptr;
gaddr s_pending = 0;
gaddr s_pending_pick = 0;  // the gun's own pick after firing (the trace)
int s_pending_ticks = 0;
constexpr int kHidden = 512;
gaddr s_hidden[kHidden];             // the enemies whose aim-target flag is hidden from its own pick
int s_hidden_count = 0;

std::int16_t class_of(gaddr o) {
    return peek<std::int16_t>(o + OMNI_MOBY_OCLASS);
}

// An enemy by its class's kind, alive or not (a falling body still catches a shot).
bool enemy_kind(gaddr o) {
    const gaddr cls = peek<std::uint32_t>(o + OMNI_MOBY_CLASS);
    return valid(cls) && peek<std::int16_t>(cls + OMNI_CLASS_KIND) == G1_CLASS_KIND_ENEMY;
}

// Its target still counts as its weapon's (lock_cam::live_target: a live enemy, or a crate or button for a weapon
// that targets anything).
bool target_live(const Shot& s) {
    return s.kind != nullptr && lock_cam::live_target(g1_weapon_by_item(s.kind->item), s.target);
}

// A firing waits for its shots' first update (s_pending) at a target that still counts.
bool pending_live() {
    return s_pending != 0 && s_pending_kind != nullptr
           && lock_cam::live_target(g1_weapon_by_item(s_pending_kind->item), s_pending);
}

// Still flying: its own update ran this level tick (a shot needn't be in the live list), still its class.
bool flying(const Shot& s) {
    return s.kind != nullptr && s.seen == s_tick && valid(s.shot) && class_of(s.shot) == s.kind->shot_class
           && peek<std::uint8_t>(s.shot + OMNI_MOBY_STATE) < 0xFD;
}

Shot* find(gaddr shot) {
    for (Shot& s : s_shots) {
        if (s.shot == shot && s.kind != nullptr) {
            return &s;
        }
    }
    return nullptr;
}

gaddr vars_of(gaddr o) {
    const gaddr v = peek<std::uint32_t>(o + OMNI_MOBY_DATA);
    return valid(v) ? v : 0;
}

float distance(gaddr a, gaddr b) {
    float p[3];
    float q[3];
    game::peek3(a + OMNI_MOBY_POS, p);
    game::peek3(b + OMNI_MOBY_POS, q);
    const float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

template <class Original>
void on_shot(Original& original, std::uint32_t o) {
    Shot* s = valid(o) ? find(o) : nullptr;
    if (s != nullptr) {
        const gaddr v = vars_of(o);
        if (class_of(o) != s->kind->shot_class || v == 0 || peek<std::int32_t>(v + s->kind->life) > s->life) {
            *s = Shot{};  // the slot was reused: something else, or a new shot (its life grew)
            s = nullptr;
        }
    }
    if (s == nullptr && s_pending != 0 && valid(o) && class_of(o) == s_pending_kind->shot_class) {
        // Its first update since it was fired at the marked enemy: taken up (a free place, or one whose shot ended:
        // not updated last tick or this one).
        for (int i = 0; s == nullptr && i < kShots; ++i) {
            if (s_shots[i].kind == nullptr || s_shots[i].seen + 1 < s_tick) {
                s = &s_shots[i];
            }
        }
        if (s != nullptr) {
            *s = Shot{o, s_pending, s_pending_kind, ++s_numbered};
            const gaddr v = vars_of(o);
            s->life = v != 0 ? peek<std::int32_t>(v + s->kind->life) : 0;
            if (s_trace) {
                const gaddr vars = vars_of(o);
                const gaddr own = vars != 0 ? peek<std::uint32_t>(vars + s->kind->target) : 0;
                char line[200];
                std::snprintf(line, sizeof line,
                              "kept shot %d: taken up, target class %#x; it was going at %s; the gun's own pick %s",
                              s->number, static_cast<unsigned>(class_of(s->target)),
                              own == s->target ? "it" : own == 0 ? "nothing" : "ANOTHER",
                              s_pending_pick == s->target ? "the same" : s_pending_pick == 0 ? "none" : "ANOTHER");
                s_mod->info(line);
            }
        }
    }
    if (s == nullptr) {
        original(o);
        return;
    }
    const gaddr vars = vars_of(o);
    const bool alive = target_live(*s);
    const gaddr block = s_through ? game::level_at(game::disc().coll_result) : 0;
    std::int32_t query = -1;
    int marked = 0;
    if (alive && vars != 0) {
        poke<std::uint32_t>(vars + s->kind->target, s->target);
        query = block != 0 ? peek<std::int32_t>(block + OMNI_COLL_QUERY) : -1;
        if (query >= 0 && query < 0x7FFFFFFE) {
            // Its contact test is the next query: every other enemy is already tested by it, so it isn't hit.
            game::each_live_moby([&](gaddr e) {
                if (e != o && passes(s->target, e)) {
                    poke<std::uint32_t>(e + OMNI_MOBY_QUERY_MARK, static_cast<std::uint32_t>(query + 1));
                    ++marked;
                }
                return true;
            });
        }
    }
    original(o);
    s->seen = s_tick;
    if (vars != 0) {
        s->life = peek<std::int32_t>(vars + s->kind->life);
    }
    const int hit = peek<std::uint8_t>(o + G1_SHOT_HIT);
    if (s_trace) {
        char line[200];
        const int queries = query >= 0 ? peek<std::int32_t>(block + OMNI_COLL_QUERY) - query : -1;
        std::snprintf(line, sizeof line,
                      "kept shot %d: target class %#x, %s, %.1f away; %d other enemies passed through, %d queries",
                      s->number, static_cast<unsigned>(class_of(s->target)), alive ? "alive" : "dead",
                      distance(o, s->target), marked, queries);
        s_mod->info(line);
        if (hit != 0) {
            const gaddr what = hit == 2 && block != 0 ? peek<std::uint32_t>(block + OMNI_COLL_HIT_MOBY) : 0;
            const char* who = hit != 2         ? "the level"
                              : what == 0       ? "an object (not known)"
                              : what == s->target ? "its target"
                              : enemy_kind(what) ? "ANOTHER ENEMY"
                                                 : "an object";
            std::snprintf(line, sizeof line, "kept shot %d: hit %s (class %#x)", s->number, who,
                          what != 0 && valid(what) ? static_cast<unsigned>(class_of(what)) : 0u);
            s_mod->info(line);
        }
    }
    if (!alive || hit != 0) {
        *s = Shot{};  // its target died, or it went off: nothing more to keep
    }
}

}  // namespace

bool load(openrac::Mod& mod, bool on, bool trace, std::string& why) {
    s_mod = &mod;
    s_trace = trace;
    if (connect::first()) {
        s_on = false;
        s_hooked = false;
        for (Shot& s : s_shots) {
            s = Shot{};
        }
        s_numbered = 0;
        try {
            // One hook a shot class on the table (a hook point's type is the code's). Taken whatever the setting
            // (connect.h): with no shot kept, it is the game's own update.
            mod.hook<hp::Moby_GoldDevastatorMissile_Update>([](auto original, std::uint32_t o) { on_shot(original, o); });
            s_hooked = true;
        } catch (const openrac::Error& e) {
            if (on) {
                why += std::string(" Devastator keeps its target: unavailable (") + e.what() + ").";
            }
            return false;
        }
    }
    // (Switched off while playing, the shots it keeps fly on to their targets: their own update still asks.)
    s_on = on && s_hooked;
    if (!s_on) {
        s_pending = 0;
        return false;
    }
    s_through = game::disc().coll_result != 0;
    if (!s_through) {
        why += " Devastator keeps its target: its missiles still hit other enemies in the way (not known on this disc).";
    }
    const bool red = world_markers::drawable(G1_RETICLE_DEVASTATOR);
    if (!red) {
        why += " Devastator keeps its target: no red marker (no Devastator reticle in the texture pack, or no overlay).";
    }
    if (trace) {
        mod.info(std::string("Devastator keeps its target: on") + (s_through ? ", through other enemies" : "")
                 + (red ? ", red marker" : ""));
    }
    return true;
}

void before_items() {
    s_kind = nullptr;
    s_marked = 0;
    s_gun_vars = 0;
    s_ready = false;
    s_hidden_count = 0;
    if (!s_on) {
        return;
    }
    const G1KeptShot* k = g1_kept_shot(peek<std::int32_t>(game::hero_at(OMNI_HERO_ITEM_ID)));
    const gaddr gun = peek<std::uint32_t>(game::hero_at(OMNI_HERO_ITEM_MOBY));
    if (k == nullptr || !lock_cam::homing_rule_on(k->item) || !valid(gun) || vars_of(gun) == 0) {
        return;
    }
    s_kind = k;
    s_marked = lock_cam::marked_enemy();
    s_gun_vars = vars_of(gun);
    s_ready = peek<std::int32_t>(s_gun_vars + k->gun_ready) == 0;
    if (!k->hides_others || !s_ready) {
        return;
    }
    // Its own pick sees only the marked enemy (none: it finds nothing and the shot flies where it aims).
    game::each_live_moby([&](gaddr o) {
        if (o != s_marked && s_hidden_count < kHidden && enemy_kind(o)) {
            const std::uint16_t flags = peek<std::uint16_t>(o + OMNI_MOBY_FLAGS);
            if ((flags & G1_MOBY_FLAG_AIM_TARGET) != 0) {
                poke<std::uint16_t>(o + OMNI_MOBY_FLAGS, static_cast<std::uint16_t>(flags & ~G1_MOBY_FLAG_AIM_TARGET));
                s_hidden[s_hidden_count++] = o;
            }
        }
        return true;
    });
}

void after_items() {
    // Put the flags back (unless the game set them again itself).
    for (int i = 0; i < s_hidden_count; ++i) {
        const gaddr o = s_hidden[i];
        const std::uint16_t flags = peek<std::uint16_t>(o + OMNI_MOBY_FLAGS);
        if ((flags & G1_MOBY_FLAG_AIM_TARGET) == 0) {
            poke<std::uint16_t>(o + OMNI_MOBY_FLAGS, static_cast<std::uint16_t>(flags | G1_MOBY_FLAG_AIM_TARGET));
        }
    }
    const int hidden = s_hidden_count;
    s_hidden_count = 0;
    if (s_kind == nullptr || !s_ready || peek<std::int32_t>(s_gun_vars + s_kind->gun_ready) == 0) {
        return;
    }
    // It fired: its shots (in the live list from the next tick) take up the marked enemy at their first update.
    s_pending_kind = s_kind;
    s_pending = s_marked;
    s_pending_pick = peek<std::uint32_t>(s_gun_vars + s_kind->gun_pick);
    s_pending_ticks = 2;
    if (s_trace) {
        char line[200];
        std::snprintf(line, sizeof line, "kept shot: fired at %s (class %#x); the gun's own pick %s; %d other enemies hidden "
                      "from it",
                      s_marked != 0 ? "the marked enemy" : "no marked enemy",
                      s_marked != 0 ? static_cast<unsigned>(class_of(s_marked)) : 0u,
                      s_pending_pick == s_marked ? "the same" : s_pending_pick == 0 ? "none" : "ANOTHER", hidden);
        s_mod->info(line);
    }
}

void after_level_tick() {
    // The enemies to mark red: each once, alive, a shot fired at it still flying or just fired (its shot not taken up
    // yet: red from the moment of firing, owner 1.2.516). Red even while it is the lock again (a red reticle is still
    // fired at, lock_cam::weapon_marker): it is never green while a shot flies at it. Each in its own weapon's look.
    OwnShot red[kShots + 1 + kOwnShots] = {};
    int n = 0;
    auto add_red = [&](int item, gaddr target) {
        for (int i = 0; i < n; ++i) {
            if (red[i].target == target) {
                return;
            }
        }
        red[n++] = OwnShot{item, target};
    };
    if (s_on) {
        // A firing's shots have had their first update by the end of the next tick.
        if (s_pending_ticks > 0 && --s_pending_ticks == 0) {
            s_pending = 0;
        }
        if (pending_live()) {
            add_red(s_pending_kind->item, s_pending);
        }
        for (Shot& s : s_shots) {
            if (s.kind == nullptr) {
                continue;
            }
            if (!flying(s) || !target_live(s)) {
                s = Shot{};
                continue;
            }
            add_red(s.kind->item, s.target);
        }
        s_marked = 0;  // until the next item update
        ++s_tick;      // the shots updated in the next tick are flying then
    }
    // The mod's own shots this tick: kept until the next tick's end.
    s_own_count = 0;
    for (int i = 0; i < s_own_next_count; ++i) {
        const OwnShot& o = s_own_next[i];
        if (lock_cam::live_target(g1_weapon_by_item(o.item), o.target)) {
            s_own[s_own_count++] = o;
            add_red(o.item, o.target);
        }
    }
    s_own_next_count = 0;
    // As the weapon's green marker (lock_cam::weapon_marker): its picture and size, turning as it does, red.
    openrac_camera view{};
    const bool have_view = n > 0 && lock_cam::crosshair_view(view);
    for (int i = 0; i < n; ++i) {
        const G1Weapon* w = g1_weapon_by_item(red[i].item);
        if (!world_markers::drawable(crosshair::picture(w))) {
            continue;
        }
        const G1MarkerLook& look = g1_marker_look(w);
        world_markers::Marker m{};
        game::peek3(red[i].target + OMNI_MOBY_POS, m.point);
        m.scale = look.size;
        if (look.by_distance && have_view) {
            const float dx = m.point[0] - view.eye[0], dy = m.point[1] - view.eye[1], dz = m.point[2] - view.eye[2];
            const float d = std::sqrt(dx * dx + dy * dy + dz * dz) / G1_MARKER_SHRINK_DISTANCE;
            m.scale = std::fabs(G1_MARKER_SIZE - d * G1_MARKER_SHRINK);
        }
        if (look.at_aim_height) {
            m.point[2] += lock_cam::aim_height(red[i].target);
        }
        m.colour = G1_COLOUR_RED;
        m.picture = crosshair::picture(w);
        m.angle = g1_marked(w, G1_MARK_SPINS) ? lock_cam::lock_spin() : 0.0f;
        world_markers::add(m);
    }
}

void note_own_shot(int item, gaddr target) {
    if (target != 0 && s_own_next_count < kOwnShots) {
        s_own_next[s_own_next_count++] = OwnShot{item, target};
    }
}

bool passes(gaddr target, gaddr o) {
    return o != 0 && o != target && valid(o) && enemy_kind(o);
}

bool busy() {
    if (s_pending != 0) {
        return true;
    }
    for (const Shot& s : s_shots) {
        if (flying(s)) {
            return true;
        }
    }
    return false;
}

bool flown_at(gaddr enemy) {
    if (enemy == 0) {
        return false;
    }
    for (int i = 0; i < s_own_count; ++i) {
        if (s_own[i].target == enemy) {
            return true;  // a shot of the mod's own (its module checks it is live each tick)
        }
    }
    if (!s_on) {
        return false;
    }
    if (enemy == s_pending && pending_live()) {
        return true;  // just fired at: its shot isn't taken up yet
    }
    for (const Shot& s : s_shots) {
        if (s.target == enemy && flying(s) && target_live(s)) {
            return true;
        }
    }
    return false;
}

void trace_mark() {
    if (!s_on) {
        return;
    }
    int n = 0;
    for (const Shot& s : s_shots) {
        if (s.kind == nullptr) {
            continue;
        }
        ++n;
        char line[160];
        std::snprintf(line, sizeof line, "mark: kept shot %d: target class %#x, %s, %.1f away", s.number,
                      static_cast<unsigned>(class_of(s.target)), target_live(s) ? "alive" : "dead",
                      distance(s.shot, s.target));
        s_mod->info(line);
    }
    if (n == 0) {
        s_mod->info("mark: no kept shots flying");
    }
}

}  // namespace omni_controls::rac1::keeps_target
