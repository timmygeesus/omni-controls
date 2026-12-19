// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the game's menu text lists and save list under the mouse (menu_list.h says what and why).
#include "rac1/menu_list.h"

#include <cstdint>

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/menu_pointer.h"
#include "rac1/menu_sound.h"
#include "rac1/move/menu_list.h"

namespace omni_controls::rac1::menu_list {

namespace {
using namespace game;

constexpr int kMostDraws = 2;        // the lists' drawings: render_localized_ui_entry_list, draw_menu_text_list
constexpr int kMostPromptRows = 8;   // a prompt box's rows the mod lights at most
constexpr int kMostTrimmed = 4;      // prompt boxes the mod has cut down at once
// The prompts a click does itself: left out of prompt boxes while the mouse is in use.
constexpr std::int16_t kClickPrompts[] = {G1_TEXT_PROMPT_TOGGLE, G1_TEXT_PROMPT_EQUIP, G1_TEXT_PROMPT_SELECT,
                                          G1_TEXT_PROMPT_SELECT_FILE};

openrac::Mod* s_mod = nullptr;
Choices s_on;
int s_kind = -1;      // the lists' kind in menu_pointer
gaddr s_flagged = 0;  // the list the mod gave the "no highlight" flag, 0 none
std::uint32_t s_draws[kMostDraws] = {};  // the draw functions (game addresses) lists were seen with
int s_draw_count = 0;
// The prompt box lit now, 0 none, its lit row and what it had before.
gaddr s_lit = 0;
int s_lit_row = -1;
int s_lit_rows = 0;
std::int16_t s_lit_actions[kMostPromptRows] = {};
// The prompt boxes cut down now, and their rows as the game had them.
struct Trimmed {
    gaddr box = 0;
    int rows = 0;
    std::uint8_t bytes[kMostPromptRows * OMNI_LIST_ITEM_SIZE] = {};
};
Trimmed s_trimmed[kMostTrimmed];
int s_trimmed_count = 0;

// List widget `list` as the game lays it out; false where it can't be read.
bool read_list(gaddr list, omni_list& l) {
    // OpenRAC keeps some lists' rows in room of its own past main memory (the pause Options list with its Video item,
    // 1.2.492: `valid` refused them, so the mouse took nothing there).
    const gaddr items = peek<std::uint32_t>(list + OMNI_LIST_ITEMS);
    if (!reachable(items, OMNI_LIST_ITEM_SIZE)) {
        return false;
    }
    l.x = peek<std::int32_t>(list + OMNI_WIDGET_RECT);
    l.y = peek<std::int32_t>(list + OMNI_WIDGET_RECT + 4);
    l.w = peek<std::int32_t>(list + OMNI_WIDGET_RECT + 8);
    l.h = peek<std::int32_t>(list + OMNI_WIDGET_RECT + 12);
    l.flags = peek<std::int32_t>(list + OMNI_LIST_FLAGS);
    l.count = 0;
    for (gaddr item = items; l.count < OMNI_LIST_MOST_ROWS && reachable(item, OMNI_LIST_ITEM_SIZE);
         item += OMNI_LIST_ITEM_SIZE) {
        if (peek<std::int16_t>(item + OMNI_LIST_ITEM_TEXT) == 0) {
            return true;
        }
        l.two_lines[l.count++] = peek<std::int16_t>(item + OMNI_LIST_ITEM_SUBTEXT) != 0 ? 1 : 0;
    }
    return false;  // no end: not a list
}

gaddr item_of(gaddr list, int row) {
    return peek<std::uint32_t>(list + OMNI_LIST_ITEMS) + static_cast<gaddr>(row) * OMNI_LIST_ITEM_SIZE;
}

int row_at(std::uint32_t list, float px, float py) {
    omni_list l{};
    return read_list(list, l) ? omni_list_row_at(&l, static_cast<int>(px), static_cast<int>(py)) : -1;
}

int row_selected(std::uint32_t list) { return peek<std::int32_t>(list + OMNI_LIST_SELECTED); }

void pick_row(std::uint32_t list, int row) {
    poke<std::int32_t>(list + OMNI_LIST_SELECTED, row);
    menu_sound::play_in_menu(G1_MENU_SOUND_CURSOR, peek<std::uint32_t>(list + OMNI_WIDGET_MOBY));
}

// The lists of things on or off and of settings: `Size` bytes a row.
template <int Size>
int setting_rows(gaddr widget) {
    const gaddr items = peek<std::uint32_t>(widget + OMNI_SETTINGS_ITEMS);
    if (!reachable(items, Size)) {
        return 0;
    }
    for (int n = 0; n < OMNI_SETTINGS_MOST_ROWS && reachable(items + static_cast<gaddr>(n) * Size, Size); ++n) {
        if (peek<std::int32_t>(items + static_cast<gaddr>(n) * Size) == 0) {
            return n;
        }
    }
    return 0;  // no end: not such a list
}

template <int Size>
int setting_at(std::uint32_t widget, float px, float py) {
    return omni_settings_row_at(peek<std::int32_t>(widget + OMNI_WIDGET_RECT),
                                peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 4),
                                peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 8),
                                peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 12), setting_rows<Size>(widget),
                                static_cast<int>(px), static_cast<int>(py));
}

int setting_selected(std::uint32_t widget) { return peek<std::int32_t>(widget + OMNI_SETTINGS_SELECTED); }

void pick_setting(std::uint32_t widget, int row) {
    poke<std::int32_t>(widget + OMNI_SETTINGS_SELECTED, row);
    menu_sound::play_in_menu(G1_MENU_SOUND_CURSOR, peek<std::uint32_t>(widget + OMNI_WIDGET_MOBY));
}

// The save list: the chosen save is the game's memcard_selected_slot, which its update copies to the widget.
int slot_at(std::uint32_t widget, float px, float py) {
    const int pal = disc().pal_mode != 0 ? peek<std::int32_t>(s_mod->relocate(disc().pal_mode)) : 0;
    return omni_save_slot_at(peek<std::int32_t>(widget + OMNI_WIDGET_RECT), peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 4),
                             peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 8),
                             peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 12), pal != 0, static_cast<int>(px),
                             static_cast<int>(py));
}

int slot_selected(std::uint32_t) { return peek<std::int32_t>(s_mod->relocate(disc().memcard_slot)); }

void pick_slot(std::uint32_t, int slot) { poke<std::int32_t>(s_mod->relocate(disc().memcard_slot), slot); }

void set_flag(gaddr list, bool on) {
    const std::uint32_t flags = peek<std::uint32_t>(list + OMNI_LIST_FLAGS);
    poke<std::uint32_t>(list + OMNI_LIST_FLAGS, on ? flags | G1_LIST_NO_HIGHLIGHT : flags & ~G1_LIST_NO_HIGHLIGHT);
}

// The "no highlight" flag on the focused list while its highlight is hidden.
void flag_focused(gaddr focus) {
    const gaddr wanted = s_kind >= 0 && menu_pointer::kind_of(focus) == s_kind && menu_pointer::highlight_hidden(focus)
                             ? focus
                             : 0;
    if (wanted == s_flagged) {
        return;
    }
    if (s_flagged != 0) {
        set_flag(s_flagged, false);
        s_flagged = 0;
    }
    // A list the game itself shows without a highlight keeps its flag: only the mod's own is taken off.
    if (wanted != 0 && (peek<std::uint32_t>(wanted + OMNI_LIST_FLAGS) & G1_LIST_NO_HIGHLIGHT) == 0) {
        set_flag(wanted, true);
        s_flagged = wanted;
    }
}

// No fading: every row of `list` but the lit one has its fade cleared, and the lit one is full at once (1.2.486: it
// faded in over the game's few frames, a lag under the mouse).
void set_fades(gaddr list, gaddr focus) {
    omni_list l{};
    if (!read_list(list, l)) {
        return;
    }
    const int lit = list == focus && !menu_pointer::highlight_hidden(list) ? row_selected(list) : -1;
    for (int row = 0; row < l.count; ++row) {
        poke<std::int16_t>(item_of(list, row) + OMNI_LIST_ITEM_FADE,
                           static_cast<std::int16_t>(row == lit ? G1_LIST_FADE_FULL : 0));
    }
}

void learn_draw(gaddr list) {
    const std::uint32_t draw = peek<std::uint32_t>(list + OMNI_WIDGET_DRAW);
    for (int i = 0; i < s_draw_count; ++i) {
        if (s_draws[i] == draw) {
            return;
        }
    }
    if (s_draw_count < kMostDraws) {
        s_draws[s_draw_count++] = draw;
    }
}

bool list_drawn(gaddr widget) {
    const std::uint32_t draw = peek<std::uint32_t>(widget + OMNI_WIDGET_DRAW);
    for (int i = 0; i < s_draw_count; ++i) {
        if (s_draws[i] == draw) {
            return true;
        }
    }
    return false;
}

// The prompt box lit now goes back to how the game had it.
void unlight() {
    if (s_lit == 0) {
        return;
    }
    for (int row = 0; row < s_lit_rows; ++row) {
        const gaddr item = item_of(s_lit, row);
        poke<std::int16_t>(item + OMNI_LIST_ITEM_ACTION, s_lit_actions[row]);
        poke<std::int16_t>(item + OMNI_LIST_ITEM_FADE, 0);
    }
    set_flag(s_lit, true);
    s_lit = 0;
    s_lit_row = -1;
}

void light(gaddr box, int rows, int row) {
    if (box != s_lit) {
        unlight();
        s_lit = box;
        s_lit_rows = rows < kMostPromptRows ? rows : kMostPromptRows;
        for (int r = 0; r < s_lit_rows; ++r) {
            const gaddr item = item_of(box, r);
            s_lit_actions[r] = peek<std::int16_t>(item + OMNI_LIST_ITEM_ACTION);
            if (s_lit_actions[r] == 0) {
                poke<std::int16_t>(item + OMNI_LIST_ITEM_ACTION, static_cast<std::int16_t>(G1_LIST_ACTION_SHOWN));
            }
        }
        set_flag(box, false);
    }
    s_lit_row = row;
    for (int r = 0; r < s_lit_rows; ++r) {
        poke<std::int16_t>(item_of(box, r) + OMNI_LIST_ITEM_FADE,
                           static_cast<std::int16_t>(r == row ? G1_LIST_FADE_FULL : 0));
    }
}

bool click_text(std::int16_t text) {
    for (const std::int16_t each : kClickPrompts) {
        if (text == each) {
            return true;
        }
    }
    return false;
}

bool click_prompt(gaddr item) { return click_text(peek<std::int16_t>(item + OMNI_LIST_ITEM_TEXT)); }

int trimmed_index(gaddr box) {
    for (int i = 0; i < s_trimmed_count; ++i) {
        if (s_trimmed[i].box == box) {
            return i;
        }
    }
    return -1;
}

// A prompt box of the page: a widget the lists' drawing draws, not a list, with "no highlight" (or lit by the mod).
bool prompt_box(gaddr widget) {
    return list_drawn(widget) && menu_pointer::kind_of(widget) != s_kind
           && (widget == s_lit || trimmed_index(widget) >= 0
               || (peek<std::uint32_t>(widget + OMNI_LIST_FLAGS) & G1_LIST_NO_HIGHLIGHT) != 0);
}

// The box, as the game has it, has a click's prompt beside some other: worth cutting down.
bool worth_trimming(gaddr box) {
    omni_list l{};
    if (!read_list(box, l) || l.count < 2 || l.count > kMostPromptRows) {
        return false;
    }
    int clicks = 0;
    for (int row = 0; row < l.count; ++row) {
        clicks += click_prompt(item_of(box, row)) ? 1 : 0;
    }
    return clicks > 0 && clicks < l.count;
}

void untrim(int i) {
    const Trimmed& t = s_trimmed[i];
    const gaddr items = peek<std::uint32_t>(t.box + OMNI_LIST_ITEMS);
    for (int b = 0; b < t.rows * OMNI_LIST_ITEM_SIZE; ++b) {
        poke<std::uint8_t>(items + static_cast<gaddr>(b), t.bytes[b]);
    }
    s_trimmed[i] = s_trimmed[--s_trimmed_count];
}

void trim(gaddr box) {
    omni_list l{};
    if (s_trimmed_count >= kMostTrimmed || !read_list(box, l)) {
        return;
    }
    Trimmed& t = s_trimmed[s_trimmed_count++];
    t.box = box;
    t.rows = l.count;
    const gaddr items = peek<std::uint32_t>(box + OMNI_LIST_ITEMS);
    for (int b = 0; b < t.rows * OMNI_LIST_ITEM_SIZE; ++b) {
        t.bytes[b] = peek<std::uint8_t>(items + static_cast<gaddr>(b));
    }
    int kept = 0;
    for (int row = 0; row < t.rows; ++row) {
        const std::uint8_t* const from = t.bytes + row * OMNI_LIST_ITEM_SIZE;
        if (click_text(static_cast<std::int16_t>(from[OMNI_LIST_ITEM_TEXT] | (from[OMNI_LIST_ITEM_TEXT + 1] << 8)))) {
            continue;
        }
        for (int b = 0; b < OMNI_LIST_ITEM_SIZE; ++b) {
            poke<std::uint8_t>(items + static_cast<gaddr>(kept * OMNI_LIST_ITEM_SIZE + b), from[b]);
        }
        ++kept;
    }
    poke<std::int16_t>(item_of(box, kept) + OMNI_LIST_ITEM_TEXT, 0);  // the list ends after the rows kept
}

// The page's prompt boxes cut down while the mouse is in use, and put back otherwise.
void trim_prompts(gaddr page, bool in_use) {
    gaddr wanted[kMostTrimmed] = {};
    int wanted_count = 0;
    for (int i = 0; in_use && page != 0 && i < OMNI_PAGE_WIDGET_COUNT && wanted_count < kMostTrimmed; ++i) {
        const gaddr widget = peek<std::uint32_t>(page + OMNI_PAGE_WIDGETS + 4u * static_cast<gaddr>(i));
        if (reachable(widget, OMNI_WIDGET_SIZE) && prompt_box(widget) && (trimmed_index(widget) >= 0 || worth_trimming(widget))) {
            wanted[wanted_count++] = widget;
        }
    }
    bool same = wanted_count == s_trimmed_count;
    for (int i = 0; same && i < wanted_count; ++i) {
        same = trimmed_index(wanted[i]) >= 0;
    }
    if (same) {
        return;
    }
    unlight();  // its saved rows would be the ones moved
    while (s_trimmed_count > 0) {
        untrim(s_trimmed_count - 1);
    }
    for (int i = 0; i < wanted_count; ++i) {
        trim(wanted[i]);
    }
}

// Each input tick, in the pad report before the game reads it.
void watch() {
    const gaddr page = menu_pointer::page_shown();
    const gaddr focus = menu_pointer::focused_widget();
    if (s_on.exit_only) {
        trim_prompts(menu_pointer::menu_open() ? page : 0, menu_pointer::mouse_in_use());
    }
    if (s_on.highlights) {
        flag_focused(focus);
    }

    float px = 0.0f;
    float py = 0.0f;
    const bool usable = menu_pointer::pointer(px, py);
    const bool in_use = menu_pointer::mouse_in_use();
    gaddr box = 0;
    int box_rows = 0;
    int box_row = -1;
    for (int i = 0; page != 0 && i < OMNI_PAGE_WIDGET_COUNT; ++i) {
        const gaddr widget = peek<std::uint32_t>(page + OMNI_PAGE_WIDGETS + 4u * static_cast<gaddr>(i));
        if (!reachable(widget, OMNI_WIDGET_SIZE)) {
            continue;
        }
        if (s_kind >= 0 && menu_pointer::kind_of(widget) == s_kind) {
            learn_draw(widget);
            if (s_on.highlights && in_use) {
                set_fades(widget, focus);
            }
            continue;
        }
        if (!s_on.prompts || box != 0 || !usable || !list_drawn(widget)
            || (widget != s_lit && (peek<std::uint32_t>(widget + OMNI_LIST_FLAGS) & G1_LIST_NO_HIGHLIGHT) == 0)) {
            continue;
        }
        omni_list l{};
        const int row = read_list(widget, l) ? omni_list_row_at(&l, static_cast<int>(px), static_cast<int>(py)) : -1;
        if (row >= 0) {
            box = widget;
            box_rows = l.count;
            box_row = row;
        }
    }
    if (box == 0) {
        unlight();
    } else if (box != s_lit || box_row != s_lit_row) {
        light(box, box_rows, box_row);
    }
    menu_pointer::pointer_on_prompt(box != 0);
}

}  // namespace

void load(openrac::Mod& mod, const Choices& choices) {
    s_mod = &mod;
    s_on = choices;
    if (choices.picks || choices.highlights || choices.kinds) {
        menu_pointer::Kind list;
        list.function = disc().menu_list_update;
        list.item_at = row_at;
        list.selected = row_selected;
        list.pick = choices.picks ? pick_row : nullptr;
        s_kind = menu_pointer::add_kind(list);
        // The lists of things on or off and of settings (the pause menu's options, 1.2.490): their draws read the
        // highlighted row straight, with no flag or fade to hide it, so the last row picked stays lit.
        struct SettingsKind {
            const char* function;
            menu_pointer::ItemAt item_at;
        };
        const SettingsKind settings[] = {
            {disc().menu_toggle_update, setting_at<OMNI_TOGGLE_ITEM_SIZE>},
            {disc().menu_setting_update, setting_at<OMNI_SETTING_ITEM_SIZE>},
        };
        for (const SettingsKind& each : settings) {
            if (each.function == nullptr) {
                continue;
            }
            menu_pointer::Kind kind;
            kind.function = each.function;
            kind.item_at = each.item_at;
            kind.selected = setting_selected;
            kind.pick = choices.picks ? pick_setting : nullptr;
            kind.hides = false;
            menu_pointer::add_kind(kind);
        }
        if (disc().memcard_slot != 0) {
            menu_pointer::Kind saves;
            saves.function = disc().menu_save_draw;
            saves.by_draw = true;
            saves.item_at = slot_at;
            saves.selected = slot_selected;
            saves.pick = choices.picks ? pick_slot : nullptr;
            saves.hides = false;  // its frame is drawn by the game's own test
            menu_pointer::add_kind(saves);
        }
    }
    if ((choices.prompts || choices.exit_only) && s_kind < 0) {
        // Prompt boxes are told apart by the lists' drawing, learnt from the lists.
        menu_pointer::Kind list;
        list.function = disc().menu_list_update;
        list.item_at = row_at;
        list.selected = row_selected;
        list.hides = false;
        s_kind = menu_pointer::add_kind(list);
    }
    if (choices.highlights || choices.prompts || choices.exit_only) {
        menu_pointer::on_tick(watch);
    }
}

}  // namespace omni_controls::rac1::menu_list
