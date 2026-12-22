// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Shoot" (r2_shoot.h).
#include "rac1/r2_shoot.h"

#include "rac1/data/memory.h"
#include "rac1/game_access.h"
#include "rac1/move/pad.h"
#include "rac1/move/strafe.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::r2_shoot {

namespace {
using namespace game;
bool s_on = false;
std::uint32_t s_shoot = 0;  // the shoot action's button
}  // namespace

void load(bool on, std::uint32_t shoot_button) {
    s_on = on;
    s_shoot = shoot_button;
}

// In play, the shoot button becomes the fire button in every copy the hero code reads (the menus
// read the _unmasked copies, which keep it). The fire button's press and release come from the
// remapped buttons (omni_remap_button), and the shoot button's pressure goes to the fire button's.
void after_pad_poll() {
    // Wherever Fire works what is in his hand (game_access.h): the one rule. Until 1.2.575 it was a list of control
    // modes here, without the one he is in while he steers the Visibomb Gun's missile, so Shoot fired it but couldn't
    // set it off.
    if (!s_on || !tags::has(tags::Tag::Playing) || !fire_works_his_item()) {
        return;
    }

    const std::uint32_t latched = peek<std::uint32_t>(pad_at(OMNI_PAD_LATCHED));
    const omni_pad_copies in{
        peek<std::uint32_t>(pad_at(OMNI_PAD_HELD)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_PRESSED)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RELEASED)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RAW_HELD)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RAW_PRESSED)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_RAW_RELEASED)),
    };
    const omni_pad_copies out = omni_remap_button(
        in,
        peek<std::uint32_t>(pad_at(OMNI_PAD_PREV_HELD)),
        peek<std::uint32_t>(pad_at(OMNI_PAD_PREV_RAW_HELD)),
        peek<int16_t>(pad_at(OMNI_PAD_PRESS_LOCK)) != 0 ? 1 : 0, s_shoot, G1_BUTTON_FIRE
    );
    poke<std::uint32_t>(pad_at(OMNI_PAD_HELD), out.held);
    poke<std::uint32_t>(pad_at(OMNI_PAD_PRESSED), out.pressed);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RELEASED), out.released);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RAW_HELD), out.raw_held);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RAW_PRESSED), out.raw_pressed);
    poke<std::uint32_t>(pad_at(OMNI_PAD_RAW_RELEASED), out.raw_released);
    // The latched copy is next poll's previous held (Pad_ProcessReport 0x217F84 -> +0x1AC). The game takes it before
    // the Quick Select's mask (pad mode 2: held keeps only Start and Select), so a button held through the mask stays
    // held, not pressed again next poll. The buttons the mask took out of held are kept in it (Shoot as the fire
    // button, as everywhere else here).
    // (Until 1.2.507 it was the masked held: Triangle looked pressed again after each masked poll, the ring opened
    // anew, and its quarter-second tap window let him move: "moves briefly, stops", over and over.)
    const std::uint32_t masked_out = latched & ~in.held;
    const std::uint32_t kept = (masked_out & ~s_shoot) | ((masked_out & s_shoot) != 0 ? static_cast<std::uint32_t>(G1_BUTTON_FIRE) : 0u);
    poke<std::uint32_t>(pad_at(OMNI_PAD_LATCHED), out.held | kept);

    // The newest poll of the press history holds this poll's presses: a shoot press there becomes
    // the fire button's, when it is pressed now.
    const gaddr slot = ring_buttons(ring_slot(1));
    const std::uint32_t pressed = peek<std::uint32_t>(slot);
    if (pressed & s_shoot) {
        poke<std::uint32_t>(slot, (pressed & ~s_shoot) | (out.pressed & G1_BUTTON_FIRE));
    }

    // The shoot button's pressure goes to the fire button's (R2 analog 15 to Circle 9), where known.
    const int from = omni_pad_pressure_slot(s_shoot), to = omni_pad_pressure_slot(G1_BUTTON_FIRE);
    if (from >= 0 && to >= 0) {
        const float shoot = peek<float>(pad_at(OMNI_PAD_ANALOG + 4 * from));
        if (shoot > peek<float>(pad_at(OMNI_PAD_ANALOG + 4 * to))) {
            poke<float>(pad_at(OMNI_PAD_ANALOG + 4 * to), shoot);
        }
        poke<float>(pad_at(OMNI_PAD_ANALOG + 4 * from), 0.0f);
    }
}

}  // namespace omni_controls::rac1::r2_shoot
