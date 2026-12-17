// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Swingshot's targets (swing and grapple points) and the crosshair. One rule, asked by the crosshair's
// colour ("Crosshair turns red on enemies": the Swingshot's turns red on a target) and by later Swingshot
// features.
#ifndef OMNI_RAC1_SWINGSHOT_H
#define OMNI_RAC1_SWINGSHOT_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::swingshot {

// The Swingshot target the crosshair is on, or 0: the one the game's first-person green marker would be on (its
// searches and scorer, k_g1_swing_targets in data/weapons.h), with the crosshair's view as the camera.
openrac::gaddr crosshair_target();

}  // namespace omni_controls::rac1::swingshot

#endif  // OMNI_RAC1_SWINGSHOT_H
