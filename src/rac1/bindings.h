// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mod's own actions and the buttons they are on (owner's rule, 1.2.160: actions,
// not buttons). Each is one of the game's button bits (OMNI_PAD_*, data/memory.h). Code asks for the
// action (opt.buttons.strafe, s_cfg.buttons.r1_action), never for the button itself. These are
// today's buttons; a keybind setting would set them in read_options (game.cpp), the one place.
//
// The game's own controls (jump, wrench, fire, crouch, Quick Select, look) are G1_BUTTON_* in
// data/memory.h: the mod steers those, it doesn't choose them.
#ifndef OMNI_RAC1_BINDINGS_H
#define OMNI_RAC1_BINDINGS_H

#include <cstdint>

#include "rac1/data/memory.h"

namespace omni_controls::rac1 {

struct Bindings {
    // The strafe, and the lock-strafe mode with it (its camera, crosshairs, targeting). Also the
    // first half of the quick throw (strafe button + the wrench button).
    std::uint32_t strafe = OMNI_PAD_L2;
    // "R2 shoots": a second fire button, shown to the game as its own (G1_BUTTON_FIRE).
    std::uint32_t shoot = OMNI_PAD_R2;
    // The "R1 button" setting's action (pack jump / combo), the R1 sprint, and the R1 + Square throw
    // (this button + the wrench button). With "Crouch" it is left to the game, whose crouch it is.
    std::uint32_t r1_action = OMNI_PAD_R1;
};

}  // namespace omni_controls::rac1

#endif  // OMNI_RAC1_BINDINGS_H
