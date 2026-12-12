// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Ghost wrench" (Debug). For studying the throw: the thrown wrench flies through
// walls and floors instead of bouncing off them, and debug_view.cpp draws a bright marker on it and
// a trail of where it went, over everything, so it can always be seen.
#ifndef OMNI_RAC1_WRENCH_GHOST_H
#define OMNI_RAC1_WRENCH_GHOST_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::wrench_ghost {

void load(openrac::Mod& mod, openrac::gaddr hero, bool trace);
bool on();

// The level's tick is done (all objects, then Ratchet, have updated): undo a wall bounce, and
// switch off the floor lift for the wrench's next update (objects update before Ratchet).
void end_of_tick();
// Ratchet's update is starting: the floor-lift switch back as the game had it.
void hero_starting();

// Where the wrench has been on this throw (oldest first), for drawing.
struct Trail {
    static constexpr int kMax = 240;
    float points[kMax][3];
    int count = 0;
    bool flying = false;
    int ticks_since = 0;  // ticks since it came back
};
const Trail& trail();

}  // namespace omni_controls::rac1::wrench_ghost

#endif  // OMNI_RAC1_WRENCH_GHOST_H
