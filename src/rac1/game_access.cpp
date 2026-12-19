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
#endif

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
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

bool valid(gaddr at) {
    return at != 0 && at < 0x02000000u;
}

// Whether `size` bytes at game address `at` are mapped in this process, read and write. The marker's records lie
// on its draw callback's stack, past the 32 MB of main memory the mod usually reads (1.2.243: `valid` refused
// them, so 1.2.241-1.2.242 never saw one); Windows says whether the port maps them. Linux: main memory only.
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
#else
    return false;
#endif
}

gaddr hero_at(std::uint32_t field) { return s_disc->hero + field; }
gaddr pad_at(std::uint32_t field) { return s_disc->pad + field; }
gaddr level_at(std::uint32_t address) { return s_mod->relocate_level(0, address); }
float game_float(std::uint32_t address) { return peek<float>(s_mod->relocate(address)); }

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

int ring_slot(int back) { return omni_pad_ring_slot(peek<int16_t>(pad_at(OMNI_PAD_HIST_IDX)), back); }
gaddr ring_buttons(int slot) { return pad_at(OMNI_PAD_HIST_BTN + 4 * slot); }

gaddr key_word(gaddr seq_record, int index) { return seq_record + OMNI_SEQ_FRAMES + 4 * index; }

}  // namespace omni_controls::rac1::game
