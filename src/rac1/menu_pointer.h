// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mouse in the game's menus (the pause menu and the main menu), what every menu feature asks
// (1.2.484): is a menu open, which widget has the focus, where the pointer is, whether the mouse leads now (it moved
// or clicked within kLeadTicks, so OpenRAC's own mouse may still be stepping the d-pad toward it) and whether the
// mouse is in use (it moved or clicked after the last key or controller press).
//
// Every kind of menu widget the mod knows (a kind: its update or draw function, where its items are, which one is
// highlighted, add_kind) goes through the same rules here:
// - "Highlight only under the mouse" (menu_grid_highlight_under_mouse): while the mouse is in use, the focused widget
//   shows no highlight unless the pointer is on its highlighted item (1.2.485: on the highlighted one, not on any:
//   while OpenRAC's mouse still stepped toward the item, the one it passed lit up). Then, in the pad report before
//   the game reads it, a click (Cross) takes nothing, unless it is on a prompt (pointer_on_prompt: OpenRAC presses
//   the prompt's button), and a key or the controller's first press of the d-pad or Cross only ends the mouse's turn,
//   bringing the highlight back. Each kind hides its own highlight while `highlight_hidden` says so (menu_grid.cpp:
//   the grid's drawing; menu_list.cpp: the list's flag).
// - "Mouse picks menu items directly" (menu_grid_mouse; lists and saves 1.2.485): while the mouse leads and the
//   pointer is on an item of the focused widget, that item is the highlighted one at once (the kind's `pick`), and
//   the d-pad's presses (OpenRAC's steps toward it) are held back from the report. Grids pick in their own update
//   instead (menu_grid.cpp).
#ifndef OMNI_RAC1_MENU_POINTER_H
#define OMNI_RAC1_MENU_POINTER_H

#include <cstdint>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::menu_pointer {

// Where the pointer is on a widget of one kind: the item it is on, -1 for none.
using ItemAt = int (*)(std::uint32_t widget, float px, float py);
// The item a widget of one kind has highlighted.
using Selected = int (*)(std::uint32_t widget);
// Makes `item` the highlighted one, as the game's own d-pad would (with its sound).
using Pick = void (*)(std::uint32_t widget, int item);

struct Kind {
    const char* function = nullptr;  // the game function (addresses.h name) that tells the kind apart
    bool by_draw = false;            // that function is the widget's draw, not its update
    ItemAt item_at = nullptr;
    Selected selected = nullptr;
    Pick pick = nullptr;             // nullptr: none here (OpenRAC's mouse steps, or the kind's own hook picks)
    bool hides = true;               // the kind can be drawn without its highlight
};

// Reads the menus through this OpenRAC; false (a warning logged) when it doesn't say where the pointer is.
bool load(openrac::Mod& mod);
// A kind of widget. Returns its number, -1 when this disc has no such function.
int add_kind(const Kind& kind);
// Which kind `widget` is, -1 for none known.
int kind_of(std::uint32_t widget);
// Turns the rules above on.
void hide_highlights(bool on);
void pick_items(bool on);
// `each` runs once an input tick, in the pad report, after the pick and before the buttons are looked at (at most 4).
void on_tick(void (*each)());
// The pointer is on a prompt this tick (set by on_tick's callbacks): a click there passes.
void pointer_on_prompt(bool on);
// Debug "Menu hit boxes" (debug_menu_hit_boxes, 1.2.489): draws, over the menus, every widget's rectangle and, for
// the kinds known, where each item counts as under the pointer (the item highlighted brighter), and a cross where the
// mod takes the pointer to be. Adds an overlay drawer: call while loading.
void show_hit_boxes();

// This input tick's state (read once a tick, on first ask).
bool menu_open();
std::uint32_t focused_widget();  // 0 for none; the one asked to take the focus this tick, if any
std::uint32_t page_shown();      // 0 for none
bool pointer(float& px, float& py);  // the pointer in the game's 2D pixels, usable in the menus; false when not
bool mouse_leads();
bool mouse_in_use();
// Whether `widget`, a widget of a known kind with the focus, shows no highlight now (the rule above).
bool highlight_hidden(std::uint32_t widget);

}  // namespace omni_controls::rac1::menu_pointer

#endif  // OMNI_RAC1_MENU_POINTER_H
