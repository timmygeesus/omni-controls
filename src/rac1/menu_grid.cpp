// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the pause menu's item grids (menu_grid.h says what and why).
#include "rac1/menu_grid.h"

#include <cstdint>
#include <cstdio>
#include <string>

#include "openrac/games/rac1.hpp"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/menu_list.h"
#include "rac1/menu_pointer.h"
#include "rac1/menu_sound.h"
#include "rac1/move/menu_grid.h"

namespace omni_controls::rac1::menu_grid {

namespace {
using namespace game;
namespace hp = openrac::rac1;

constexpr std::uint32_t kDirections = OMNI_PAD_UP | OMNI_PAD_RIGHT | OMNI_PAD_DOWN | OMNI_PAD_LEFT;
constexpr std::int32_t kNoCell = -1;  // a highlighted cell no icon has
constexpr int kTraceMost = 200;       // log lines at most

openrac::Mod* s_mod = nullptr;
Choices s_on;
bool s_trace = false;
int s_traced = 0;
gaddr s_ring_page = 0;  // the page the Quick Select's ring was drawn on (its set-up), 0 none yet
// The highlight's pulse: the grid and cell it last lit, and the frame count then.
gaddr s_pulse_grid = 0;
std::int32_t s_pulse_cell = kNoCell;
std::uint32_t s_pulse_start = 0;

// The game's frame count (addresses.h frame_counter), 0 where this disc's isn't known.
gaddr frame_counter() {
    const std::uint32_t at = disc().frame_counter;
    if (at == 0) {
        return 0;
    }
    return s_mod->loaded_level() >= 0 ? level_at(at) : at;
}

// Item grid widget `grid` as the game lays it out; false where it can't be read.
bool read_grid(gaddr grid, omni_grid& g) {
    const gaddr moby = peek<std::uint32_t>(grid + OMNI_WIDGET_MOBY);
    const gaddr panel = valid(moby) ? peek<std::uint32_t>(moby + OMNI_MOBY_DATA) : 0;
    if (!valid(panel)) {
        return false;
    }
    const gaddr icon = s_mod->relocate(disc().grid_icon_size);
    g.x = static_cast<float>(peek<std::int32_t>(grid + OMNI_WIDGET_RECT));
    g.y = static_cast<float>(peek<std::int32_t>(grid + OMNI_WIDGET_RECT + 4));
    g.w = static_cast<float>(peek<std::int32_t>(grid + OMNI_WIDGET_RECT + 8));
    g.h = static_cast<float>(peek<std::int32_t>(grid + OMNI_WIDGET_RECT + 12));
    g.panel_w = peek<float>(panel + OMNI_PANEL_SIZE);
    g.panel_h = peek<float>(panel + OMNI_PANEL_SIZE + 4);
    g.icon_w = peek<float>(icon);
    g.icon_h = peek<float>(icon + 4);
    g.margin_x = peek<float>(grid + OMNI_GRID_MARGINS);
    g.margin_y = peek<float>(grid + OMNI_GRID_MARGINS + 4);
    g.rows = peek<std::int32_t>(grid + OMNI_GRID_ROWS);
    g.cols = peek<std::int32_t>(grid + OMNI_GRID_COLS);
    g.fixed_rows = (peek<std::uint32_t>(grid + OMNI_GRID_FLAGS) & G1_GRID_FIXED_ROWS) != 0;
    return omni_grid_ok(&g) != 0;
}

// The icon of `grid` a point is on (menu_pointer's ItemAt), each icon reaching a quarter of the gap; -1 for none.
int icon_at(std::uint32_t grid, float px, float py) {
    omni_grid g{};
    return read_grid(grid, g) ? omni_grid_cell_at(&g, px, py, OMNI_GRID_PICK_SHARE) : -1;
}

int cell_selected(std::uint32_t grid) { return peek<std::int32_t>(grid + OMNI_GRID_SELECTED); }

// The page shown now, 0 for none.
gaddr page_shown() {
    const gaddr page = peek<std::uint32_t>(s_mod->relocate(disc().menu_system) + OMNI_MENU_PAGE);
    return reachable(page, OMNI_PAGE_SIZE) ? page : 0;
}

template <class Original>
std::int32_t on_update(Original& original, std::uint32_t grid) {
    float px = 0.0f;
    float py = 0.0f;
    omni_grid g{};
    if (!menu_pointer::mouse_leads() || menu_pointer::focused_widget() != grid || !menu_pointer::pointer(px, py)
        || !read_grid(grid, g) || omni_grid_cell_at(&g, px, py, OMNI_GRID_REACH_SHARE) < 0) {
        return original(grid);
    }

    // On an icon: it is the highlighted one, with the game's cursor beep.
    const int pick = omni_grid_cell_at(&g, px, py, OMNI_GRID_PICK_SHARE);
    const int was = peek<std::int32_t>(grid + OMNI_GRID_SELECTED);
    if (pick >= 0 && pick != was) {
        poke<std::int32_t>(grid + OMNI_GRID_SELECTED, pick);
        menu_sound::play_in_menu(G1_MENU_SOUND_CURSOR, peek<std::uint32_t>(grid + OMNI_WIDGET_MOBY));
        if (s_trace && s_traced < kTraceMost) {
            ++s_traced;
            char line[96];
            std::snprintf(line, sizeof line, "Menu grid: the mouse picks cell %d (was %d)", pick, was);
            s_mod->info(line);
        }
    }

    // OpenRAC's d-pad steps toward the icon, hidden from the grid for this call only.
    const gaddr pressed = pad_at(OMNI_PAD_PRESSED_UNMASKED);
    const std::uint32_t buttons = peek<std::uint32_t>(pressed);
    const std::uint32_t kept = buttons & ~kDirections;
    if (kept != buttons) {
        poke<std::uint32_t>(pressed, kept);
    }
    const std::int32_t result = original(grid);
    if (kept != buttons && peek<std::uint32_t>(pressed) == kept) {
        poke<std::uint32_t>(pressed, buttons);
    }
    return result;
}

template <class Original>
std::int32_t on_draw(Original& original, std::uint32_t grid) {
    // The equipped weapon's picture: the game's own rule, the grid's "never" flag off for this call; on the Quick
    // Select's set-up page (where the ring is) on, for every grid there.
    const std::uint32_t flags = peek<std::uint32_t>(grid + OMNI_GRID_FLAGS);
    std::uint32_t drawn_flags = flags;
    if (s_on.equipped_icon) {
        const gaddr page = page_shown();
        drawn_flags = page != 0 && page == s_ring_page ? flags | G1_GRID_NO_FRAME : flags & ~G1_GRID_NO_FRAME;
    }
    if (drawn_flags != flags) {
        poke<std::uint32_t>(grid + OMNI_GRID_FLAGS, drawn_flags);
    }
    // No highlight: a cell no icon has, for this call.
    const bool hide = s_on.highlight_under_mouse && menu_pointer::highlight_hidden(grid);
    const std::int32_t selected = hide ? peek<std::int32_t>(grid + OMNI_GRID_SELECTED) : kNoCell;
    if (hide) {
        poke<std::int32_t>(grid + OMNI_GRID_SELECTED, kNoCell);
    }

    // The highlight square pulses dim and bright by the game's frame count (draw_menu_item_grid: 64 frames). While
    // the mouse picks, a newly highlighted icon starts at its brightest: the count is shown from then for the call
    // (1.2.488; it lit at whatever the pulse was, often dim, and seemed to come late).
    const gaddr counter = s_on.mouse_picks && !hide && menu_pointer::mouse_in_use()
                                  && grid == menu_pointer::focused_widget()
                              ? frame_counter()
                              : 0;
    std::uint32_t frames = 0;
    std::uint32_t shown = 0;
    if (counter != 0) {
        frames = peek<std::uint32_t>(counter);
        const std::int32_t cell = peek<std::int32_t>(grid + OMNI_GRID_SELECTED);
        if (grid != s_pulse_grid || cell != s_pulse_cell) {
            s_pulse_grid = grid;
            s_pulse_cell = cell;
            s_pulse_start = frames;
        }
        shown = frames - s_pulse_start;
        poke<std::uint32_t>(counter, shown);
    }

    const std::int32_t result = original(grid);

    if (counter != 0 && peek<std::uint32_t>(counter) == shown) {
        poke<std::uint32_t>(counter, frames);
    }
    if (hide && peek<std::int32_t>(grid + OMNI_GRID_SELECTED) == kNoCell) {
        poke<std::int32_t>(grid + OMNI_GRID_SELECTED, selected);
    }
    if (drawn_flags != flags && peek<std::uint32_t>(grid + OMNI_GRID_FLAGS) == drawn_flags) {
        poke<std::uint32_t>(grid + OMNI_GRID_FLAGS, flags);
    }
    return result;
}

}  // namespace

bool load(openrac::Mod& mod, Choices& choices, bool trace) {
    if ((choices.mouse_picks || choices.highlight_under_mouse || choices.prompt_hover || choices.prompt_exit_only
         || choices.hit_boxes)
        && !menu_pointer::load(mod)) {
        choices.mouse_picks = choices.highlight_under_mouse = choices.prompt_hover = choices.prompt_exit_only =
            choices.hit_boxes = false;
    }
    if (choices.mouse_picks && !menu_sound::load_in_menus(mod)) {
        mod.warn("Mouse picks grid items directly: the cursor beep is off (no sound call on this disc).");
    }
    s_mod = &mod;
    s_trace = trace;
    s_traced = 0;
    if (choices.mouse_picks) {
        try {
            mod.hook<hp::Menu_ItemGrid_Update>([](auto original, std::uint32_t grid) -> std::int32_t {
                return on_update(original, grid);
            });
        } catch (const openrac::Error& e) {
            mod.warn(std::string("Mouse picks grid items directly: off, ") + e.what());
            choices.mouse_picks = false;
        }
    }
    if (choices.equipped_icon) {
        try {
            mod.hook<hp::Menu_QuickSelect_Draw>([](auto original, std::uint32_t ring) -> std::int32_t {
                s_ring_page = page_shown();
                return original(ring);
            });
        } catch (const openrac::Error& e) {
            mod.warn(std::string("Show the equipped weapon: the Quick Select set-up isn't told apart, ") + e.what());
        }
    }
    if (choices.equipped_icon || choices.highlight_under_mouse) {
        try {
            mod.hook<hp::Menu_ItemGrid_Draw>([](auto original, std::uint32_t grid) -> std::int32_t {
                return on_draw(original, grid);
            });
        } catch (const openrac::Error& e) {
            mod.warn(std::string("Show the equipped weapon, Highlight only under the mouse: off, ") + e.what());
            choices.equipped_icon = choices.highlight_under_mouse = false;
        }
    }
    if (choices.highlight_under_mouse || choices.hit_boxes) {
        menu_pointer::Kind grids;
        grids.function = disc().menu_grid_update;
        grids.item_at = icon_at;
        grids.selected = cell_selected;  // picked in its update (on_update), not by menu_pointer
        menu_pointer::add_kind(grids);
    }
    menu_list::Choices lists;
    lists.picks = choices.mouse_picks;
    lists.highlights = choices.highlight_under_mouse;
    lists.prompts = choices.prompt_hover;
    lists.exit_only = choices.prompt_exit_only;
    lists.kinds = choices.hit_boxes;
    menu_list::load(mod, lists);
    menu_pointer::hide_highlights(choices.highlight_under_mouse);
    menu_pointer::pick_items(choices.mouse_picks);
    if (choices.hit_boxes) {
        menu_pointer::show_hit_boxes();
    }
    s_on = choices;
    return choices.mouse_picks || choices.equipped_icon || choices.highlight_under_mouse || choices.prompt_hover
           || choices.prompt_exit_only || choices.hit_boxes;
}

}  // namespace omni_controls::rac1::menu_grid
