// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: reading and writing the game (game_access.h).
#include "rac1/game_access.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>  // VirtualQuery: whether a record past main memory is mapped (`reachable`)
#undef near  // windows.h's old macros
#undef far
#elif defined(__linux__)
#include <cstdio>  // /proc/self/maps: the same question
#endif

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/move/pad.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::game {

namespace {
openrac::Mod* s_mod = nullptr;
const omni_disc* s_disc = nullptr;
}  // namespace

void bind(openrac::Mod& mod, const omni_disc& disc) {
    s_mod = &mod;
    s_disc = &disc;
}

openrac::Mod& mod() { return *s_mod; }
const omni_disc& disc() { return *s_disc; }


// Whether `size` bytes at game address `at` are mapped in this process, read and write. The marker's records lie
// on its draw callback's stack, past the 32 MB of main memory the mod usually reads (1.2.243: `valid` refused
// them, so 1.2.241-1.2.242 never saw one); the system says whether the port maps them (Linux and Android: the
// process's own list of its memory, 1.2.621). Any other system: main memory only.
bool reachable(gaddr at, std::uint32_t size) {
    if (at == 0) {
        return false;
    }
    if (valid(at) && valid(at + size - 1u)) {
        return true;
    }
#ifdef _WIN32
    const auto* p = static_cast<const char*>(mod().memory().pointer(at));
    // The last region the system said is mapped, read and write: most asks fall in it (1.2.495: a menu list in
    // OpenRAC's own room asked the system for every row, every hit test, which lagged the pause Options page).
    static const char* s_region_start = nullptr;
    static const char* s_region_end = nullptr;
    if (p >= s_region_start && p + size <= s_region_end) {
        return true;
    }
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(p, &info, sizeof info) != sizeof info || info.State != MEM_COMMIT) {
        return false;
    }
    if ((info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) == 0 || (info.Protect & PAGE_GUARD) != 0) {
        return false;
    }
    const char* end = static_cast<const char*>(info.BaseAddress) + info.RegionSize;
    s_region_start = static_cast<const char*>(info.BaseAddress);
    s_region_end = end;
    return p + size <= end;
#elif defined(__linux__)
    const auto p = reinterpret_cast<std::uintptr_t>(mod().memory().pointer(at));
    // The last region found, as above.
    static std::uintptr_t s_region_start = 0;
    static std::uintptr_t s_region_end = 0;
    if (p >= s_region_start && p + size <= s_region_end) {
        return true;
    }
    std::FILE* maps = std::fopen("/proc/self/maps", "r");
    if (maps == nullptr) {
        return false;
    }
    // One region a line, lowest first: "start-end rwxp ...". Neighbours that are both read and write count as one.
    std::uintptr_t start = 0, end = 0;
    char line[512];
    while (std::fgets(line, sizeof line, maps) != nullptr) {
        unsigned long long from = 0, to = 0;
        char allowed[5] = {};
        if (std::sscanf(line, "%llx-%llx %4s", &from, &to, allowed) != 3 || allowed[0] != 'r' || allowed[1] != 'w') {
            continue;  // (the rest of a line too long for `line` lands here too)
        }
        if (from != end) {
            if (p < end) {
                break;  // past it: the region before was the last that could hold it
            }
            start = static_cast<std::uintptr_t>(from);
        }
        end = static_cast<std::uintptr_t>(to);
    }
    std::fclose(maps);
    if (p < start || p >= end) {
        return false;
    }
    s_region_start = start;
    s_region_end = end;
    return p + size <= end;
#else
    return false;
#endif
}

gaddr hero_at(std::uint32_t field) { return s_disc->hero + field; }
gaddr pad_at(std::uint32_t field) { return s_disc->pad + field; }
gaddr ready_item() {
    const gaddr item = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    return valid(item) && peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_STATE)) == G1_ITEM_READY ? item : 0;
}
gaddr level_at(std::uint32_t address) { return s_mod->relocate_level(0, address); }
float game_float(std::uint32_t address) { return peek<float>(s_mod->relocate(address)); }

bool deleted(gaddr moby) {
    const std::uint8_t state = peek<std::uint8_t>(moby + OMNI_MOBY_STATE);
    return state == G1_MOBY_STATE_DELETED || state == G1_MOBY_STATE_DELETING;
}

bool hero_in_level() {
    return s_mod->loaded_level() >= 0 && peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)) != 0;
}

int scene_mode() {
    return peek<std::int32_t>(level_at(s_disc->game_mode));
}

omni_tick read_tick() {
    omni_tick t;
    t.ft = game_float(s_disc->frame_time);
    t.ft2 = game_float(s_disc->frame_time_sq);
    t.fs2 = game_float(s_disc->frame_scale_sq);
    t.fs = game_float(s_disc->frame_scale);
    const bool sane = t.ft > 0.01f && t.ft < 0.04f && t.ft2 > 0.0f && t.fs2 > 0.0f && t.fs > 0.5f
                      && t.fs < 2.0f;
    return sane ? t : omni_tick_ntsc();
}

bool on_controller() {
    if (tags::has(tags::Tag::ControllerReplay)) {
        return true;
    }
    int kind = OPENRAC_HOOK_UNKNOWN;
    s_mod->button_label(OPENRAC_PAD_CROSS, &kind);
    return kind != OPENRAC_BUTTONS_KEYS;
}

int state() { return peek<int32_t>(hero_at(OMNI_HERO_STATE)); }
bool running_state(int st) { return st == G1_STATE_RUN || st == G1_STATE_RUN_WADING; }
int control_mode() { return peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)); }

bool on_foot_mode(int mode) {
    static const int kFoot[] = {G1_MODE_IDLE, G1_MODE_RUN,    G1_MODE_FALL,              G1_MODE_JUMP,
                                G1_MODE_LAND, G1_MODE_ATTACK, G1_MODE_ITEM_RELEASE_WAIT, G1_MODE_CROUCH};
    for (int m : kFoot) {
        if (m == mode) {
            return true;
        }
    }
    return false;
}

bool fire_works_his_item() {
    // On the Swingshot's line it hangs on while Fire is held (Shoot not being Fire there, he fell); on a rail
    // the item in his hand fires too (hero_wrench_and_grapple.c). Steering a shot, his control mode is the game's "no
    // control", which it also uses for scenes and for standing still: his state tells them apart (weapons.h).
    const int mode = control_mode();
    return on_foot_mode(mode) || mode == G1_MODE_GRAPPLE || mode == G1_MODE_SWING || mode == G1_MODE_GRIND
           || g1_steers_shot(state());
}

int ring_slot(int back) { return omni_pad_ring_slot(peek<int16_t>(pad_at(OMNI_PAD_HIST_IDX)), back); }
gaddr ring_buttons(int slot) { return pad_at(OMNI_PAD_HIST_BTN + 4 * slot); }

gaddr key_word(gaddr seq_record, int index) { return seq_record + OMNI_SEQ_FRAMES + 4 * index; }

}  // namespace omni_controls::rac1::game
