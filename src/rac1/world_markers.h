// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: green target markers drawn at points in the level, on top of the game, through the mod's overlay
// (overlay.h). Each is drawn the game's way (its reticle drawer, L00 0x1EE3C0): its weapon's crosshair picture
// (k_g1_crosshairs' pack_folder: the player's own OpenRAC texture pack, pack_picture.h), centred on the point as
// the camera sees it, G1_RETICLE_SIDE x its scale across and down (the game's 448-high picture), turned by its
// angle, times its colour. Gathered once a level tick; the last tick's are drawn every frame until the next.
//
// "Green markers stay on their enemies" (markers_on_enemies, owner 2026-12-18): the game puts a queued marker on
// the screen with its own sums, which don't match OpenRAC's picture (owner, 1.2.460: the R.Y.N.O.'s marker sat
// beside its enemy, more so towards the screen's sides, with the game's own camera too, and stayed so when the
// camera stood still). OpenRAC's own `project` is the picture's: drawn here, every green target marker the game
// queues (the game's own: Blaster, R.Y.N.O., Devastator; the mod's, lock_cam.cpp) stays on its enemy. A picture
// the pack doesn't have stays the game's drawing. The game's queue also holds only 3: markers past that (the
// R.Y.N.O.'s marks on every target, ryno.cpp) are added here.
#ifndef OMNI_RAC1_WORLD_MARKERS_H
#define OMNI_RAC1_WORLD_MARKERS_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::world_markers {

struct Marker {
    float point[3];
    float scale;           // as the game's queue entry's
    std::uint32_t colour;  // the game's colour word (alpha, blue, green, red)
    int picture;           // the game's crosshair picture (k_g1_crosshairs)
    float angle;           // its turn, radians
};
constexpr int kMost = 16;

// During load, before overlay::start: with `take_queued`, every green marker the game queues is drawn here instead
// ("Green markers stay on their enemies"); `needed`: another part adds markers (add). Loads the pictures and adds
// the drawer. False when no picture could be loaded (nothing drawn here then); `why` names any missing.
bool load(openrac::Mod& mod, bool take_queued, bool needed, std::string& why);

// Nothing drawn or taken here any more (the overlay was refused): the game draws its markers as ever.
void stop();

// Whether a marker of this picture can be drawn here (its picture loaded).
bool drawable(int picture);

// Whether the game queued a green target marker of this picture this tick (placed in the level).
bool queued(int picture);

// One more marker for this tick (before after_level_tick). None while the target reticles are hidden.
void add(const Marker& m);
// Target reticles hidden or off (setting target_reticles, owner 1.2.529): no marker drawn here (the R.Y.N.O.'s own, a
// kept shot's red one); the locks stay. Set at load.
void set_hidden(bool hidden);

// After the level's tick, once every other reader of the reticle queue has run (the red crosshair's green marker
// rule, lock_cam): takes the queued green markers (with take_queued), then this tick's markers replace those drawn.
void after_level_tick();

// The crosshairs' and reticles' opacity (settings crosshair_opacity, reticle_opacity; data/weapons.h's rule), each
// 0..1 (1: as the game draws them). Set at load.
void set_opacity(float crosshair, float reticle);
// The crosshairs' size (setting crosshair_size): 1 as the game draws them, 2 twice as big. Never the reticles'.
void set_crosshair_size(float size);
// The crosshairs' opacity, 0..1 (the faint crosshair takes its share of it: crosshair.cpp).
float crosshair_opacity();
// Whether either is below 1 or the crosshairs' size isn't 1 (queue_opacity has something to do).
bool opacity_changed();
// Every entry left in the game's reticle queue made at most that solid, a crosshair (no point) or a reticle (at a
// point). Last of the queue's readers, after after_level_tick. The markers drawn here get the reticle opacity as they
// are drawn.
void queue_opacity();

}  // namespace omni_controls::rac1::world_markers

#endif  // OMNI_RAC1_WORLD_MARKERS_H
