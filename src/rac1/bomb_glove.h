// SPDX-License-Identifier: GPL-3.0-or-later
//
// "Modified Bomb Glove" (modified_bomb_glove, owner 1.2.202-1.2.224). In the passive camera the Bomb Glove
// throws where the screen's middle points, within G1_BOMB_AIM_REACH of his hand, snapping to an enemy near that
// point; the bomb flies the game's own lob (G1_BOMB_AIM_SPEED 8.5, the game's gravity), homes on that enemy where he is each tick, and
// goes off on the first thing it touches (the owner's 1.2.204, back in 1.2.224). The game's spinning landing marker
// drawn red shows the lock-on; the Debug arc line (arc_lines, Slash) shows the path a throw now would fly. In the
// Active Camera (Vanilla) the glove throws as the game does, but never picks or leads an enemy. A module of its own,
// so it can become a mod of its own later.
#ifndef UYA_MOVEMENT_BOMB_GLOVE_H
#define UYA_MOVEMENT_BOMB_GLOVE_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"
#include "rac1/debug_view.h"

namespace omni_controls::rac1::bomb_glove {

// Takes the bomb's update hook and the world quads' (the red marker; refused: a warning, no red). False when it is refused or this OpenRAC has no line test; `why` says so.
// crosshair: the aim "Crosshair" (what the screen's middle looks at, lock-on only with the crosshair on the enemy),
// else "Floor" (setting bomb_glove_aim; docs-archive/BOMB-GLOVE-MODES.md).
// `on`: the setting. Its hooks are taken at the start whatever it is (connect.h); called again when a setting changes
// while playing. Returns whether it is on.
bool load(openrac::Mod& mod, bool on, bool trace, bool arc_line, bool crosshair, std::string& why);
// A bomb it flies, or one whose red marker it still shows (a setting change waits for none: game.cpp's quiet moment).
bool busy();

// Round the glove's own update (gloves.cpp hooks it): before, what it holds (and, in the Active Camera (Vanilla), no lead);
// after, the aim (passive camera). Nothing unless loaded.
void before_glove(std::uint32_t glove);
void after_glove(std::uint32_t glove);

// The Active Camera (Vanilla)'s enemy pick and lead undone round the glove's update ("Gloves: no lock-on in the
// Active Camera (Vanilla)", gloves.cpp). Needs no load.
void unpick_before(std::uint32_t glove, bool trace);
void unpick_after();

// Where a glove throws from: the game's point by his hand, `up` over his place (G1GloveThrow::hand_up).
void hand_point(float up, float out[3]);

// The landing marker (at `marker` in the held thing's vars) put where its throw (from `from`, velocity v units a
// tick, falling by `fall` a tick) first touches something, flown with the game's line test.
void place_marker(std::uint32_t held, std::uint32_t marker, const float from[3], const float v[3], float fall);

// The passive camera's landing point for any glove's throw from `from`: the screen's middle, within `most` across of
// Ratchet (past it: where the aim's line leaves that radius, dropped to the ground). False: no camera view.
bool aim_point(const float from[3], float most, float point[3], bool* capped = nullptr);  // capped: past `most`

// The Debug arc line's pieces worked out at the glove's last update (none when not aiming), up to max into out.
int arc_lines(debug_view::Line* out, int max);

}  // namespace omni_controls::rac1::bomb_glove

#endif  // UYA_MOVEMENT_BOMB_GLOVE_H
