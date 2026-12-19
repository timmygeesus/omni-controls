// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Pause the classic hyperstrike turn" (fix_hyperstrike_turn.h).
#include "rac1/fix_hyperstrike_turn.h"

#include <algorithm>

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::fix_hyperstrike_turn {

namespace {
using namespace game;
bool s_on = false;
float s_recovery = 0.0f;  // seconds of the turn's fade-in left after the slam
constexpr float kRecoverySeconds = 0.18f;
}  // namespace

void load(bool on) {
    s_on = on;
    s_recovery = 0.0f;
}

// Feed the game zero horizontal stick turn during the slam, then fade the gain back in.
float turn_scale(gaddr cam) {
    if (!s_on) {
        return 1.0f;
    }
    if (tags::has(tags::Tag::PassiveCameraShown) || !tags::has(tags::Tag::Playing) || !valid(cam)
        || cam != peek<std::uint32_t>(level_at(disc().follow_cam))
        || peek<int16_t>(cam + OMNI_CAMERA_KIND) != 0) {
        s_recovery = 0.0f;
        return 1.0f;
    }
    if (state() == G1_STATE_WRENCH_SLAM) {
        s_recovery = kRecoverySeconds;
        return 0.0f;
    }
    s_recovery = std::max(0.0f, s_recovery - read_tick().ft);
    return 1.0f - s_recovery / kRecoverySeconds;
}

}  // namespace omni_controls::rac1::fix_hyperstrike_turn
