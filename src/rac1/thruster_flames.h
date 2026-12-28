// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Thruster-Pack flames in a late double jump" (thruster_double_jump_flame). The Thruster-Pack's two
// flames (class 167, thruster_pack_flame_update, L00 0x2B5488) burn in a double jump until the jump is past its
// top (hero +0x41E), and leave their smoke and sparks only while they burn at full size. A jump is "past its top"
// from the first tick his upward speed is under 0.001, and nothing takes that back. A double jump begun while he
// already falls starts with a downward speed that its lift takes a few ticks to turn round: the jump is marked
// past its top at once, while its whole rise is still to come, so the flames grow for 2 ticks, shrink for 8 and
// make no smoke. Begun while he still rises, the same jump burns and smokes all the way up.
//
// The change is to the flames alone: for their update only, a double jump is not past its top while its lift still
// pushes (its first G1_DOUBLE_JUMP_LIFT_TICKS ticks) or while he rises. The game's own mark is put back after each
// flame's update, so his movement, gravity and camera are vanilla.
#ifndef OMNI_RAC1_THRUSTER_FLAMES_H
#define OMNI_RAC1_THRUSTER_FLAMES_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::thruster_flames {

// The settings pass: whether it is on. At the start it also takes the flames' update (connect.h).
void load(openrac::Mod& mod, bool on);

}  // namespace omni_controls::rac1::thruster_flames

#endif  // OMNI_RAC1_THRUSTER_FLAMES_H
