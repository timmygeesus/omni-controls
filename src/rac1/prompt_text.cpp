// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the prompts say the player's key (prompt_text.h).
#include "rac1/prompt_text.h"

#include <cstdint>
#include <string>

#include "rac1/game_access.h"
#include "rac1/key_bindings.h"
#include "rac1/prompt_words.h"

namespace omni_controls::rac1::prompt_text {

namespace {
using namespace game;

constexpr std::uint32_t kLongest = 127;  // the panel reads 128 bytes at most (func_L00_00237B90)
constexpr int kAskedTicks = 3;           // a prompt's owner asks every tick or two

int s_asked = 0;  // ticks left in which the last asking counts
}  // namespace

void after_level_tick() {
    if (s_asked > 0) {
        --s_asked;
    }
    if (!hero_in_level()) {
        return;
    }
    const gaddr text = level_at(disc().prompt_text);
    // The button's picture first: a prompt, copied this tick (one changed here has it no more).
    if (!valid(text) || peek<char>(text) != prompt_words::kButton) {
        return;
    }
    s_asked = kAskedTicks;
    const std::string key = key_bindings::prompt_key();
    if (key.empty()) {
        return;
    }
    std::string prompt;
    for (std::uint32_t i = 0; i < kLongest; ++i) {
        const char c = peek<char>(text + i);
        if (c == 0) {
            break;
        }
        prompt += c;
    }
    const std::string said = prompt_words::with_key(prompt, key);
    if (said.size() > kLongest) {
        return;
    }
    for (std::uint32_t i = 0; i <= said.size(); ++i) {
        poke<char>(text + i, said.c_str()[i]);
    }
}

bool asked() { return s_asked > 0; }

}  // namespace omni_controls::rac1::prompt_text
