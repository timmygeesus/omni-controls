// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the player's Strafe input (strafe_input.h says what and how).
#include "rac1/strafe_input.h"

#include <string>

#include "rac1/connect.h"
#include "rac1/move/pad.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::strafe_input {

namespace {

openrac::Mod* s_mod = nullptr;
int s_bit = -1;         // the button's bit in the report's first two bytes (0 = pressed)
bool s_toggle = false;  // Strafing on Toggle (else Hold)
bool s_trace = false;
bool s_asked = false;   // strafing asked
bool s_was = false;     // the real button last report

void set_toggle(bool on, const char* why) {
    if (on != s_asked && s_trace) {
        s_mod->info(std::string("Strafe toggle: ") + (on ? "on" : "off") + why);
    }
    s_asked = on;
}

void on_report(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 2 || s_bit < 0) {
        return;
    }
    const unsigned word = static_cast<unsigned>(report[0]) | (static_cast<unsigned>(report[1]) << 8);
    const bool down = ((word >> s_bit) & 1u) == 0;
    const bool pressed = down && !s_was;
    s_was = down;
    if (!s_toggle) {
        s_asked = down;
        return;
    }
    if (!tags::has(tags::Tag::Playing)) {
        set_toggle(false, " (out of play)");
        return;
    }
    if (pressed && tags::has(tags::Tag::OnFoot)) {
        set_toggle(!s_asked, "");
    }
}

}  // namespace

void load(openrac::Mod& mod, std::uint32_t button, bool toggle, bool trace, bool on) {
    s_mod = &mod;
    s_trace = trace;
    const int bit = on ? omni_pad_raw_bit(button) : -1;  // (-1: its reports are left alone, asked() stays false)
    if (!on) {
        s_asked = false;
    }
    if (connect::first()) {
        s_asked = false;
        s_was = false;
        mod.on_pad(on_report);
    } else if (toggle != s_toggle || bit != s_bit) {
        s_asked = false;  // a new way or button, while playing: strafing starts off (Hold: the next report says)
    }
    s_bit = bit;
    s_toggle = toggle;
}

bool asked() { return s_asked; }

}  // namespace omni_controls::rac1::strafe_input
