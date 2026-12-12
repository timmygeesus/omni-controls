// SPDX-License-Identifier: GPL-3.0-or-later
//
// The throw swing, implemented in throw_swing.cpp: when the wrench is thrown without the game's
// own throw (L2 + Square), Ratchet's upper body plays his first wrench swing while his legs keep
// running, strafing or jumping.
#ifndef G1_UYA_MOVEMENT_THROW_SWING_H
#define G1_UYA_MOVEMENT_THROW_SWING_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::throw_swing {

// Takes a callback after each game tick. keep_head keeps his head facing ahead during the swing.
void load(openrac::Mod& mod, bool keep_head, bool trace);

}  // namespace omni_controls::rac1::throw_swing

#endif  // G1_UYA_MOVEMENT_THROW_SWING_H
