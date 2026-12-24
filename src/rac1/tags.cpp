// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: tags (tags.h).
#include "rac1/tags.h"

namespace omni_controls::rac1::tags {

namespace {

constexpr int kCount = static_cast<int>(Tag::Count);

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

}  // namespace omni_controls::rac1::tags
