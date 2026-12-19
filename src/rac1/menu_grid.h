// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the pause menu's item grids (the weapons, the gadgets, the Quick Select's set-up). Three settings:
//
// "Mouse picks grid items directly" (menu_grid_mouse, 1.2.482): the icon under the mouse is highlighted at once,
// diagonals included. The game's grids know only the d-pad (update_menu_grid_selection, Menu_ItemGrid_Update: Up,
// Down, Left and Right, each a step, all in one tick). OpenRAC's mouse in the menus finds the icon under the pointer
// and presses the d-pad toward it, one direction a press, the row first, a press every other tick: a diagonal shows
// the icon on the way and beeps twice, and a pointer crossing near a corner walks to the icon beside it first
// (docs-archive/MENU-NAVIGATION.md). So around the grid's own update, while the mouse leads (it moved or clicked
// within kLeadTicks) and the pointer is over the focused grid, the grid's highlighted cell is set to the icon under
// the pointer (move/menu_grid.h: the game's layout, each icon reaching halfway into the gaps, so crossing a gap
// changes nothing until the pointer is on the next icon), the menus' cursor beep plays as the game's own
// (menu_sound::play_in_menu), and the d-pad's presses are hidden from the grid for that one call: they are OpenRAC's
// steps toward the icon, now already reached. A click is OpenRAC's Cross as before and takes the highlighted icon.
//
// "Highlight only under the mouse" (menu_grid_highlight_under_mouse, 1.2.483; every menu's text lists too since
// 1.2.484): the rule is menu_pointer's, for every kind of widget it knows. For a grid, the flashing square behind
// the highlighted icon is left out of the grid's drawing while menu_pointer::highlight_hidden says so; text lists:
// menu_list.cpp.
//
// "Show the equipped weapon" (menu_equipped_icon, 1.2.483): the weapon or gadget in his hand shows its equipped
// picture (the icon's next frame, white inside its box), as packs, helmets and boots always do. The menu's list of
// what he has on (`equipped`, copied from the game's loadout as it opens) already holds it; the weapons and hand
// gadgets grids only have the flag G1_GRID_NO_FRAME, which the game's grid drawing checks. It is cleared for that
// one call. On the Quick Select's set-up page (the page its ring is drawn on) no grid shows it (1.2.484), the hand
// gadgets' grid there included, which the game itself would.
#ifndef OMNI_RAC1_MENU_GRID_H
#define OMNI_RAC1_MENU_GRID_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::menu_grid {

struct Choices {
    bool mouse_picks = false;           // menu_grid_mouse
    bool highlight_under_mouse = false;  // menu_grid_highlight_under_mouse (grids and the menus' text lists)
    bool equipped_icon = false;          // menu_equipped_icon
    bool prompt_hover = false;           // menu_prompt_hover (menu_list.cpp)
    bool prompt_exit_only = false;       // menu_prompt_mouse_exit_only (menu_list.cpp)
    bool hit_boxes = false;              // Debug: debug_menu_hit_boxes (menu_pointer.cpp)
};

// Hooks the item grids' update and drawing as the choices need, and sets up the menus' other widgets under the mouse
// (menu_pointer.cpp, menu_list.cpp: the picks, the highlight and the prompts reach the text lists and saves too). Each choice this OpenRAC can't do is switched off in
// `choices` (a warning logged); false when none is left. With trace, each icon the mouse picks goes to the log.
bool load(openrac::Mod& mod, Choices& choices, bool trace);

}  // namespace omni_controls::rac1::menu_grid

#endif  // OMNI_RAC1_MENU_GRID_H
