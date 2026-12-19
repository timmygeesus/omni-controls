// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Fix the repeated glove empty sound" (fix_glove_empty_sound.h).
#include "rac1/fix_glove_empty_sound.h"

#include <cstdint>

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::fix_glove_empty_sound {

namespace {
using namespace game;

bool s_on = false;
bool s_hold_clicked = false;  // this hold has had its one click (while the glove is out)
bool s_hidden = false;        // the fire bit is hidden from the pad's held copy for this tick's transitions
std::uint32_t s_held_before = 0;

// The item in hand goes through the gloves' fire case and has no ammo (the game's ammo table, by item id).
bool empty_glove() {
    const int item = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    if (!g1_marked(g1_weapon_by_item(item), G1_MARK_GLOVE_FIRE)) {
        return false;
    }
    const gaddr ammo = disc().weapon_ammo;
    return ammo != 0 && peek<std::int32_t>(ammo + 4u * static_cast<std::uint32_t>(item)) <= 0;
}

// The glove's last empty click (its sound 0, 0x2291A0) is still playing: the guns' empty case asks this of the
// slot it kept (0x228F80 -> 0x28EB98) and stays quiet till it ends; the gloves' keeps no slot, so the slots are
// searched for it. Disc's slots not known: never.
bool click_playing() {
    const gaddr slots = disc().sound_slots;
    const gaddr glove = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (slots == 0 || glove == 0) {
        return false;
    }
    for (int i = 0; i < OMNI_SOUND_SLOT_MOST; ++i) {
        const gaddr s = slots + OMNI_SOUND_SLOT_SIZE * static_cast<std::uint32_t>(i);
        const int state = peek<std::uint8_t>(s + OMNI_SOUND_SLOT_STATE);
        if ((state == 1 || state == 2) && peek<std::uint32_t>(s + OMNI_SOUND_SLOT_MOBY) == glove
            && peek<std::int16_t>(s + OMNI_SOUND_SLOT_SOUND) == G1_GLOVE_EMPTY_SOUND) {
            return true;
        }
    }
    return false;
}

void use_up_presses(std::uint32_t mask) {
    for (int back = 1; back <= OMNI_PAD_HIST_LEN; ++back) {
        const gaddr slot = ring_buttons(ring_slot(back));
        const std::uint32_t buttons = peek<std::uint32_t>(slot);
        if (buttons & mask) {
            poke<std::uint32_t>(slot, buttons & ~mask);
        }
    }
}

void hide_held(std::uint32_t held, std::uint32_t mask) {
    s_held_before = held;
    poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), held & ~mask);
    s_hidden = true;
}
}  // namespace

void load(bool on) {
    s_on = on;
    s_hold_clicked = false;
    s_hidden = false;
}

void before_transitions() {
    s_hidden = false;
    if (!s_on || !tags::has(tags::Tag::Playing) || !empty_glove()) {
        s_hold_clicked = false;
        return;
    }
    const std::uint32_t mask = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MASK));
    const std::uint32_t held = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD));
    if (mask != 0 && click_playing()) {
        use_up_presses(mask);  // as the Blaster: no new click till the last one ends (1.2.222)
        if (held & mask) {
            hide_held(held, mask);
        }
        return;
    }
    if (mask == 0 || (held & mask) == 0) {
        s_hold_clicked = false;  // let go: the next hold may click once
        return;
    }
    const omni_tick tick = read_tick();
    const int out = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_OUT_TICKS));
    if (out <= omni_g1_ticks(G1_GLOVE_HELD_FIRE_FROM, &tick)) {
        s_hold_clicked = false;  // a glove just come out: its held fire is still to come
        return;
    }
    if (out >= omni_g1_ticks(G1_GLOVE_HELD_FIRE_UNTIL, &tick)) {
        return;  // past the held-fire ticks: the game fires on presses only
    }
    if (!s_hold_clicked) {
        s_hold_clicked = true;  // this tick clicks, once
        return;
    }
    hide_held(held, mask);
}

void after_transitions() {
    if (s_hidden) {
        const std::uint32_t mask = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MASK));
        if (peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)) == (s_held_before & ~mask)) {
            poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), s_held_before);
        }
        s_hidden = false;
    }
    if (!s_on || !tags::has(tags::Tag::Playing) || !empty_glove()) {
        return;
    }
    const std::uint32_t mask = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MASK));
    if (mask == 0) {
        return;
    }
    for (int back = 1; back <= OMNI_PAD_HIST_LEN; ++back) {
        const gaddr slot = ring_buttons(ring_slot(back));
        const std::uint32_t buttons = peek<std::uint32_t>(slot);
        if (buttons & mask) {
            poke<std::uint32_t>(slot, buttons & ~mask);  // used up: its empty sound has played once
            s_hold_clicked = true;                       // and the hold that follows it has had its click
        }
    }
}

}  // namespace omni_controls::rac1::fix_glove_empty_sound