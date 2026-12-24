// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: letting go of the wrench, shared by the Strafe and Stance throws (wrench_throw.h).
#include "rac1/wrench_throw.h"

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"
#include "rac1/move/wrench.h"

namespace omni_controls::rac1::wrench_throw {

namespace {

using game::hero_at;
using game::pad_at;
using game::peek;
using game::poke;
using openrac::gaddr;

// His real state while the game is shown another.
struct Fake {
    bool on = false;
    int shown = 0, state = 0, timer = 0, mode = 0;
    std::uint8_t flag = 0, hidden = 0;
};
Fake s_fake;

gaddr s_press_at = 0;             // the history slot a press was added to (0: none)
std::uint32_t s_press_bits = 0;   // ...and its buttons
std::uint32_t s_look_hidden = 0;  // the look buttons hidden for a swing's throw

}  // namespace

void reset() {
    s_fake = Fake{};
    s_press_at = 0;
    s_press_bits = 0;
    s_look_hidden = 0;
}

bool coming() {
    return !omni_wrench_in_hand(peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)), peek<int32_t>(hero_at(OMNI_HERO_ITEM_STATE)),
                                peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY)));
}

bool flying() {
    const std::uint32_t moby = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    return !coming() && moby != 0 && peek<std::uint8_t>(moby + OMNI_MOBY_STATE) != 0;
}

void show(int state, int mode, int timer) {
    s_fake.on = true;
    s_fake.shown = state;
    s_fake.state = peek<int32_t>(hero_at(OMNI_HERO_STATE));
    s_fake.timer = peek<int32_t>(hero_at(OMNI_HERO_STATE_TIMER));
    s_fake.mode = peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE));
    s_fake.flag = peek<std::uint8_t>(hero_at(OMNI_HERO_ITEM_FLAG));
    s_fake.hidden = peek<std::uint8_t>(hero_at(OMNI_HERO_HIDDEN));
    poke<int32_t>(hero_at(OMNI_HERO_STATE), state);
    if (mode >= 0) {
        poke<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE), mode);
    }
    if (timer >= 0) {
        poke<int32_t>(hero_at(OMNI_HERO_STATE_TIMER), timer);
    }
}

void press_newest(std::uint32_t bits) {
    s_press_bits = bits;
    s_press_at = game::ring_buttons(game::ring_slot(1));
    poke<std::uint32_t>(s_press_at, peek<std::uint32_t>(s_press_at) | bits);
}

void launch(bool standing, bool swing) {
    // The look state's throw (its timer past its 20 ticks), or in a swing the look state's release.
    show(swing ? G1_STATE_LOOK_RELEASE_WAIT : G1_STATE_LOOK, standing ? G1_MODE_IDLE : -1, 1000);
    // In a swing, with the look buttons hidden, the look release sends him to idle after the throw.
    if (swing) {
        const std::uint32_t held = peek<std::uint32_t>(pad_at(OMNI_PAD_HELD));
        s_look_hidden = held & G1_BUTTONS_LOOK;
        poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), held & ~s_look_hidden);
    }
    poke<std::uint8_t>(hero_at(OMNI_HERO_ITEM_FLAG), 1);  // so the look state sets no animation
    poke<std::uint8_t>(hero_at(OMNI_HERO_HIDDEN), 0);
    // The game takes the item's button within 7 polls: shown in the newest, in case it waited longer.
    std::uint32_t bits = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MASK));
    if (bits == 0) {
        bits = G1_BUTTON_WRENCH;
    }
    press_newest(bits);
}

void put_back() {
    lock_cam::throw_aim_end();  // (both throws' aims: lock_cam keeps what it changed)
    if (!s_fake.on) {
        return;
    }
    s_fake.on = false;
    // A state the game has entered since stays.
    if (peek<int32_t>(hero_at(OMNI_HERO_STATE)) == s_fake.shown) {
        poke<int32_t>(hero_at(OMNI_HERO_STATE), s_fake.state);
        poke<int32_t>(hero_at(OMNI_HERO_STATE_TIMER), s_fake.timer);
        poke<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE), s_fake.mode);
    }
    poke<std::uint8_t>(hero_at(OMNI_HERO_ITEM_FLAG), s_fake.flag);
    poke<std::uint8_t>(hero_at(OMNI_HERO_HIDDEN), s_fake.hidden);
}

void take_press() {
    if (s_press_at != 0) {
        poke<std::uint32_t>(s_press_at, peek<std::uint32_t>(s_press_at) & ~s_press_bits);
        s_press_at = 0;
    }
}

std::uint32_t take_hidden_look() {
    const std::uint32_t bits = s_look_hidden;
    s_look_hidden = 0;
    return bits;
}

}  // namespace omni_controls::rac1::wrench_throw
