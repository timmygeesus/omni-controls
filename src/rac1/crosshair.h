// SPDX-License-Identifier: GPL-3.0-or-later
//
// The crosshair drawn in the middle of the screen in the strafe mode: a picture only. Where the
// shots go (the aiming) is lock_cam.cpp's, and never depends on anything here.
#ifndef UYA_MOVEMENT_CROSSHAIR_H
#define UYA_MOVEMENT_CROSSHAIR_H

#include <cstdint>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::crosshair {

void load(openrac::Mod& mod);

// Whether the crosshair is drawn (setting lock_camera).
void set_draw(bool draw);

// Whether it grows in as the strafe button is pressed and shrinks away as the strafe button is let go (setting crosshair_grow).
void set_grow(bool grow);

// Whether it is grey, turning the Blaster's red on an enemy (setting crosshair_enemy_colour).
void set_enemy_colour(bool on);
// "Crosshair browser" (Debug, setting crosshair_browser): , and . pick each of the game's
// crosshair pictures, shown instead of the weapon's own, named on screen.
void set_browser(bool on);
// That setting (crosshair_enemy_colour), with the crosshair drawn: whether the caller need look for an enemy at all.
bool enemy_colour();
// The colour the crosshair of an item of this class is drawn in this tick: grey, red on an enemy (with
// crosshair_enemy_colour and a weapon that turns red), else its own (g1_crosshair_colour). Asked after tick().
std::uint32_t colour_of(int oclass);

// Once a hero tick, before the weapons' update (lock_cam::aim_begin calls it): `tick` counts hero
// ticks; `view_on`, the strafe view is on; `queue`, this level's reticle queue; `frame_scale`, the
// game's; `item` the item in hand (0 for none) and `oclass` its class; `on_enemy`, the aim line
// is on a live enemy within the weapon's reach. Queues the item's crosshair (every item
// has one: g1_crosshair, data/weapons.h) while the view is on, and while it shrinks away after.
void tick(std::uint32_t tick, bool view_on, openrac::gaddr queue, float frame_scale, openrac::gaddr item,
          int oclass, bool on_enemy);

}  // namespace omni_controls::rac1::crosshair

#endif  // UYA_MOVEMENT_CROSSHAIR_H
