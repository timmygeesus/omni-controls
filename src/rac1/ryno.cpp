// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "R.Y.N.O. fires only at what you see" (ryno.h).
#include "rac1/ryno.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "openrac/games/rac1.hpp"

#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/lock_cam.h"
#include "rac1/menu_sound.h"
#include "rac1/move/angles.h"
#include "rac1/world_markers.h"

namespace omni_controls::rac1::ryno {

namespace {
namespace hp = ::openrac::rac1;
using namespace game;

bool s_trace = false;
bool s_hooked = false;  // the pick's hook taken (at the start, whatever the settings: connect.h)
bool s_on = false;      // "R.Y.N.O. fires only at what you see" on now
bool s_none = false;    // Target reticles Off: its pick finds nothing

// For the trace: one missile's target, how far from `from` and how far round from the view (the pick's angles at `aim`:
// pitch +4, yaw +8).
void say(int missile, const char* whose, gaddr from, gaddr aim, gaddr o) {
    char line[160];
    if (!valid(o)) {
        std::snprintf(line, sizeof line, "R.Y.N.O. missile %d, %s: none", missile, whose);
        mod().info(line);
        return;
    }
    float f[3];
    float p[3];
    peek3(from, f);
    peek3(o + OMNI_MOBY_POS, p);
    const float dx = p[0] - f[0], dy = p[1] - f[1], dz = p[2] - f[2];
    const float off = omni_angle_gap(std::atan2(dy, dx), peek<float>(aim + 8)) * 57.29578f;
    std::snprintf(line, sizeof line, "R.Y.N.O. missile %d, %s: class %#x, %.1f away, %.0f deg round from the view, %s",
                  missile, whose, static_cast<unsigned>(peek<std::uint16_t>(o + OMNI_MOBY_OCLASS)),
                  std::sqrt(dx * dx + dy * dy + dz * dz), off, peek<std::uint8_t>(o + OMNI_MOBY_DRAWN) != 0 ? "on screen" : "off screen");
    mod().info(line);
}

// "R.Y.N.O. marks every target": the targets a salvo fired now would go at (the first the aim target), listed by the
// aim pick each tick it runs (s_fresh), drawn after the level's tick.
bool s_marks = false;
bool s_hold = false;  // "R.Y.N.O. locks on when you fire" (ryno_marks_while_firing)
gaddr s_list[G1_RYNO_SALVO_SIZE] = {};
int s_count = 0;
bool s_fresh = false;
// "R.Y.N.O. marker beep" (ryno_marker_beep): the menus' cursor beep when an enemy gets a green marker it didn't have
// last tick; s_green the enemies with one last tick.
bool s_beep = false;
gaddr s_green[G1_RYNO_SALVO_SIZE] = {};
int s_green_count = 0;

// "R.Y.N.O. locks on round the crosshair" (ryno_line_of_sight, owner 1.2.473): its targets are the lock-on cone's
// (lock_cam::cone_enemies, the shared rule: its cone in its weapon line), nearest the crosshair's line first, in
// place of the game's pick (which takes any enemy the game draws: well past the screen's sides, behind walls).
// s_cone_list / s_cone_off: this tick's, made by the aim pick.
bool s_cone = false;
gaddr s_cone_list[G1_RYNO_SALVO_SIZE] = {};
float s_cone_off[G1_RYNO_SALVO_SIZE] = {};
int s_cone_count = 0;

void make_cone_list() {
    s_cone_count = lock_cam::cone_enemies(G1_ITEM_RYNO, s_cone_list, G1_RYNO_SALVO_SIZE, s_cone_off);
}

// For the trace: the aim target, each time it changes.
gaddr s_traced_aim = 0;
void say_aim(gaddr o) {
    if (o == s_traced_aim) {
        return;
    }
    s_traced_aim = o;
    char line[200];
    if (!valid(o)) {
        std::snprintf(line, sizeof line, "R.Y.N.O. aim target: none");
    } else {
        std::snprintf(line, sizeof line, "R.Y.N.O. aim target: class %#x, %.0f deg off the crosshair (%d in the cone)",
                      static_cast<unsigned>(peek<std::uint16_t>(o + OMNI_MOBY_OCLASS)),
                      s_cone && s_cone_count > 0 ? s_cone_off[0] * 57.29578f : -1.0f, s_cone ? s_cone_count : -1);
    }
    mod().info(line);
}
// The salvo's targets as its later missiles would pick them now: `first` (the aim target), then the game's own pick
// asked again with the aim target's arguments, each target listed so far kept out as the later missiles' picks keep
// the salvo's own out (shown as not drawn for these calls, then put back).
template <class Original>
void list_targets(Original& original, gaddr from, gaddr aim, gaddr first, float max_yaw, float max_pitch, float reach) {
    s_count = 0;
    if (!valid(first)) {
        return;
    }
    std::uint8_t drawn[G1_RYNO_SALVO_SIZE] = {};
    drawn[0] = peek<std::uint8_t>(first + OMNI_MOBY_DRAWN);
    poke<std::uint8_t>(first + OMNI_MOBY_DRAWN, 0);
    s_list[s_count++] = first;
    while (s_count < G1_RYNO_SALVO_SIZE) {
        const gaddr o = original(from, aim, 0, max_yaw, max_pitch, reach);
        bool listed = !valid(o);
        for (int i = 0; i < s_count && !listed; ++i) {
            listed = s_list[i] == o;
        }
        if (listed) {
            break;
        }
        drawn[s_count] = peek<std::uint8_t>(o + OMNI_MOBY_DRAWN);
        poke<std::uint8_t>(o + OMNI_MOBY_DRAWN, 0);
        s_list[s_count++] = o;
    }
    for (int i = s_count - 1; i >= 0; --i) {
        poke<std::uint8_t>(s_list[i] + OMNI_MOBY_DRAWN, drawn[i]);
    }
}

// The pick. With no list (skip 0) it is the aim target's, the game's own (and, with the marks on, the list of what a
// salvo would hit). With the salvo's list it is a later missile's: asked the aim target's way instead (no list, the
// aim target's angles and reach), the salvo's own targets kept out by showing them as not drawn for this one call
// (with no list the pick takes only drawn ones), then put back.
template <class Original>
std::uint32_t pick(Original& original, gaddr from, gaddr aim, gaddr skip, float max_yaw, float max_pitch, float reach) {
    if (skip == 0 || !valid(skip)) {
        std::uint32_t o = 0;
        if (skip == 0 && s_cone) {
            // The cone's: the aim target its first, the marks its whole list.
            make_cone_list();
            o = s_cone_count > 0 ? s_cone_list[0] : 0;
            if (s_marks) {
                s_count = s_cone_count;
                std::copy(s_cone_list, s_cone_list + s_cone_count, s_list);
                s_fresh = true;
            }
        } else {
            o = original(from, aim, skip, max_yaw, max_pitch, reach);
            if (s_marks && skip == 0) {
                list_targets(original, from, aim, o, max_yaw, max_pitch, reach);
                s_fresh = true;
            }
        }
        if (s_trace && skip == 0) {
            say_aim(o);
        }
        return o;
    }
    // The list sits in the R.Y.N.O.'s variables, after its shot count; the first `shots` are the ones fired at. After
    // the last shot the game picks once more, for no missile: not logged.
    const int shots = std::min<int>(peek<std::uint8_t>(skip - G1_RYNO_SALVO_LIST + G1_RYNO_SHOTS), G1_RYNO_SALVO_SIZE);
    if (s_hold) {
        // "Locks on when you fire": the next marked enemy (the list the aim pick made before firing, s_list, which no
        // pick changes while it fires) not yet fired at and still alive; none left, 0: the game then sends the
        // missile at one already fired at (its own fallback, 0x2CE2B0), so no new enemy is ever taken.
        std::uint32_t o = 0;
        for (int i = 0; i < s_count && o == 0; ++i) {
            bool fired = false;
            for (int j = 0; j < shots && !fired; ++j) {
                fired = peek<std::uint32_t>(skip + 4u * static_cast<std::uint32_t>(j)) == s_list[i];
            }
            if (!fired && lock_cam::live_enemy(s_list[i])) {
                o = s_list[i];
            }
        }
        if (s_trace && shots < G1_RYNO_SALVO_SIZE) {
            say(shots + 1, "locked", from, aim, o);
        }
        return o;
    }
    gaddr had[G1_RYNO_SALVO_SIZE] = {};
    std::uint8_t drawn[G1_RYNO_SALVO_SIZE] = {};
    for (int i = 0; i < G1_RYNO_SALVO_SIZE; ++i) {
        had[i] = peek<std::uint32_t>(skip + 4u * static_cast<std::uint32_t>(i));
        if (!s_cone && valid(had[i])) {
            drawn[i] = peek<std::uint8_t>(had[i] + OMNI_MOBY_DRAWN);
            poke<std::uint8_t>(had[i] + OMNI_MOBY_DRAWN, 0);
        }
    }
    std::uint32_t o = 0;
    if (s_cone) {
        // The cone's, as it is now: its first one the salvo hasn't fired at (none: 0, the game's own fallback).
        make_cone_list();
        for (int i = 0; i < s_cone_count && o == 0; ++i) {
            bool fired = false;
            for (int j = 0; j < G1_RYNO_SALVO_SIZE && !fired; ++j) {
                fired = had[j] == s_cone_list[i];
            }
            o = fired ? 0 : s_cone_list[i];
        }
    } else {
        o = original(from, aim, 0, G1_RYNO_AIM_ANGLE, G1_RYNO_AIM_ANGLE, G1_RYNO_AIM_REACH);
    }
    for (int i = G1_RYNO_SALVO_SIZE - 1; i >= 0; --i) {  // backwards: one listed twice gets its first value back
        if (!s_cone && valid(had[i])) {
            poke<std::uint8_t>(had[i] + OMNI_MOBY_DRAWN, drawn[i]);
        }
    }
    if (s_trace && shots < G1_RYNO_SALVO_SIZE) {
        if (shots == 1) {
            say(1, "the green marker's", from, aim, had[0]);
        }
        say(shots + 1, "ours", from, aim, o);
        say(shots + 1, "the game's own would be", from, aim, original(from, aim, skip, max_yaw, max_pitch, reach));
    }
    return o;
}
}  // namespace

bool load(openrac::Mod& mod, bool on, bool none, bool trace, bool marks, bool hold, bool beep, bool sight,
          std::string& why) {
    s_trace = trace;
    s_none = none;
    if (connect::first()) {
        s_hooked = false;
        try {
            // Taken whatever the settings (connect.h): off, the game's own pick; Target reticles Off, none.
            mod.hook<hp::Weapon_Ryno_PickTarget>([](auto original, std::uint32_t from, std::uint32_t aim,
                                                    std::uint32_t skip, float max_yaw, float max_pitch,
                                                    float reach) -> std::uint32_t {
                if (s_none) {
                    return 0;  // Target reticles Off: the R.Y.N.O. finds nothing, so its missiles go along the aim
                }
                if (!s_on) {
                    return original(from, aim, skip, max_yaw, max_pitch, reach);
                }
                return pick(original, from, aim, skip, max_yaw, max_pitch, reach);
            });
            s_hooked = true;
        } catch (const openrac::Error& e) {
            why = std::string(" R.Y.N.O. fires only at what you see: unavailable (") + e.what() + ").";
        }
    }
    const bool was_on = s_on;
    s_on = on && !none && s_hooked;
    s_marks = false;
    s_beep = false;
    if (!s_on) {
        s_count = 0;
        return false;
    }
    s_cone = sight && mod.has_collision_line();
    if (sight && !s_cone) {
        why += " R.Y.N.O. locks on round the crosshair: off (this OpenRAC has no line test).";
    } else if (trace) {
        mod.info(s_cone ? "R.Y.N.O. locks on round the crosshair: on" : "R.Y.N.O. locks on round the crosshair: off");
    }
    s_hold = hold;
    if (!was_on) {
        s_cone_count = 0;
        s_traced_aim = 0;
        s_count = 0;
        s_fresh = false;
        s_green_count = 0;
    }
    if (beep) {
        std::string missing;
        s_beep = menu_sound::load(mod, trace, missing);
        if (!s_beep) {
            why += " R.Y.N.O. marker beep: off" + missing + ".";
        } else if (trace) {
            mod.info("R.Y.N.O. marker beep: on");
        }
    }
    if (marks) {
        s_marks = world_markers::drawable(G1_RETICLE_RYNO);
        if (!s_marks) {
            why += " R.Y.N.O. marks every target: off (no R.Y.N.O. reticle in the texture pack).";
        }
    }
    return true;
}

void trace_mark() {
    openrac_camera view{};
    const bool cam = mod().camera_view(view);
    char line[260];
    std::snprintf(line, sizeof line, "mark: R.Y.N.O. list of %d (aim target first)%s", s_count,
                  cam ? "" : ", no camera view");
    mod().info(line);
    gaddr cone[G1_RYNO_SALVO_SIZE] = {};
    const int now = s_cone ? lock_cam::cone_enemies(G1_ITEM_RYNO, cone, G1_RYNO_SALVO_SIZE) : 0;
    for (int i = 0; i < s_count; ++i) {
        const gaddr o = s_list[i];
        if (!valid(o)) {
            continue;
        }
        float p[3];
        peek3(o + OMNI_MOBY_POS, p);
        p[2] += lock_cam::aim_height(o);
        // Round from the view's middle: across (+ right) and up, in degrees.
        float across = 0.0f;
        float up = 0.0f;
        if (cam) {
            const float dx = p[0] - view.eye[0], dy = p[1] - view.eye[1], dz = p[2] - view.eye[2];
            const float f = std::atan2(view.forward[1], view.forward[0]);
            across = -omni_angle_gap(std::atan2(dy, dx), f) * 57.29578f;
            const float flat = std::sqrt(view.forward[0] * view.forward[0] + view.forward[1] * view.forward[1]);
            up = (std::atan2(dz, std::sqrt(dx * dx + dy * dy)) - std::atan2(view.forward[2], flat)) * 57.29578f;
        }
        bool in_cone = false;
        for (int j = 0; j < now && !in_cone; ++j) {
            in_cone = cone[j] == o;
        }
        const float dx = p[0] - view.eye[0], dy = p[1] - view.eye[1], dz = p[2] - view.eye[2];
        std::snprintf(line, sizeof line,
                      "mark: R.Y.N.O. %d: class %#x at %.1f %.1f %.1f, %.1f from the camera, %.0f deg across %.0f deg up, "
                      "%s, game says %s, %s",
                      i + 1, static_cast<unsigned>(peek<std::uint16_t>(o + OMNI_MOBY_OCLASS)), p[0], p[1], p[2],
                      std::sqrt(dx * dx + dy * dy + dz * dz), across, up,
                      s_cone ? (in_cone ? "in the cone now" : "OUT OF THE CONE now") : "cone off",
                      peek<std::uint8_t>(o + OMNI_MOBY_DRAWN) != 0 ? "drawn" : "not drawn",
                      lock_cam::live_enemy(o) ? "alive" : "dead");
        mod().info(line);
    }
}

void after_level_tick() {
    if (!s_marks) {
        return;
    }
    // The enemies to mark this tick, each once.
    gaddr marked[3 * G1_RYNO_SALVO_SIZE] = {};
    int n = 0;
    auto mark = [&](gaddr o) {
        if (!valid(o) || n >= 3 * G1_RYNO_SALVO_SIZE) {
            return;
        }
        for (int i = 0; i < n; ++i) {
            if (marked[i] == o) {
                return;
            }
        }
        marked[n++] = o;
    };
    std::uint32_t colour = G1_COLOUR_MARKER_GREEN;
    const bool ready = s_fresh && world_markers::queued(G1_RETICLE_RYNO);
    if (s_beep) {
        // Green this tick: the whole list (the game's own marker on its first) while ready, live ones only.
        gaddr green[G1_RYNO_SALVO_SIZE] = {};
        int count = 0;
        bool fresh_one = false;
        for (int i = 0; ready && i < s_count; ++i) {
            if (!lock_cam::live_enemy(s_list[i])) {
                continue;
            }
            green[count++] = s_list[i];
            fresh_one = fresh_one || std::find(s_green, s_green + s_green_count, s_list[i]) == s_green + s_green_count;
        }
        if (fresh_one) {
            menu_sound::play(G1_MENU_SOUND_CURSOR);
        }
        std::copy(green, green + count, s_green);
        s_green_count = count;
    }
    if (ready) {
        // Ready: the others only beside the game's own (on the aim target, the list's first), as it shows them. Its
        // own is drawn as every green marker is ("Green markers stay on their enemies", world_markers.h).
        for (int i = 1; i < s_count; ++i) {
            mark(s_list[i]);
        }
    } else if (s_hold) {
        // "Locks on when you fire": through the salvo and the wait after it (the game shows no marker then) every
        // enemy locked on (the list made just before firing) keeps its marker, red, until it dies; none is added.
        const gaddr ryno = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
        const int state = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID)) == G1_ITEM_RYNO && valid(ryno)
                              ? peek<std::uint8_t>(ryno + OMNI_MOBY_STATE)
                              : -1;
        if (state == G1_RYNO_STATE_SALVO || state == G1_RYNO_STATE_RELOAD) {
            for (int i = 0; i < s_count; ++i) {
                mark(s_list[i]);
            }
            colour = G1_COLOUR_RED;
        }
    }
    // As the game sizes its own (0x2CDCA4): by the distance from the camera to the target's place, then raised by its
    // aim height. Only on live enemies: a marker goes when its enemy dies.
    float eye[3];
    peek3(level_at(disc().game_camera) + OMNI_GAME_CAMERA_EYE, eye);
    for (int i = 0; i < n; ++i) {
        const gaddr o = marked[i];
        if (!lock_cam::live_enemy(o)) {
            continue;
        }
        world_markers::Marker m{};
        peek3(o + OMNI_MOBY_POS, m.point);
        const float dx = m.point[0] - eye[0], dy = m.point[1] - eye[1], dz = m.point[2] - eye[2];
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz) / G1_RYNO_MARKER_SHRINK_DISTANCE;
        m.scale = std::fabs(G1_MARKER_SIZE - d * G1_MARKER_SHRINK);
        m.point[2] += lock_cam::aim_height(o);
        m.colour = colour;
        m.picture = G1_RETICLE_RYNO;
        world_markers::add(m);
    }
    s_fresh = false;
}

}  // namespace omni_controls::rac1::ryno
