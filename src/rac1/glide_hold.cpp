// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the pack glide needs Jump held (glide_hold.h).
#include "rac1/glide_hold.h"

#include <cstdint>

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"

namespace omni_controls::rac1::glide_hold {

using game::pad_at;
using game::peek;

namespace {

float s_need = 0.0f;       // the settings, seconds (0: off)
float s_gap = 0.0f;
float s_held = 0.0f;       // Jump held without a break for this long, seconds (0: not held)
float s_since = 1000.0f;   // since Jump's newest press began, seconds
bool s_fast = false;       // that press followed the one before it within s_gap

}  // namespace

void set(float hold, float mash_gap) {
    s_need = hold > 0.0f ? hold : 0.0f;
    s_gap = mash_gap > 0.0f ? mash_gap : 0.0f;
}

void after_pad_poll(float dt) {
    // The player's own button, before the game's masks (the Quick Select, cutscenes).
    const bool held = (peek<std::uint32_t>(pad_at(OMNI_PAD_RAW_HELD)) & G1_BUTTON_JUMP) != 0;
    if (s_since < 1000.0f) {
        s_since += dt;
    }
    if (!held) {
        s_held = 0.0f;
        return;
    }
    if (s_held == 0.0f) {
        // A new press: a fast tap when the one before it began within the gap.
        s_fast = s_since < s_gap;
        s_since = 0.0f;
    }
    s_held += dt;
}

bool refuse(int asked) {
    return s_need > 0.0f && asked == G1_STATE_PACK_GLIDE && s_fast && s_held > 0.0f && s_held < s_need;
}

}  // namespace omni_controls::rac1::glide_hold
