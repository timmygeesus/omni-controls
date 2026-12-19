// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the game's menu text lists (the pause menu's pages, the main menu), and the memory card's save list,
// under the mouse. Which row the pointer is on: move/menu_list.h, the game's layout.
//
// "Highlight only under the mouse" (menu_grid_highlight_under_mouse, 1.2.484): while menu_pointer says the focused
// list shows no highlight, the list gets the game's own "no highlight" flag (G1_LIST_NO_HIGHLIGHT, read only by the
// lists' drawing: every row in the plain colour), taken off again as soon as it should show. While the mouse is in
// use, no row but the lit one keeps its fade (1.2.485): the game fades a row out over a few frames once it is left,
// so as the highlight moved row to row, or list to list, the rows left behind still glowed; and the lit row is fully
// lit at once (1.2.486: it faded in over those frames, a lag under the mouse).
//
// "Mouse picks menu items directly" (menu_grid_mouse; lists 1.2.485): the row under the pointer is highlighted at
// once, with the menus' cursor beep (OpenRAC's mouse stepped the d-pad a row at a time toward it, so the highlight
// trailed behind the pointer). The save list: the save under the pointer is the chosen one, through the game's own
// memcard_selected_slot (its update then moves the frame and beeps).
//
// "Prompts light up under the mouse" (menu_prompt_hover, 1.2.485): the button prompts of a page (Select, Exit,
// Equip...) are a list the game draws with "no highlight" and never focuses. The row under the pointer is drawn in
// the highlight colour: for as long as it is, the box loses that flag, its rows are given an action (else drawn grey)
// and the row's fade is full, the others' 0; all put back when the pointer leaves it. A prompt box is told apart as
// a widget the lists' drawing draws (its draw is one a list was seen with) that isn't a list and has the flag. A
// click on it is OpenRAC's, which presses the prompt's button.
//
// "Only Exit in prompts with the mouse" (menu_prompt_mouse_exit_only, 1.2.491): while the mouse is in use, a prompt
// box leaves out the prompts that only say what Cross chooses (Select, Equip, Toggle, Select file: rac1_numbers.h
// G1_TEXT_PROMPT_*), since a click chooses: its other rows move up over them, as the Items page's lone Exit. A key or
// the controller puts them back.
#ifndef OMNI_RAC1_MENU_LIST_H
#define OMNI_RAC1_MENU_LIST_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::menu_list {

struct Choices {
    bool picks = false;       // menu_grid_mouse
    bool highlights = false;  // menu_grid_highlight_under_mouse
    bool prompts = false;     // menu_prompt_hover
    bool exit_only = false;   // menu_prompt_mouse_exit_only
    bool kinds = false;       // the kinds wanted all the same (Debug: debug_menu_hit_boxes)
};

// Adds the text lists and the save list to menu_pointer's kinds and watches them each tick; menu_pointer::load
// first. The save list needs this disc's addresses (addresses.h menu_save_draw, memcard_slot).
void load(openrac::Mod& mod, const Choices& choices);

}  // namespace omni_controls::rac1::menu_list

#endif  // OMNI_RAC1_MENU_LIST_H
