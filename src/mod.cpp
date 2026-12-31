// SPDX-License-Identifier: GPL-3.0-or-later
//
// If you'd like to build on Omni Controls, please contact me by opening an issue on this
// repository: https://github.com/timmygeesus/omni-controls
//
// Omni Controls: where OpenRAC enters the mod. Only the first Ratchet & Clank is supported; its
// part lives in src/rac1/.
#include <string>

#include "openrac/mod.hpp"
#include "rac1/game.h"
#include "version.h"

namespace {

void start(openrac::Mod& mod) {
    const std::string game(mod.game());
    if (game != "rac1") {
        throw openrac::Error("Omni Controls is for Ratchet & Clank (rac1) only; this game is " + game);
    }
    omni_controls::rac1::load(mod);
}

}  // namespace

OPENRAC_MOD_CPP(OMNI_CONTROLS_ID, OMNI_CONTROLS_VERSION, start)

// OpenRAC calls it as the program ends.
extern "C" OPENRAC_MOD_EXPORT void openrac_mod_unload(void) { omni_controls::rac1::unload(); }
