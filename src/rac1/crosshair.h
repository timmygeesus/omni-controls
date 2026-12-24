// SPDX-License-Identifier: GPL-3.0-or-later
//
// The crosshair drawn in the middle of the screen in the strafe mode: a picture only. Where the
// shots go (the aiming) is lock_cam.cpp's, and never depends on anything here.
#ifndef OMNI_RAC1_CROSSHAIR_H
#define OMNI_RAC1_CROSSHAIR_H

#include <cstdint>

#include "openrac/mod.hpp"
#include "rac1/data/weapons.h"

namespace omni_controls::rac1::crosshair {

// Writes the reticle queue's entry `n` and counts it: a picture of `scale`, `colour` and `turn` (radians) belonging to
// `owner`; `placed` says it sits at the entry's point (the caller's to write), not in the middle of the screen. Every
// queued crosshair and marker goes through this.
void queue_entry(openrac::gaddr queue, int n, float scale, std::uint32_t colour, int picture, float turn,
                 openrac::gaddr owner, bool placed);

// Whether the crosshair is drawn (setting lock_camera).
void set_draw(bool draw);

// Whether it grows in as the strafe button is pressed and shrinks away as the strafe button is let go (setting crosshair_grow).
void set_grow(bool grow);

// Whether it is white, turning the Blaster's red on an enemy (setting crosshair_enemy_colour).
void set_enemy_colour(bool on);
// "Crosshair browser" (Debug, setting crosshair_browser): , and . pick each of the game's
// crosshair pictures, shown instead of the weapon's own, named on screen.
void set_browser(bool on);
// That setting (crosshair_enemy_colour), with the crosshair drawn: whether the caller need look for an enemy at all.
bool enemy_colour();
// "Out-of-ammo crosshair" (setting crosshair_out_of_reach_opacity, 0..1; 1 off): the crosshair's share of its opacity
// while the weapon is out of ammo (data/weapons.h, the faint crosshair rule).
void set_faint_opacity(float share);
// "Fallback crosshair" (setting fallback_crosshair, owner 1.2.548): the weapons the game gives no crosshair whose line
// says so (G1_CROSSHAIR_FALLBACK, data/weapons.h) show this item's crosshair (g1_fallback_item; G1_FALLBACK_OFF: none).
void set_fallback(int item);
// The picture the weapon's crosshair is (g1_crosshair with that setting): what every caller asks.
int picture(const G1Weapon* w);
// The colour the crosshair of an item of this class is drawn in this tick: white, red on an enemy (with
// crosshair_enemy_colour and a weapon that turns red), else its own (g1_crosshair_colour). Asked after tick().
std::uint32_t colour_of(int oclass);

// Once a hero tick, before the weapons' update (lock_cam::aim_begin calls it): `tick` counts hero
// ticks; `view_on`, the strafe view is on; `queue`, this level's reticle queue; `frame_scale`, the
// game's; `item` the item in hand (0 for none) and `oclass` its class; `on_enemy`, the aim line
// is on a live enemy within the weapon's reach; `faint`, the weapon is out of ammo (the faint crosshair rule; kept
// from the last tick while the view is off, as it shrinks away). Queues the item's crosshair (every item has one:
// g1_crosshair, data/weapons.h) while the view is on, and while it shrinks away after.
void tick(std::uint32_t tick, bool view_on, openrac::gaddr queue, float frame_scale, openrac::gaddr item,
          int oclass, bool on_enemy, bool faint);

}  // namespace omni_controls::rac1::crosshair

#endif  // OMNI_RAC1_CROSSHAIR_H
