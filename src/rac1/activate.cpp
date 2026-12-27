// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: Activate (activate.h).
#include "rac1/activate.h"

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/prompt_text.h"

namespace omni_controls::rac1::activate {

namespace {
using namespace game;

bool s_held = false;            // the key was down at the last report
bool s_from_play = false;       // this press of it was made in play, not in a menu
std::uint32_t s_button = 0;     // what this press of it does

// The game shows a prompt or a hint now. While one is up the game's Quick Select button answers it and opens no ring
// (the hero's transitions ask the same word).
// Someone to talk to asks without an owner: known by the text (Npc_TryStartDialog, L00 0x267290).
bool prompt_up() { return peek<std::int32_t>(level_at(disc().help_owner)) != 0 || prompt_text::asked(); }
}  // namespace

std::uint32_t button(bool held, bool in_play) {
    if (held && !s_held) {
        s_from_play = in_play;
        s_button = 0;
        if (hero_in_level()) {
            // In play a prompt; in the Gadgetron vendor's screen the same button leaves it (and says no to "how many").
            if (in_play ? prompt_up() : scene_mode() == G1_GAME_MODE_VENDOR) {
                s_button = G1_BUTTON_QUICK_SELECT;
            }
        }
    }
    s_held = held;
    // Only where it went down: a press made in play does nothing in a menu, and the other way round.
    return held && in_play == s_from_play ? s_button : 0u;
}

bool held_from_play() { return s_held && s_from_play; }

}  // namespace omni_controls::rac1::activate
