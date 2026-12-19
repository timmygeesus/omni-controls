// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: Strafe as a toggle (strafe_toggle.h says what and how).
#include "rac1/strafe_toggle.h"

#include <string>

#include "rac1/move/pad.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::strafe_toggle {

namespace {

openrac::Mod* s_mod = nullptr;
int s_bit = -1;          // the button's bit in the report's first two bytes (0 = pressed)
bool s_trace = false;
bool s_on = false;       // the toggle
bool s_was = false;      // the real button last report

void set(bool on, const char* why) {
    if (on != s_on && s_trace) {
        s_mod->info(std::string("Strafe toggle: ") + (on ? "on" : "off") + why);
    }
    s_on = on;
}

void on_report(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 2 || s_bit < 0) {
        return;
    }
    const unsigned word = static_cast<unsigned>(report[0]) | (static_cast<unsigned>(report[1]) << 8);
    const bool down = ((word >> s_bit) & 1u) == 0;
    const bool pressed = down && !s_was;
    s_was = down;
    if (!tags::has(tags::Tag::Playing)) {
        set(false, " (out of play)");
        return;
    }
    if (!tags::has(tags::Tag::OnFoot)) {
        return;  // the button is the game's here; the toggle waits
    }
    if (pressed) {
        set(!s_on, "");
    }
    const unsigned mask = 1u << s_bit;
    const unsigned shown = s_on ? (word & ~mask) : (word | mask);
    report[0] = static_cast<std::uint8_t>(shown & 0xFFu);
    report[1] = static_cast<std::uint8_t>((shown >> 8) & 0xFFu);
}

}  // namespace

void load(openrac::Mod& mod, std::uint32_t button, bool trace) {
    s_mod = &mod;
    s_bit = omni_pad_raw_bit(button);
    s_trace = trace;
    s_on = false;
    s_was = false;
    mod.on_pad(on_report);
}

}  // namespace omni_controls::rac1::strafe_toggle
