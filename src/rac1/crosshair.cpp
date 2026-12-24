// SPDX-License-Identifier: GPL-3.0-or-later
//
// The strafing crosshair (crosshair.h): which one each weapon shows, its size as the strafe button is pressed and
// let go, and its place in the game's reticle queue.
#include "rac1/crosshair.h"

#include "rac1/data/weapons.h"
#include "rac1/debug_view.h"
#include "rac1/game_access.h"
#include "rac1/world_markers.h"
#include "rac1/move/angles.h"

#include <cmath>
#include <cstdio>

namespace omni_controls::rac1::crosshair {

using game::peek;
using game::poke;

namespace {

bool s_draw = true;  // setting lock_camera
bool s_grow = false;  // setting crosshair_grow
int s_fallback = G1_FALLBACK_OFF;  // setting fallback_crosshair: the item whose crosshair it is

// The crosshair rule: in the strafe mode, every item in hand shows a crosshair in the middle of the
// screen, the one its line of the weapon table names (as its EffectQueue_Add makes it with no
// place), the table's default, or none (g1_crosshair, data/weapons.h).

// The Devastator's crosshair's turn: as devastator_update spins it, one whole turn every
// scale_ticks(240) ticks (240 / frame scale).
float s_spin = 0.0f;

// "Crosshair grow and shrink": the crosshair grows with the strafe view itself. Pressing the strafe button it
// starts at 40% size and grows to full size over 12 frame-scale units (0.2 s), easing out; letting
// go it shrinks back the same way, then is gone. Pressing or letting go part way, it turns back
// from the size it had reached. Changing weapons changes nothing: the new weapon's crosshair shows
// at the size the view has reached.
std::uint32_t s_grow_last_tick = 0;  // the tick the size was last moved on
bool s_grow_was_on = false;          // the strafe view was on then
float s_grow_t = 0.0f;               // how far it has grown, in frame-scale units
constexpr float kGrowTime = 12.0f;
constexpr float kGrowFrom = 0.4f;

// Once a tick: grows while the strafe view is on, shrinks while it is off.
void grow_update(std::uint32_t tick, bool view_on, float frame_scale) {
    if (tick == s_grow_last_tick) {
        return;
    }
    s_grow_last_tick = tick;
    if (view_on) {
        if (s_grow_was_on) {
            s_grow_t = std::fmin(s_grow_t + frame_scale, kGrowTime);
        }
    } else {
        s_grow_t = std::fmax(s_grow_t - frame_scale, 0.0f);
    }
    s_grow_was_on = view_on;
}

// "Red crosshair on enemies": white (owner, 1.2.585; grey until then), and the Blaster's red (its first-person crosshair's
// colour, blaster_update) while the aim line is on a live enemy. Red at once and white at once (owner,
// 1.2.266: no fade back; 1.2.112-1.2.265 faded back over 0.2 s). Only the
// weapons marked so in the weapon table; on what each looks for (its line's looks_for: enemies, its own
// lock-on, or swing points; lock_cam's crosshair_tick). The game's
// green target markers are separate queue entries and are never touched here.
bool s_enemy_colour = false;  // setting crosshair_enemy_colour
std::uint32_t s_red_last_tick = 0;
bool s_red = false;
constexpr std::uint32_t kRed = G1_COLOUR_RED;  // the Blaster's: alpha, blue, green, red
constexpr std::uint32_t kWhite = 0xFFFFFFFFu;

// The faint crosshair (setting crosshair_out_of_reach_opacity; the rule in data/weapons.h): while the weapon is out of
// ammo (lock_cam's crosshair_faint tells), it is drawn this share of the crosshair opacity
// (world_markers::crosshair_opacity). At once both ways, as the red crosshair. While the view is off (the crosshair
// shrinking away) it keeps the last tick's, so it doesn't flash solid as it goes.
float s_faint_share = 1.0f;  // 1: off
bool s_faint = false;

void colour_update(std::uint32_t tick, bool on_enemy, bool view_on, bool faint) {
    if (tick == s_red_last_tick) {
        return;
    }
    s_red_last_tick = tick;
    s_red = on_enemy;
    if (view_on) {
        s_faint = faint;
    }
}

std::uint32_t enemy_tint() {
    return s_red ? kRed : kWhite;
}
}  // namespace

void queue_entry(openrac::gaddr queue, int n, float scale, std::uint32_t colour, int picture, float turn,
                 openrac::gaddr owner, bool placed) {
    const openrac::gaddr e = queue + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(n);
    poke<float>(e + G1_RETICLE_SCALE, scale);
    poke<std::uint32_t>(e + G1_RETICLE_COLOUR, colour);
    poke<std::int32_t>(e + G1_RETICLE_PICTURE, picture);
    poke<float>(e + G1_RETICLE_TURN, turn);
    poke<std::uint32_t>(e + G1_RETICLE_OWNER, owner);
    poke<std::int16_t>(e + G1_RETICLE_PLACED, placed ? 1 : 0);
    poke<std::int16_t>(e + G1_RETICLE_REST_A, 0);
    poke<float>(e + G1_RETICLE_REST_B, G1_RETICLE_REST_B_VALUE);
    poke<std::int32_t>(e + G1_RETICLE_REST_C, G1_RETICLE_REST_C_VALUE);
    poke<std::int32_t>(queue + G1_RETICLE_COUNT, n + 1);
}

std::uint32_t colour_of(int oclass) {
    // White to red where set so (an item with no line can't tell enemies: white).
    const G1Weapon* w = g1_weapon_by_class(oclass);
    const bool tinted = s_enemy_colour && (w == nullptr || w->turns_red);
    return tinted ? enemy_tint() : g1_crosshair_colour(w, s_fallback);
}

namespace {

// "Crosshair browser" (Debug): , and . on the keyboard pick each crosshair picture the game has
// (k_g1_crosshairs, data/weapons.h), shown in place of the weapon's own in the strafe mode, with any
// item in hand; a line on screen names it. Its colour is the item's crosshair's.
bool s_browser = false;  // setting crosshair_browser
int s_pick = 0;          // which line of k_g1_crosshairs

void browser_update() {
    static const int prev_key = openrac::bind_from_name("Comma");
    static const int next_key = openrac::bind_from_name("Period");
    int step = 0;
    if (game::mod().has_input() && game::mod().api().input != nullptr) {
        const openrac::Input in = game::mod().input();
        if (in.focused() && !in.overlay()) {
            step = (in.pressed(next_key) ? 1 : 0) - (in.pressed(prev_key) ? 1 : 0);
        }
    }
    s_pick = (s_pick + step + G1_CROSSHAIR_COUNT) % G1_CROSSHAIR_COUNT;
    const G1Crosshair& c = k_g1_crosshairs[s_pick];
    if (step != 0) {
        game::mod().info("Crosshair browser: picture " + std::to_string(c.picture) + " (" + c.used_by + ")");
    }
    char label[160];
    std::snprintf(label, sizeof label, "Crosshair %d of %d: picture %d (%s)   , . to change   hold Strafe to see it",
                  s_pick + 1, G1_CROSSHAIR_COUNT, c.picture, c.used_by);
    debug_view::set_label(debug_view::kCrosshairLabel, label);
}

float grow_size() {
    if (!s_grow) {
        return 1.0f;
    }
    const float x = 1.0f - s_grow_t / kGrowTime;
    return kGrowFrom + (1.0f - kGrowFrom) * (1.0f - x * x);
}

// Queues the item's crosshair (g1_crosshair; the browser's pick while it is on) in the middle of
// the screen (no place given), unless one with no place is queued already (auto-aim ones have a
// place).
void queue_reticle(openrac::gaddr queue, float frame_scale, openrac::gaddr item, int oclass, float scale) {
    const G1Weapon* w = g1_weapon_by_class(oclass);
    const int shown = s_browser ? k_g1_crosshairs[s_pick].picture : picture(w);
    if (shown == G1_CROSSHAIR_NONE || !game::valid(queue)) {
        return;
    }
    const bool spins = g1_marked(w, G1_MARK_SPINS);
    const int n = peek<std::int32_t>(queue + G1_RETICLE_COUNT);
    for (int i = 0; i < n && i < G1_RETICLE_QUEUE_MOST; ++i) {
        if (peek<std::int16_t>(queue + G1_RETICLE_ENTRY * static_cast<std::uint32_t>(i) + G1_RETICLE_PLACED) == 0) {
            return;
        }
    }
    if (n < 0 || n >= G1_RETICLE_QUEUE_MOST) {
        return;
    }
    if (spins) {
        s_spin = std::remainder(s_spin + OMNI_TURN * frame_scale / 240.0f, OMNI_TURN);
    }
    std::uint32_t colour = colour_of(oclass);
    if (s_faint && s_faint_share < 1.0f) {
        colour = g1_with_opacity(colour, world_markers::crosshair_opacity() * s_faint_share);  // out of ammo
    }
    queue_entry(queue, n, scale, colour, shown, spins ? s_spin : 0.0f, item, false);  // no place: the middle
}

}  // namespace

void set_draw(bool draw) {
    s_draw = draw;
}

void set_grow(bool grow) {
    s_grow = grow;
}

void set_enemy_colour(bool on) {
    s_enemy_colour = on;
}

void set_browser(bool on) {
    s_browser = on;
}

bool enemy_colour() {
    return s_enemy_colour && s_draw;
}

void set_faint_opacity(float share) {
    s_faint_share = share;
}

void set_fallback(int item) {
    s_fallback = item;
}

int picture(const G1Weapon* w) {
    return g1_crosshair(w, s_fallback);
}

void tick(std::uint32_t tick, bool view_on, openrac::gaddr queue, float frame_scale, openrac::gaddr item,
          int oclass, bool on_enemy, bool faint) {
    grow_update(tick, view_on, frame_scale);
    colour_update(tick, on_enemy, view_on, faint);
    if (!s_draw) {
        return;
    }
    if (s_browser) {
        browser_update();
    }
    if (item == 0) {
        return;
    }
    // While the view is on; after it, only while it shrinks away.
    if (view_on || (s_grow && s_grow_t > 0.0f)) {
        queue_reticle(queue, frame_scale, item, oclass, grow_size());
    }
}

}  // namespace omni_controls::rac1::crosshair
