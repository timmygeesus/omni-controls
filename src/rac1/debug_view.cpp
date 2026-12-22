// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the on-screen debug views (debug_view.h). Everything here only draws: it reads
// what lock_cam.cpp and game.cpp recorded and never changes the game.
#include "rac1/debug_view.h"

#include <cmath>
#include <cstdio>
#include <string>

#include "rac1/connect.h"
#include "rac1/lock_cam.h"
#include "rac1/overlay.h"

namespace omni_controls::rac1::debug_view {

namespace {

bool g_laser = false;
bool g_panel = false;
bool g_label = false;
bool g_no_overlay = false;  // this OpenRAC can't draw on screen (found at the start): every view stays off
bool g_spheres = false;
Sphere g_sphere[kSphereMax];
int g_sphere_count = 0;
Line g_line[kLineMax];
int g_line_count = 0;
std::string g_panel_text;
std::string g_label_text[kLabelCount];

constexpr std::uint32_t kGreen = 0x40FF40E0u;
constexpr std::uint32_t kRed = 0xFF3030E0u;
constexpr std::uint32_t kYellow = 0xFFD030E0u;
constexpr std::uint32_t kLabel = 0xFFFFFFFFu;
constexpr std::uint32_t kPanelBack = 0x000000A0u;



void dot(const openrac_overlay* o, float x, float y, float size, std::uint32_t rgba) {
    o->rect(o->context, x - size * 0.5f, y - size * 0.5f, size, size, rgba);
}

// A thin line between two points in the level: sampled closely along its length, so it still shows
// when one end is off screen or behind the camera.
void world_line(const openrac_overlay* o, const float a[3], const float b[3], std::uint32_t rgba,
                float thickness = 1.2f, int samples = 320) {
    for (int i = 0; i <= samples; ++i) {
        const float t = static_cast<float>(i) / samples;
        const float p[3] = {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
        float sx = 0.0f, sy = 0.0f;
        if (o->project(o->context, p, &sx, &sy)) {
            dot(o, sx, sy, thickness, rgba);
        }
    }
}

// A small ball in the level: a real size (`radius` units), so it looks smaller the further away
// it is. Its size on screen is how far a point `radius` above it (along the camera's up) lands.
void world_sphere(const openrac_overlay* o, const float p[3], float radius, const float up[3], std::uint32_t rgba) {
    float sx = 0.0f, sy = 0.0f, ex = 0.0f, ey = 0.0f;
    if (!o->project(o->context, p, &sx, &sy)) {
        return;
    }
    const float edge[3] = {p[0] + up[0] * radius, p[1] + up[1] * radius, p[2] + up[2] * radius};
    float r = 2.0f;
    if (o->project(o->context, edge, &ex, &ey)) {
        r = std::sqrt((ex - sx) * (ex - sx) + (ey - sy) * (ey - sy));
    }
    r = std::fmax(1.0f, std::fmin(r, 40.0f));
    // A filled disc, one strip of the screen at a time.
    for (float dy = -r; dy <= r; dy += 1.0f) {
        const float half = std::sqrt(std::fmax(0.0f, r * r - dy * dy));
        o->rect(o->context, sx - half, sy + dy - 0.5f, 2.0f * half, 1.0f, rgba);
    }
}

// The size of the laser's end balls in the level, in units (Ratchet is about 1.7 tall).
constexpr float kBallRadius = 0.08f;

// One aim: a thin line from where the shot leaves to where it is sent, a ball at each end.
void draw_aim(const openrac_overlay* o, const lock_cam::AimRecord& r, std::uint32_t rgba) {
    if (r.shot) {
        world_line(o, r.from, r.to, rgba);
        world_sphere(o, r.from, kBallRadius, r.cam_up, rgba);
        world_sphere(o, r.to, kBallRadius, r.cam_up, rgba);
    } else {
        world_sphere(o, r.aim_point, kBallRadius, r.cam_up, rgba);  // no gun: just where it would aim
    }
}

void draw_laser(const openrac_overlay* o) {
    const std::uint32_t now = lock_cam::aim_ticks();
    const lock_cam::AimRecord& aim = lock_cam::last_aim();
    // This tick's (or the last tick's) aim, while the strafe button is held: it goes when that is let go.
    if (aim.valid && now - aim.tick <= 1) {
        draw_aim(o, aim, aim.wrench ? kYellow : aim.shot ? kRed : kGreen);
    }
}

// A wire sphere in the level: three circles round it (level, and the two upright ones), each a ring
// of dots, so its size and place read from any side.
void world_wire_sphere(const openrac_overlay* o, const Sphere& s) {
    for (int axis = 0; axis < 3; ++axis) {
        for (int i = 0; i < kSphereRingDots; ++i) {
            const int place = (i * kSphereTested + kSphereRingDots / 2) / kSphereRingDots % kSphereTested;  // nearest
            if ((s.hidden >> (axis * kSphereTested + place)) & 1u) {
                continue;  // behind the level or an object
            }
            float p[3];
            sphere_point(s, axis, static_cast<float>(i) / kSphereRingDots, p);
            float sx = 0.0f, sy = 0.0f;
            if (o->project(o->context, p, &sx, &sy)) {
                dot(o, sx, sy, 2.0f, s.rgba);
            }
        }
    }
}

void draw_spheres(const openrac_overlay* o) {
    for (int i = 0; i < g_sphere_count; ++i) {
        world_wire_sphere(o, g_sphere[i]);
    }
    for (int i = 0; i < g_line_count; ++i) {
        world_line(o, g_line[i].from, g_line[i].to, g_line[i].rgba, 1.5f, 48);
    }
}

// Returns how far down the screen it reaches (0: not drawn).
float draw_panel(const openrac_overlay* o) {
    if (g_panel_text.empty()) {
        return 0.0f;
    }
    constexpr float kLine = 9.0f;
    constexpr float kX = 6.0f, kY = 6.0f;
    int lines = 1;
    float widest = 0.0f;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = g_panel_text.find('\n', start);
        const std::string line = g_panel_text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (o->text_width) {
            widest = std::fmax(widest, o->text_width(o->context, kLine - 1.0f, line.c_str()));
        }
        if (end == std::string::npos) {
            break;
        }
        ++lines;
        start = end + 1;
    }
    if (widest <= 0.0f) {
        widest = 200.0f;
    }
    o->rect(o->context, kX - 3.0f, kY - 2.0f, widest + 6.0f, lines * kLine + 4.0f, kPanelBack);
    start = 0;
    for (int i = 0; i < lines; ++i) {
        const std::size_t end = g_panel_text.find('\n', start);
        const std::string line = g_panel_text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        o->text(o->context, kX, kY + i * kLine, kLine - 1.0f, kLabel, line.c_str());
        start = end + 1;
    }
    return kY + lines * kLine + 4.0f;
}

// The browsers' lines, under the info panel if that is drawn.
void draw_labels(const openrac_overlay* o, float top) {
    constexpr float kHeight = 12.0f;
    float y = top + 6.0f;
    for (const std::string& line : g_label_text) {
        if (line.empty()) {
            continue;
        }
        const float x = 6.0f;
        float wide = o->text_width ? o->text_width(o->context, kHeight, line.c_str()) : 0.0f;
        if (wide <= 0.0f) {
            wide = 300.0f;
        }
        o->rect(o->context, x - 3.0f, y - 2.0f, wide + 6.0f, kHeight + 4.0f, kPanelBack);
        o->text(o->context, x, y, kHeight, kLabel, line.c_str());
        y += kHeight + 6.0f;
    }
}

void draw(void* /*user*/, const openrac_overlay* o) {
    if (!o || !o->rect || !o->text || !o->project) {
        return;
    }
    if (g_laser) {
        draw_laser(o);
    }
    if (g_spheres) {
        draw_spheres(o);
    }
    const float panel_bottom = g_panel ? draw_panel(o) : 0.0f;
    if (g_label) {
        draw_labels(o, panel_bottom);
    }
}

}  // namespace

bool load(openrac::Mod& mod, bool aim_laser, bool info_panel, bool labels, bool shapes) {
    if (connect::first()) {
        g_no_overlay = false;
        g_panel_text.clear();
        for (std::string& line : g_label_text) {
            line.clear();
        }
        // The drawer whatever the settings (connect.h): any view may be switched on while playing.
        overlay::add(draw);  // the mod's one overlay callback, taken once every part has loaded (overlay.h)
    }
    if (!labels) {
        for (std::string& line : g_label_text) {
            line.clear();
        }
    }
    const bool can = !g_no_overlay;
    g_laser = aim_laser && can;
    g_spheres = shapes && can;
    g_sphere_count = 0;
    g_line_count = 0;
    g_panel = info_panel && can;
    g_label = labels && can;
    lock_cam::set_probe(g_laser);
    (void)mod;
    return true;
}

void no_overlay(openrac::Mod& mod) {
    g_no_overlay = true;
    if (!g_laser && !g_panel && !g_label && !g_spheres) {
        return;
    }
    mod.warn("The debug views need a newer OpenRAC (on-screen drawing): they stay off.");
    g_laser = g_panel = g_label = g_spheres = false;
    lock_cam::set_probe(false);
}

void set_panel(const std::string& text) { g_panel_text = text; }

void set_spheres(const Sphere* spheres, int count) {
    g_sphere_count = 0;
    for (int i = 0; i < count && i < kSphereMax; ++i) {
        g_sphere[g_sphere_count++] = spheres[i];
    }
}

void set_lines(const Line* lines, int count) {
    g_line_count = 0;
    for (int i = 0; i < count && i < kLineMax; ++i) {
        g_line[g_line_count++] = lines[i];
    }
}

void set_label(Label which, const std::string& text) {
    if (which >= 0 && which < kLabelCount) {
        g_label_text[which] = text;
    }
}

}  // namespace omni_controls::rac1::debug_view
