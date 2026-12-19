/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: where a pause menu item grid draws its icons, and which icon a point is on, as pure decisions
 * (menu_grid.cpp reads the grid; "Mouse picks grid items directly").
 *
 * The game's layout (draw_menu_item_grid): along each side, n >= 2 icons spread across the grid's panel between
 * its margins, the first at the margin, one icon alone in the middle; rows a fixed step apart with
 * G1_GRID_FIXED_ROWS. All in the panel's units (its menu moby's panel, OMNI_PANEL_SIZE), scaled so the panel's
 * longer side fills the widget's longer side, from the widget's corner (OMNI_WIDGET_RECT, the game's 2D pixels).
 */
#ifndef OMNI_MOVE_MENU_GRID_H
#define OMNI_MOVE_MENU_GRID_H

#include <math.h>

#include "rac1/data/rac1_numbers.h"

/* An item grid as the game lays it out. */
typedef struct omni_grid {
    float x, y, w, h;          /* the widget's rectangle, the game's 2D pixels */
    float panel_w, panel_h;    /* its panel's size, the panel's units */
    float icon_w, icon_h;      /* an icon's size, the panel's units */
    float margin_x, margin_y;  /* its margins, the panel's units */
    int rows, cols;
    int fixed_rows;            /* rows a fixed step apart (G1_GRID_FIXED_ROWS) */
} omni_grid;

/* The most rows or columns a grid read from the game may have before it is taken for no grid. */
#define OMNI_GRID_MOST_SIDE 16
/* How far round each icon a point still counts as on it: a share of half the gap to the next icon, at least
   OMNI_GRID_GROW_LEAST pixels. REACH 1: the icons' boxes meet in the gaps' middles (the grid's whole area); PICK
   0.5: a band down each gap's middle belongs to no icon, so a point crossing between two icons (diagonally
   included) leaves the icon it was on only once it is clearly on the next one. */
#define OMNI_GRID_REACH_SHARE 1.0f
#define OMNI_GRID_PICK_SHARE 0.5f
#define OMNI_GRID_GROW_LEAST 2.0f

static inline int omni_grid_positive(float v) { return isfinite(v) && v > 0.0f; }

/* Whether the game could draw this grid: sides in range, sizes positive and finite. */
static inline int omni_grid_ok(const omni_grid* g) {
    return g->rows > 0 && g->cols > 0 && g->rows <= OMNI_GRID_MOST_SIDE && g->cols <= OMNI_GRID_MOST_SIDE
           && g->w > 0.0f && g->h > 0.0f && omni_grid_positive(g->panel_w) && omni_grid_positive(g->panel_h)
           && omni_grid_positive(g->icon_w) && omni_grid_positive(g->icon_h) && isfinite(g->margin_x)
           && isfinite(g->margin_y);
}

/* One side of the grid: `n` icons `icon` long across `panel` between the margins `margin`, or one in the middle.
   The first icon's start and the step to the next, the panel's units. */
static inline void omni_grid_side(int n, float panel, float icon, float margin, float* start, float* step) {
    if (n >= 2) {
        *start = margin;
        *step = icon + (panel - (margin + margin) - icon * (float)n) / (float)(n - 1);
    } else {
        *start = (panel - icon) * 0.5f;
        *step = 0.0f;
    }
}

/* Pixels a panel unit: the panel's longer side fills the widget's longer side. */
static inline float omni_grid_scale(const omni_grid* g) {
    return (g->w > g->h ? g->w : g->h) / (g->panel_w > g->panel_h ? g->panel_w : g->panel_h);
}

/* Along one side: the index whose icon (from `origin`, `start` + `step` x i, `icon` long, all in pixels), grown by
   `share` of half the gap, holds `p`; -1 for none. The first one found wins an overlap. */
static inline int omni_grid_index_at(int n, float origin, float start, float step, float icon, float share, float p) {
    const float half_gap = step > icon ? (step - icon) * 0.5f : 0.0f;
    float grow = share * half_gap;
    if (grow < OMNI_GRID_GROW_LEAST) {
        grow = OMNI_GRID_GROW_LEAST;
    }
    for (int i = 0; i < n; ++i) {
        const float from = origin + start + step * (float)i;
        if (p >= from - grow && p < from + icon + grow) {
            return i;
        }
    }
    return -1;
}

/* The cell (row x cols + column) whose icon the point (px, py, the game's 2D pixels) is on, each icon grown by
   `share` (OMNI_GRID_*_SHARE); -1 for none, or for a grid the game could not draw. */
static inline int omni_grid_cell_at(const omni_grid* g, float px, float py, float share) {
    if (!omni_grid_ok(g)) {
        return -1;
    }
    float start_x, step_x, start_y, step_y;
    omni_grid_side(g->cols, g->panel_w, g->icon_w, g->margin_x, &start_x, &step_x);
    if (g->fixed_rows) {
        start_y = g->margin_y;
        step_y = g->icon_h + G1_GRID_FIXED_ROW_GAP;
    } else {
        omni_grid_side(g->rows, g->panel_h, g->icon_h, g->margin_y, &start_y, &step_y);
    }
    const float s = omni_grid_scale(g);
    const int col = omni_grid_index_at(g->cols, g->x, start_x * s, step_x * s, g->icon_w * s, share, px);
    const int row = omni_grid_index_at(g->rows, g->y, start_y * s, step_y * s, g->icon_h * s, share, py);
    return col < 0 || row < 0 ? -1 : row * g->cols + col;
}

#endif /* OMNI_MOVE_MENU_GRID_H */
