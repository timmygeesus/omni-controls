// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: tags (tags.h).
#include "rac1/tags.h"

namespace omni_controls::rac1::tags {

namespace {

constexpr int kCount = static_cast<int>(Tag::Count);

const char* const k_tag_names[kCount] = {
    "Playing", "OnFoot", "StrafingMode", "PassiveCamera", "PassiveCameraShown", "Aiming", "Strafing", "Backpedalling",
    "Sprinting", "SprintMoves", "StanceMoves", "InQuickSelect", "ControllerReplay",
};

Provider s_providers[kCount] = {};

int index(Tag tag) {
    const int i = static_cast<int>(tag);
    return i >= 0 && i < kCount ? i : -1;
}

}  // namespace

void reset() {
    for (Provider& p : s_providers) {
        p = nullptr;
    }
}

void provide(Tag tag, Provider provider) {
    const int i = index(tag);
    if (i >= 0) {
        s_providers[i] = provider;
    }
}

bool has(Tag tag) {
    const int i = index(tag);
    return i >= 0 && s_providers[i] != nullptr && s_providers[i]();
}

const char* name(Tag tag) {
    const int i = index(tag);
    return i >= 0 ? k_tag_names[i] : "?";
}

}  // namespace omni_controls::rac1::tags
