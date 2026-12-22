// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mod's own actions and the buttons they are on (owner's rule, 1.2.160: actions,
// not buttons). Each is one of the game's button bits (OMNI_PAD_*, data/memory.h). Code asks for the
// action (opt.buttons.strafe, s_cfg.buttons.stance), never for the button itself, and setting names
// say the action only (1.2.301): the button shows only in a binding setting. These are today's
// buttons; a binding setting (the launcher, or later an in-game menu) would set them in read_options
// (game.cpp), the one place.
//
// The game's own controls (jump, wrench, fire, crouch, Quick Select, look) are G1_BUTTON_* in
// data/memory.h: the mod steers those, it doesn't choose them.
#ifndef OMNI_RAC1_BINDINGS_H
#define OMNI_RAC1_BINDINGS_H

#include <cstdint>

#include "rac1/data/memory.h"

namespace omni_controls::rac1 {

struct Bindings {
    // Strafe: the strafe, and the passive camera with it (its camera, crosshairs, targeting). Also
    // the first half of the strafe wrench throw (Strafe + Wrench).
    std::uint32_t strafe = OMNI_PAD_L2;
    // Shoot: a second fire button, shown to the game as its own (G1_BUTTON_FIRE).
    std::uint32_t shoot = OMNI_PAD_R2;
    // Ready ("Stance" until 1.2.538): the "Crouch" setting's action (Pack jump / Ready), the Ready sprint and pose, and the
    // Stance + Wrench throw. With "Off" it is left to the game, whose crouch it is (today the same
    // button: a binding moving it elsewhere must show the game its crouch button for that part).
    std::uint32_t stance = OMNI_PAD_R1;
    // Swap side: while aiming in the passive camera with "Aiming view" Left/Right, Ratchet moves to the
    // crosshair's other side. Today one of the map's buttons (G1_BUTTONS_MAP): while the setting is
    // on, the game doesn't see it in play, so it no longer opens the map (the map's other one still does).
    std::uint32_t swap_side = OMNI_PAD_R3;
};

}  // namespace omni_controls::rac1

#endif  // OMNI_RAC1_BINDINGS_H
