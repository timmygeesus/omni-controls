// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Fix the double glove throw sound" (fix_glove_throw_sound.h).
#include "rac1/fix_glove_throw_sound.h"

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::fix_glove_throw_sound {

namespace {
using namespace game;

bool s_on = false;
constexpr std::uint16_t kThrowSound = 0x1A;
// Moby_PlaySound rejects indices outside the class's byte-sized sound count.
constexpr std::uint16_t kSilentSound = 0xFFFF;
constexpr int kSequence = OMNI_SEQ_STANDING_GLOVE_THROW;

gaddr s_muted[255];  // this advance's muted cues
int s_muted_count = 0;

// The gloves that play sound 0x1A on the hero when releasing the projectile (marked so in the
// weapon table, data/weapons.h).
bool glove_plays_throw_sound(int item) {
    return g1_marked(g1_weapon_by_item(item), G1_MARK_THROW_SOUND);
}
}  // namespace

void load(bool on) {
    s_on = on;
    s_muted_count = 0;
}

bool on() { return s_on; }

bool applies() {
    return s_on && state() == G1_STATE_STANDING_GLOVE_THROW;
}

void before_advance() {
    s_muted_count = 0;
    const gaddr moby = peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY));
    if (!tags::has(tags::Tag::Playing) || !glove_plays_throw_sound(peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)))
        || !valid(moby) || peek<std::uint8_t>(moby + OMNI_MOBY_SEQ) != kSequence
        || peek<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ) != kSequence) {
        return;
    }

    const gaddr cls = peek<std::uint32_t>(moby + OMNI_MOBY_CLASS);
    const gaddr record = valid(cls) ? peek<std::uint32_t>(cls + OMNI_CLASS_SEQS + 4 * kSequence) : 0;
    if (!valid(record)) {
        return;
    }

    const int first = peek<std::uint8_t>(record + OMNI_SEQ_FRAME_COUNT);
    const int count = peek<std::uint8_t>(record + OMNI_SEQ_TRIGGER_COUNT);
    for (int i = 0; i < count; ++i) {
        const gaddr sound = key_word(record, first + i);
        if (valid(sound + 1) && peek<std::uint16_t>(sound) == kThrowSound) {
            poke<std::uint16_t>(sound, kSilentSound);
            s_muted[s_muted_count++] = sound;
        }
    }
}

void after_advance() {
    for (int i = 0; i < s_muted_count; ++i) {
        if (peek<std::uint16_t>(s_muted[i]) == kSilentSound) {
            poke<std::uint16_t>(s_muted[i], kThrowSound);
        }
    }
    s_muted_count = 0;
}

}  // namespace omni_controls::rac1::fix_glove_throw_sound
