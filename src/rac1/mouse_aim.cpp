// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mouse turns the passive camera (mouse_aim.h says what and how).
#include "rac1/mouse_aim.h"

#include "rac1/tags.h"

namespace omni_controls::rac1::mouse_aim {

namespace {

// OpenRAC's own mouse camera at sensitivity 1.0: about 9 degrees for 100 pixels.
constexpr float kRadiansPerPixel = 9.0f / 100.0f * 3.14159265f / 180.0f;

openrac::Mod* s_mod = nullptr;
bool s_on = false;
float s_scale = 0.0f;  // radians a pixel
bool s_invert = false;

}  // namespace

bool load(openrac::Mod& mod, int sensitivity, bool invert) {
    s_mod = &mod;
    s_scale = kRadiansPerPixel * static_cast<float>(sensitivity) / 100.0f;
    s_invert = invert;
    s_on = sensitivity > 0 && mod.has_input() && mod.api().input != nullptr;
    return s_on;
}

void turn(float& yaw, float& pitch) {
    yaw = 0.0f;
    pitch = 0.0f;
    if (!s_on || tags::has(tags::Tag::ControllerReplay)) {  // (a replay is the controller alone: recorder_link)
        return;
    }
    const openrac::Input in = s_mod->input();
    if (!in.captured() || in.overlay()) {
        return;
    }
    // Right turns right (the yaw grows to the left); the mouse's y grows downward, so pushing it
    // away looks up.
    yaw = -in.mouse_dx() * s_scale;
    pitch = (s_invert ? in.mouse_dy() : -in.mouse_dy()) * s_scale;
}

}  // namespace omni_controls::rac1::mouse_aim
