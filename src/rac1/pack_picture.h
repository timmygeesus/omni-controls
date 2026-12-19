// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: a picture from the player's own OpenRAC texture pack, made into an overlay picture. OpenRAC draws
// the game's HUD pictures from SVG files in its texture pack (`<game data>/texture_packs/<pack>/...`); the mod
// keeps no copy of them, but reads the player's own file at load (SDK game_data_dir) so its drawings match what
// the game shows. Only straight-line shapes are read (path commands M, L, H, V, Z, either case; nonzero fill),
// filled with a colour or a radial gradient (its stops, its transform), with fill-opacity: all OpenRAC's reticles
// need. The picture is kept as the PS2 tints it: a texel of 0x80 is full colour (doubled, at most 0xFF), so drawn
// times a colour it looks as the game's own drawing of it times that colour.
#ifndef OMNI_RAC1_PACK_PICTURE_H
#define OMNI_RAC1_PACK_PICTURE_H

#include <cstdint>
#include <string>
#include <vector>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::pack_picture {

// The overlay picture (its id, 1 or more) made from `file` in `folder` of the first texture pack that has it (else
// the first SVG in that folder), `side` pixels square; 0 when there is none or it can't be read: `why` says so.
// `folder` is under the pack, e.g. "HUD/Reticles/R.Y.N.O". `upside_down`: its rows turned over, bottom row at the
// top, as the game shows some of its pictures (G1_RETICLE_UPSIDE_DOWN).
int load(openrac::Mod& mod, const std::string& folder, const std::string& file, int side, bool upside_down,
         std::string& why);

// The drawing itself: `svg`'s text into `side` x `side` RGBA pixels (top row first, straight alpha), kept as the
// PS2 tints it. False when it can't read it: `why` says so.
bool rasterise(const std::string& svg, int side, std::vector<std::uint8_t>& rgba, std::string& why);

}  // namespace omni_controls::rac1::pack_picture

#endif  // OMNI_RAC1_PACK_PICTURE_H
