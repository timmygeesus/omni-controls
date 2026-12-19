/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: where a menu text list draws its rows, and which row a point is on, as pure decisions
 * (menu_list.cpp reads the list; "Highlight only under the mouse", "Mouse picks menu items directly").
 *
 * The game's layout (render_localized_ui_entry_list): fixed rows (G1_LIST_FIXED_ROWS) are the font and
 * G1_LIST_FIXED_ROW_GAP high, else the widget's height is split into one more row than it has entries; the first
 * row's text starts at a row less half the font, less 1, from the widget's top, and a row with a second line
 * (subtext) takes the next row too. All in the game's 2D pixels.
 *
 * A row reaches halfway to the texts above and below it, the first and last to the widget's edges (1.2.485; 1.2.484
 * took only the text's own height, so the gaps between rows were no row: the highlight blinked off and on as the
 * pointer went down a list).
 */
#ifndef OMNI_MOVE_MENU_LIST_H
#define OMNI_MOVE_MENU_LIST_H

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"

/* The most rows a list read from the game may have before it is taken for no list. */
#define OMNI_LIST_MOST_ROWS 40

/* A text list as the game lays it out. */
typedef struct omni_list {
    int x, y, w, h;                           /* the widget's rectangle */
    int flags;                                /* G1_LIST_* */
    int count;                                /* its entries */
    unsigned char two_lines[OMNI_LIST_MOST_ROWS];  /* the entry has a second line */
} omni_list;

/* The font's height. */
static inline int omni_list_font(int flags) {
    if (flags & G1_LIST_SMALL_FONT) {
        return G1_LIST_FONT_SMALL;
    }
    return (flags & G1_LIST_LARGE_FONT) ? G1_LIST_FONT_LARGE : G1_LIST_FONT_NORMAL;
}

/* The entry the point (px, py) is on: inside the widget, between the halfway lines to the entries above and below
   (the first from the widget's top, the last to its bottom); -1 for none, or for a list the game could not draw. */
static inline int omni_list_row_at(const omni_list* l, int px, int py) {
    if (l->count <= 0 || l->count > OMNI_LIST_MOST_ROWS || l->w <= 0 || l->h <= 0 || px < l->x
        || px >= l->x + l->w || py < l->y || py >= l->y + l->h) {
        return -1;
    }
    const int font = omni_list_font(l->flags);
    const int row = (l->flags & G1_LIST_FIXED_ROWS) ? font + G1_LIST_FIXED_ROW_GAP : l->h / (l->count + 1);
    int top = l->y + row - font / 2 - 1;  /* this entry's text, top */
    int above = l->y;                      /* where this entry's reach starts */
    for (int i = 0; i < l->count; ++i) {
        const int lines = l->two_lines[i] ? 2 : 1;
        const int bottom = top + (lines - 1) * row + font;
        const int next = top + lines * row;
        const int below = i == l->count - 1 ? l->y + l->h : (bottom + next) / 2;
        if (py >= above && py < below) {
            return i;
        }
        above = below;
        top = next;
    }
    return -1;
}

/* A list of things on or off, or of settings (DrawCheatsMenu, draw_menu_choice_list): `count` rows spread over the
   widget (x, y, w, h), row i's text top at (i + 1) * h / (count + 1) - 8 inside it, so its middle near (i + 1) times
   that step. The row the point is on, each reaching halfway to the next (the first from the top, the last to the
   bottom); -1 for none. */
static inline int omni_settings_row_at(int x, int y, int w, int h, int count, int px, int py) {
    if (count <= 0 || w <= 0 || h <= 0 || px < x || px >= x + w || py < y || py >= y + h) {
        return -1;
    }
    const int step = h / (count + 1);
    if (step <= 0) {
        return -1;
    }
    const int i = (2 * (py - y) - step) / (2 * step);  /* halfway lines at (i + 1.5) steps */
    return i < 0 ? 0 : i >= count ? count - 1 : i;
}

/* The memory card's save list (draw_save_slot_list): the save whose box (its highlight frame) the point is on, -1 for
   none. (x, y, w, h) the widget's rectangle; pal: the game runs at 50 Hz. */
static inline int omni_save_slot_at(int x, int y, int w, int h, int pal, int px, int py) {
    if (w <= 0 || h <= 0 || px < x || px >= x + w || py < y) {
        return -1;
    }
    const int step = G1_SAVE_SLOT_BODY + (pal ? G1_SAVE_SLOT_GAP_50HZ : G1_SAVE_SLOT_GAP_60HZ);
    const int i = (py - y) / step;
    return i < G1_SAVE_SLOTS && py - y - i * step < G1_SAVE_SLOT_HEIGHT ? i : -1;
}

#endif /* OMNI_MOVE_MENU_LIST_H */
