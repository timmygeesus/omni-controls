// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mouse in the game's menus (menu_pointer.h says what and why).
#include "rac1/menu_pointer.h"

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/move/pad.h"
#include "rac1/overlay.h"

namespace omni_controls::rac1::menu_pointer {

namespace {
using namespace game;

// How long the mouse leads after it last moved or clicked, in the port's input ticks: OpenRAC's mouse queues at
// most four presses, one every other tick, so its last step toward an item lands within 8 (assumed from its code;
// a few spare).
constexpr std::uint32_t kLeadTicks = 12;
constexpr std::uint32_t kDirections = OMNI_PAD_UP | OMNI_PAD_RIGHT | OMNI_PAD_DOWN | OMNI_PAD_LEFT;
// The buttons a menu's items answer: the d-pad and Cross. (Triangle, going back, is never held back.)
constexpr std::uint32_t kItemButtons = kDirections | OMNI_PAD_CROSS;
constexpr int kMostKinds = 8;
constexpr int kMostTicks = 4;

struct Known {
    void* function = nullptr;  // the port's function for the game's function of this kind
    Kind kind;
};

openrac::Mod* s_mod = nullptr;
Known s_kinds[kMostKinds];
int s_kind_count = 0;
void (*s_ticks[kMostTicks])() = {};
int s_tick_count = 0;
bool s_hide = false;
bool s_pick = false;

// This input tick's state.
bool s_have = false;
std::uint32_t s_tick = 0;
bool s_open = false;
gaddr s_page = 0;
gaddr s_focus = 0;
bool s_usable = false;
float s_px = 0.0f;
float s_py = 0.0f;
bool s_leads = false;
bool s_on_prompt = false;
// Kept from tick to tick.
bool s_led = false;              // the mouse has moved or clicked since load
std::uint32_t s_lead_tick = 0;   // the input tick it last did
bool s_in_use = false;           // it did, in a menu, after the last key or controller press
gaddr s_pointed_widget = 0;      // the widget and item the pointer was on at the last pick's look
int s_pointed_item = -1;
std::uint32_t s_held = 0;        // kItemButtons held in last tick's report
std::uint32_t s_held_back = 0;   // buttons hidden from the report until they are let go

void refresh() {
    const openrac::Input in = s_mod->input();
    if (s_have && in.tick() == s_tick) {
        return;
    }
    s_have = true;
    s_tick = in.tick();

    const int mode = s_mod->loaded_level() >= 0 ? peek<std::int32_t>(level_at(disc().cinematic_mode))
                                                : peek<std::int32_t>(disc().boot_mode);
    s_open = mode == G1_GAME_MODE_MENU;
    s_page = s_open ? peek<std::uint32_t>(s_mod->relocate(disc().menu_system) + OMNI_MENU_PAGE) : 0;
    // OpenRAC makes some pages and widgets in room of its own past main memory (its pause Video page, mods' pages):
    // `reachable`, not `valid` (1.2.496).
    if (!reachable(s_page, OMNI_PAGE_SIZE)) {
        s_page = 0;
    }
    // The focus this tick is the one asked for, if any (OpenRAC's mouse asks for the widget under the pointer before
    // the mod's turn; the game moves it after the widgets' updates, before they are drawn). 1.2.487: with the old one
    // taken, the new box drew a tick unlit.
    const gaddr pending = s_page != 0 ? peek<std::uint32_t>(s_page + OMNI_PAGE_PENDING) : 0;
    s_focus = reachable(pending, OMNI_WIDGET_SIZE) ? pending
              : s_page != 0                         ? peek<std::uint32_t>(s_page + OMNI_PAGE_FOCUS)
                                                    : 0;
    if (!reachable(s_focus, OMNI_WIDGET_SIZE)) {
        s_focus = 0;
    }

    s_usable = in.has_pointer() && in.pointer_inside() && in.focused() && !in.overlay() && !in.captured();
    s_px = in.pointer_x() * G1_SCREEN_2D_WIDTH;
    s_py = in.pointer_y() * G1_SCREEN_2D_HEIGHT;
    if (in.mouse_dx() != 0.0f || in.mouse_dy() != 0.0f || in.raw().mouse_pressed != 0) {
        s_led = true;
        s_lead_tick = s_tick;
        s_in_use = s_in_use || s_open;
    }
    s_leads = s_led && s_tick - s_lead_tick <= kLeadTicks;
    if (!s_open) {
        s_in_use = false;  // the menu opens again with its highlight shown
    }
}

const Known* find_kind(gaddr widget, int* number = nullptr) {
    if (!reachable(widget, OMNI_WIDGET_SIZE)) {
        return nullptr;
    }
    void* const update = reinterpret_cast<void*>(s_mod->function_at<void (*)()>(peek<std::uint32_t>(widget)));
    void* const draw = reinterpret_cast<void*>(
        s_mod->function_at<void (*)()>(peek<std::uint32_t>(widget + OMNI_WIDGET_DRAW)));
    for (int i = 0; i < s_kind_count; ++i) {
        void* const own = s_kinds[i].kind.by_draw ? draw : update;
        if (own != nullptr && s_kinds[i].function == own) {
            if (number != nullptr) {
                *number = i;
            }
            return &s_kinds[i];
        }
    }
    return nullptr;
}

// The item of `widget` (a known kind) the pointer is on, -1 for none or no usable pointer.
int item_under(const Known& known, gaddr widget) {
    return s_usable ? known.kind.item_at(widget, s_px, s_py) : -1;
}

// The focused widget with the pointer off its highlighted item (while the mouse is in use).
bool off_item(gaddr widget) {
    if (!s_in_use || !s_open || widget == 0 || widget != s_focus) {
        return false;
    }
    const Known* const known = find_kind(widget);
    if (known == nullptr) {
        return false;
    }
    const int item = item_under(*known, widget);
    return item < 0 || item != known->kind.selected(widget);
}

// "Mouse picks menu items directly": true while the mouse leads in a focused widget the mod picks in (then the d-pad's
// presses are OpenRAC's: its steps toward the item, or, where it can't read the items, as the save list, its
// stepping by the mouse's motion).
bool pick(bool click) {
    if (!s_pick || !s_leads || s_focus == 0) {
        return false;
    }
    const Known* const known = find_kind(s_focus);
    if (known == nullptr || known->kind.pick == nullptr) {
        return false;
    }
    // The item is picked when the pointer comes onto it, or clicks it: not again each tick while it rests there
    // (1.2.496: on OpenRAC's pause Video page, picking the last row shown scrolls the rows up under a resting pointer,
    // so it kept scrolling).
    const int item = item_under(*known, s_focus);
    const bool came = s_focus != s_pointed_widget || item != s_pointed_item;
    s_pointed_widget = s_focus;
    s_pointed_item = item;
    if (item >= 0 && (came || click) && item != known->kind.selected(s_focus)) {
        known->kind.pick(s_focus, item);
    }
    return true;
}

// The pad report before the game reads it (OpenRAC's own mouse has pressed its buttons into it already).
void on_report(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 2 || s_mod == nullptr) {
        return;
    }
    refresh();
    const unsigned word = static_cast<unsigned>(report[0]) | (static_cast<unsigned>(report[1]) << 8);
    std::uint32_t held = 0;
    for (std::uint32_t bit = 1; bit <= OMNI_PAD_LEFT; bit <<= 1) {
        if ((kItemButtons & bit) != 0 && (word & omni_pad_raw_bits(bit)) == 0) {
            held |= bit;
        }
    }
    const std::uint32_t pressed = held & ~s_held;
    s_held = held;
    s_held_back &= held;
    if (!s_open) {
        s_held_back = 0;
        s_on_prompt = false;
        for (int i = 0; i < s_tick_count; ++i) {
            s_ticks[i]();
        }
        return;
    }

    const bool picked = pick((pressed & OMNI_PAD_CROSS) != 0);
    s_on_prompt = false;
    for (int i = 0; i < s_tick_count; ++i) {
        s_ticks[i]();
    }
    if (picked) {
        s_held_back |= pressed & kDirections;  // OpenRAC's steps toward the item, already there
    }
    if (s_pick && s_leads) {
        // The mouse never steps sideways in a menu (1.2.493): over a widget whose rows it can't read, OpenRAC's mouse
        // turns its motion into d-pad presses, and on the pause Video page Left and Right change the setting. A click
        // (Cross) moves a setting on instead.
        s_held_back |= pressed & (OMNI_PAD_LEFT | OMNI_PAD_RIGHT);
    }
    if (pressed != 0) {
        if (!s_leads) {
            // A key or the controller: it ends the mouse's turn; with no highlight shown, it only shows it.
            if (highlight_hidden(s_focus)) {
                s_held_back |= pressed;
            }
            s_in_use = false;
        } else if (s_hide && !s_on_prompt && off_item(s_focus)) {
            s_held_back |= pressed & OMNI_PAD_CROSS;  // a click off the items takes nothing
        }
    }
    const unsigned released = omni_pad_raw_bits(s_held_back);
    report[0] = static_cast<std::uint8_t>(report[0] | (released & 0xFFu));
    report[1] = static_cast<std::uint8_t>(report[1] | (released >> 8));
}

}  // namespace

bool load(openrac::Mod& mod) {
    if (s_mod != nullptr) {
        return true;
    }
    if (!mod.has_input() || mod.api().input == nullptr) {
        mod.warn("The mouse in the menus: off, this OpenRAC doesn't say where the pointer is.");
        return false;
    }
    s_mod = &mod;
    mod.on_pad([](int port, std::uint8_t* report, int size) { on_report(port, report, size); });
    return true;
}

int add_kind(const Kind& kind) {
    if (s_mod == nullptr || kind.function == nullptr || kind.item_at == nullptr || kind.selected == nullptr
        || s_kind_count >= kMostKinds) {
        return -1;
    }
    void* const function = reinterpret_cast<void*>(s_mod->function<void (*)()>(kind.function));
    if (function == nullptr) {
        return -1;
    }
    s_kinds[s_kind_count] = Known{function, kind};
    return s_kind_count++;
}

int kind_of(std::uint32_t widget) {
    int number = -1;
    return find_kind(widget, &number) != nullptr ? number : -1;
}

void hide_highlights(bool on) { s_hide = on; }

void pick_items(bool on) { s_pick = on; }

void on_tick(void (*each)()) {
    if (each != nullptr && s_tick_count < kMostTicks) {
        s_ticks[s_tick_count++] = each;
    }
}

void pointer_on_prompt(bool on) { s_on_prompt = on; }

namespace {

constexpr float kOverlayHeight = 448.0f;
constexpr float kSample = 3.0f;  // the hit areas drawn as squares this many 2D pixels apart

// The menus' 2D screen (512 x 416, the game's 4:3 picture, as the pointer is given) on the overlay's picture (512 x
// 448 across the whole frame: wider than 4:3 on a wide window, where the game's picture sits in its middle).
struct ToOverlay {
    float sx = 1.0f;  // overlay units across per 2D pixel
    float ox = 0.0f;  // the 4:3 picture's left edge
    float sy = kOverlayHeight / G1_SCREEN_2D_HEIGHT;
    float x(float v) const { return ox + v * sx; }
    float y(float v) const { return v * sy; }
};

ToOverlay to_overlay(const openrac_overlay* o) {
    ToOverlay t;
    const float aspect = openrac::overlay_has_images(o) ? o->aspect : 0.0f;
    if (aspect > 0.0f) {
        t.sx = (4.0f / 3.0f) / aspect;
        t.ox = 0.5f * G1_SCREEN_2D_WIDTH * (1.0f - t.sx);
    }
    return t;
}

void outline(const openrac_overlay* o, const ToOverlay& t, float x, float y, float w, float h, std::uint32_t rgba) {
    const float l = t.x(x), r = t.x(x + w), top = t.y(y), bottom = t.y(y + h);
    o->rect(o->context, l, top, r - l, 1.0f, rgba);
    o->rect(o->context, l, bottom - 1.0f, r - l, 1.0f, rgba);
    o->rect(o->context, l, top, 1.0f, bottom - top, rgba);
    o->rect(o->context, r - 1.0f, top, 1.0f, bottom - top, rgba);
}

void draw_hit_boxes(void*, const openrac_overlay* o) {
    if (o == nullptr || o->rect == nullptr || s_mod == nullptr || !s_open || s_page == 0) {
        return;
    }
    const ToOverlay t = to_overlay(o);
    for (int i = 0; i < OMNI_PAGE_WIDGET_COUNT; ++i) {
        const gaddr widget = peek<std::uint32_t>(s_page + OMNI_PAGE_WIDGETS + 4u * static_cast<gaddr>(i));
        if (!reachable(widget, OMNI_WIDGET_SIZE)) {
            continue;
        }
        const float x = static_cast<float>(peek<std::int32_t>(widget + OMNI_WIDGET_RECT));
        const float y = static_cast<float>(peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 4));
        const float w = static_cast<float>(peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 8));
        const float h = static_cast<float>(peek<std::int32_t>(widget + OMNI_WIDGET_RECT + 12));
        if (w <= 0.0f || h <= 0.0f || w > G1_SCREEN_2D_WIDTH || h > G1_SCREEN_2D_HEIGHT) {
            continue;
        }
        outline(o, t, x, y, w, h, widget == s_focus ? 0xFFFF00C0u : 0xFFFFFF60u);
        const Known* const known = find_kind(widget);
        if (known == nullptr) {
            continue;
        }
        const int selected = known->kind.selected(widget);
        for (float py = y; py < y + h; py += kSample) {
            for (float px = x; px < x + w; px += kSample) {
                const int item = known->kind.item_at(widget, px + 0.5f * kSample, py + 0.5f * kSample);
                if (item < 0) {
                    continue;
                }
                const std::uint32_t rgba = item == selected ? 0x00FF0070u : (item & 1) != 0 ? 0x3080FF50u : 0xFF40C050u;
                o->rect(o->context, t.x(px), t.y(py), kSample * t.sx, kSample * t.sy, rgba);
            }
        }
    }
    if (s_usable) {
        o->rect(o->context, t.x(s_px) - 6.0f, t.y(s_py) - 0.5f, 12.0f, 1.0f, 0xFF0000FFu);
        o->rect(o->context, t.x(s_px) - 0.5f, t.y(s_py) - 6.0f, 1.0f, 12.0f, 0xFF0000FFu);
    }
}

}  // namespace

void show_hit_boxes() { overlay::add(draw_hit_boxes, OPENRAC_OVERLAY_MENU); }  // over the pause menu (1.2.494: it asked for play only and never drew)

bool menu_open() {
    refresh();
    return s_open;
}

std::uint32_t focused_widget() {
    refresh();
    return s_focus;
}

std::uint32_t page_shown() {
    refresh();
    return s_page;
}

bool pointer(float& px, float& py) {
    refresh();
    px = s_px;
    py = s_py;
    return s_usable;
}

bool mouse_leads() {
    refresh();
    return s_leads;
}

bool mouse_in_use() {
    refresh();
    return s_in_use;
}

bool highlight_hidden(std::uint32_t widget) {
    refresh();
    if (!s_hide) {
        return false;
    }
    const Known* const known = find_kind(widget);
    return known != nullptr && known->kind.hides && off_item(widget);
}

}  // namespace omni_controls::rac1::menu_pointer
