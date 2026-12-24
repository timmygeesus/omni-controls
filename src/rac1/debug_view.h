// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: on-screen debug views (Debug section of the settings), drawn over the game.
//   Aim laser:  in the strafe mode, a thin line from where the shot leaves to where it is aimed, with a
//               ball at each end: red for guns, yellow for the wrench in hand, a green ball otherwise.
//   Info panel: a small box with Ratchet's state, speed, stick and what the mod just did.
//   Shapes:     wire spheres and lines in the level, set once a level tick (set_spheres, set_lines):
//               the Hit spheres view (Suck Cannon shots, enemies' bounding spheres) and the Suck
//               Cannon pull cone (suck_cone.h).
#ifndef OMNI_RAC1_DEBUG_VIEW_H
#define OMNI_RAC1_DEBUG_VIEW_H

#include <cmath>
#include <cstdint>
#include <string>

#include "openrac/mod.hpp"
#include "rac1/move/angles.h"

namespace omni_controls::rac1::debug_view {

//   Browser labels: one line each for the demo browser (demo_idle.cpp) and the crosshair browser
//               (crosshair.cpp), naming what they show.
// Adds its drawer to the mod's overlay (overlay.h) if any view is on.
bool load(openrac::Mod& mod, bool aim_laser, bool info_panel, bool labels, bool shapes);
// The overlay was refused (an OpenRAC with no on-screen drawing): every view off, with a warning if any was on.
void no_overlay(openrac::Mod& mod);

// The hit spheres to draw (Hit spheres view), set once a level tick; the last set stays until the next.
// Drawn as three rings of dots round its centre (level and the two upright ones). kSphereTested places a ring, evenly
// round, may be marked hidden (`hidden`, by who makes the sphere); each dot takes the nearest place's answer.
constexpr int kSphereRingDots = 40;
constexpr int kSphereTested = 8;
struct Sphere {
    float centre[3];
    float radius;
    std::uint32_t rgba;
    std::uint32_t hidden = 0;  // bit ring * kSphereTested + place: behind the level or an object, not drawn
};
// Where on ring `ring` (0-2) a point `turn` of the way round (0-1) is in the level: one place for the drawing and the
// hiding test.
inline void sphere_point(const Sphere& s, int ring, float turn, float out[3]) {
    const float a = OMNI_TURN * turn;
    out[0] = s.centre[0];
    out[1] = s.centre[1];
    out[2] = s.centre[2];
    out[ring] += std::cos(a) * s.radius;
    out[(ring + 1) % 3] += std::sin(a) * s.radius;
}
constexpr int kSphereMax = 128;
void set_spheres(const Sphere* spheres, int count);

// The lines to draw (dotted), set once a level tick; the last set stays until the next.
struct Line {
    float from[3];
    float to[3];
    std::uint32_t rgba;
};
constexpr int kLineMax = 256;
void set_lines(const Line* lines, int count);

// The info panel's text for this tick (one line per '\n'); game.cpp sets it each hero tick.
void set_panel(const std::string& text);

// A browser's line (empty: none), drawn under the info panel in this order.
enum Label { kDemoLabel, kCrosshairLabel, kLabelCount };
void set_label(Label which, const std::string& text);

}  // namespace omni_controls::rac1::debug_view

#endif  // OMNI_RAC1_DEBUG_VIEW_H
