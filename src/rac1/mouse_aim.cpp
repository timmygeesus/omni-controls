// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mouse turns the passive camera (mouse_aim.h says what and how).
#include "rac1/mouse_aim.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "rac1/tags.h"

namespace omni_controls::rac1::mouse_aim {

namespace {

// OpenRAC's own mouse camera at sensitivity 1.0: about 9 degrees for 100 pixels.
constexpr float kRadiansPerPixel = 9.0f / 100.0f * 3.14159265f / 180.0f;

// OpenRAC's own keyboard and mouse controls (built into the port), and the settings of theirs the mouse
// follows here, read through the SDK's list of loaded mods (1.2.540).
constexpr const char* kOpenracControls = "keyboard-mouse";
constexpr std::uint32_t kReadEvery = 60;  // ticks between reads, so a change made while playing counts

// OpenRAC's mouse settings as last read: sensitivity 1, not inverted, until read (or when not there).
struct OpenracMouse {
    bool found = false;
    float across = 1.0f;   // "Horizontal sensitivity" (mouse_sensitivity)
    float up_down = 1.0f;  // "Vertical sensitivity" (mouse_sensitivity_y)
    bool invert = false;   // "Invert vertical" (invert_y)

    bool operator!=(const OpenracMouse& o) const {
        return found != o.found || across != o.across || up_down != o.up_down || invert != o.invert;
    }
};

openrac::Mod* s_mod = nullptr;
bool s_on = false;
float s_camera_share = 0.0f;  // "Mouse camera speed": the share of OpenRAC's sensitivity, not aiming
float s_aim_share = 0.0f;     // "Mouse aim speed": ...aiming
OpenracMouse s_openrac;
bool s_read = false;           // read at least once (kept through a settings change)
std::uint32_t s_read_tick = 0;

// A sensitivity from its text ("1.5"); `otherwise` when it isn't a number above 0.
float sensitivity(const std::string& text, float otherwise) {
    float v = 0.0f;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), v);
    return r.ec == std::errc() && std::isfinite(v) && v > 0.0f ? v : otherwise;
}

OpenracMouse read_openrac() {
    OpenracMouse m;
    const auto controls = s_mod->find(kOpenracControls);
    if (!controls) {
        return m;
    }
    m.found = true;
    for (const openrac::ModSetting& s : s_mod->mod_settings(controls->index)) {
        if (s.key == "mouse_sensitivity") {
            m.across = sensitivity(s.value, 1.0f);
        } else if (s.key == "mouse_sensitivity_y") {
            m.up_down = sensitivity(s.value, 1.0f);
        } else if (s.key == "invert_y") {
            m.invert = s.value == "true";
        }
    }
    return m;
}

// Reads OpenRAC's mouse settings about once a second, and tells the log what it found when that changes.
void refresh(std::uint32_t tick) {
    if (s_read && tick - s_read_tick < kReadEvery) {
        return;
    }
    s_read_tick = tick;
    const OpenracMouse m = read_openrac();
    const bool changed = !s_read || m != s_openrac;
    s_read = true;
    s_openrac = m;
    if (!changed) {
        return;
    }
    if (!m.found) {
        s_mod->info("Mouse: OpenRAC's keyboard and mouse settings weren't found; the mouse turns as at OpenRAC's "
                    "sensitivity 1, not inverted.");
        return;
    }
    char line[160];
    std::snprintf(line, sizeof line, "Mouse: OpenRAC's sensitivity %.2f across, %.2f up and down, invert vertical %s.",
                  static_cast<double>(m.across), static_cast<double>(m.up_down), m.invert ? "on" : "off");
    s_mod->info(line);
}

}  // namespace

bool load(openrac::Mod& mod, int camera_speed, int aim_speed) {
    s_mod = &mod;
    s_camera_share = static_cast<float>(camera_speed > 0 ? camera_speed : 0) / 100.0f;
    s_aim_share = static_cast<float>(aim_speed > 0 ? aim_speed : 0) / 100.0f;
    s_on = (camera_speed > 0 || aim_speed > 0) && mod.has_input() && mod.api().input != nullptr;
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
    refresh(in.tick());
    // Aiming or not: each its own share of OpenRAC's sensitivity (as the stick's Camera speed and Aim speed).
    const float share = tags::has(tags::Tag::Aiming) ? s_aim_share : s_camera_share;
    // Right turns right (the yaw grows to the left); the mouse's y grows downward, so pushing it
    // away looks up, unless OpenRAC's Invert vertical is on.
    yaw = -in.mouse_dx() * kRadiansPerPixel * s_openrac.across * share;
    pitch = -in.mouse_dy() * kRadiansPerPixel * s_openrac.up_down * share * (s_openrac.invert ? -1.0f : 1.0f);
}

}  // namespace omni_controls::rac1::mouse_aim
