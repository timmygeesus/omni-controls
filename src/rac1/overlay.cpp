// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mod's one on-screen drawing (overlay.h).
#include "rac1/overlay.h"

#include <cstddef>

namespace omni_controls::rac1::overlay {

namespace {
constexpr int kMost = 8;
Drawer s_drawers[kMost] = {};
std::uint32_t s_phases[kMost] = {};
int s_count = 0;

// The phase this frame shows; play for a port before 1.31, which drew in play only.
std::uint32_t phase_of(const openrac_overlay* o) {
    return o->size >= offsetof(openrac_overlay, phase) + sizeof(o->phase) ? o->phase : OPENRAC_OVERLAY_PLAYING;
}

void draw(void* user, const openrac_overlay* o) {
    if (o == nullptr) {
        return;
    }
    const std::uint32_t phase = phase_of(o);
    for (int i = 0; i < s_count; ++i) {
        if ((s_phases[i] & phase) != 0) {
            s_drawers[i](user, o);
        }
    }
}
}  // namespace

void add(Drawer drawer, std::uint32_t phases) {
    for (int i = 0; i < s_count; ++i) {
        if (s_drawers[i] == drawer) {
            s_phases[i] |= phases;
            return;
        }
    }
    if (drawer != nullptr && s_count < kMost) {
        s_phases[s_count] = phases;
        s_drawers[s_count++] = drawer;
    }
}

bool start(openrac::Mod& mod) {
    std::uint32_t phases = 0;
    for (int i = 0; i < s_count; ++i) {
        phases |= s_phases[i];
    }
    if (s_count == 0) {
        return false;
    }
    // In play only: the call every OpenRAC with drawing has. Over menus too: the phases' call (1.31).
    if (phases == OPENRAC_OVERLAY_PLAYING) {
        return mod.on_overlay(draw);
    }
    return mod.on_overlay_phases(draw, nullptr, phases) || mod.on_overlay(draw);
}

}  // namespace omni_controls::rac1::overlay
