// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the movement stick's modern response (stick_response.h says what and why).
#include "rac1/stick_response.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "rac1/connect.h"
#include "rac1/game_access.h"
#include "rac1/stick_shape.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::stick_response {

namespace {

// The push under which Ratchet stays still: 15% of the stick's travel (a common modern dead zone;
// Rift Apart's isn't measured, but it walks him at 38%).
constexpr float kDeadZone = 0.15f;

openrac::Mod* s_mod = nullptr;
bool s_on = false;  // the setting (its pad callback taken whatever it is, connect.h)
bool s_trace = false;
int s_traced = 0;

void on_report(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 6) {
        return;
    }
    if (!game::on_controller()) {  // (a controller replay counts as a controller)
        return;
    }
    float sx = 0.0f, sy = 0.0f;
    const float length = stick_shape::player_push(report[4], report[5], sx, sy);
    const float push = length <= kDeadZone ? 0.0f : std::fmin(1.0f, (length - kDeadZone) / (1.0f - kDeadZone));
    // The way as a unit length, so the game reads the push itself at any angle (1.2.537: on the square,
    // a diagonal read 1.41 times a straight push).
    const float way = std::sqrt(sx * sx + sy * sy);
    if (way > 0.0f) {
        sx /= way;
        sy /= way;
    }
    const std::uint8_t bx = stick_shape::game_byte_at_least(sx * push), by = stick_shape::game_byte_at_least(-sy * push);
    if (s_trace && push > 0.0f && s_traced < 400 && ++s_traced % 20 == 0) {
        char line[160];
        std::snprintf(line, sizeof line, "Movement stick: OpenRAC's bytes %u %u = a push of %.2f, sent as %.2f (bytes %u %u)",
                      report[4], report[5], length, push, bx, by);
        s_mod->info(line);
    }
    report[4] = bx;
    report[5] = by;
}

}  // namespace

bool shaping() {
    return s_on && game::on_controller();
}

bool load(openrac::Mod& mod, bool on, bool trace) {
    s_on = false;
    if (!mod.has_button_label()) {
        if (on) {
            mod.warn("Movement stick: modern response: off, this OpenRAC can't say whether a controller is in use.");
        }
        return false;
    }
    s_mod = &mod;
    s_trace = trace;
    if (connect::first()) {
        mod.on_pad([](int port, std::uint8_t* report, int size) {
            if (s_on) {
                on_report(port, report, size);
            }
        });
    }
    s_on = on;
    return on;
}

}  // namespace omni_controls::rac1::stick_response
