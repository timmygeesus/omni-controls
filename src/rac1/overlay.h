// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mod's one on-screen drawing. OpenRAC gives a mod one overlay callback (on_overlay); every part
// that draws on screen (the debug views, the R.Y.N.O.'s markers) adds its drawer while loading, and start() takes
// the callback once, after all of them, calling each drawer every frame in the order they were added. A drawer says
// in which phases it draws (OPENRAC_OVERLAY_PLAYING, _MENU: OpenRAC draws a mod's overlay only in play unless asked,
// 1.2.494).
#include <cstdint>

#ifndef OMNI_RAC1_OVERLAY_H
#define OMNI_RAC1_OVERLAY_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::overlay {

using Drawer = void (*)(void* user, const openrac_overlay* o);

// During load: draw with `drawer` each frame of the phases `phases` (once start() has taken the callback).
void add(Drawer drawer, std::uint32_t phases = OPENRAC_OVERLAY_PLAYING);

// After every part has loaded: takes the mod's overlay callback when some part added a drawer. False when none
// did, or OpenRAC refused (an older OpenRAC with no on-screen drawing).
bool start(openrac::Mod& mod);

}  // namespace omni_controls::rac1::overlay

#endif  // OMNI_RAC1_OVERLAY_H
