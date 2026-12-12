// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the on-screen debug views (debug_view.h). Everything here only draws: it reads
// what lock_cam.cpp and game.cpp recorded and never changes the game.
#include "rac1/debug_view.h"

#include <cmath>
#include <cstdio>
#include <string>

#include "rac1/lock_cam.h"
#include "rac1/wrench_ghost.h"

namespace omni_controls::rac1::debug_view {

namespace {

bool g_laser = false;
bool g_panel = false;
bool g_ghost = false;
std::string g_panel_text;

constexpr std::uint32_t kGreen = 0x40FF40E0u;
constexpr std::uint32_t kRed = 0xFF3030E0u;
constexpr std::uint32_t kYellow = 0xFFD030E0u;
constexpr std::uint32_t kLabel = 0xFFFFFFFFu;
constexpr std::uint32_t kPanelBack = 0x000000A0u;
constexpr std::uint32_t kCyan = 0x30F0FFF0u;

// How long the ghost wrench's trail stays after it is caught, in hero ticks (about two seconds).
constexpr int kTrailShowTicks = 120;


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

// A square marker on a point in the level, with a label beside it (the ghost wrench).
void world_marker(const openrac_overlay* o, const float p[3], std::uint32_t rgba, const std::string& label) {
    float sx = 0.0f, sy = 0.0f;
    if (!o->project(o->context, p, &sx, &sy)) {
        return;
    }
    dot(o, sx, sy, 7.0f, 0x000000C0u);
    dot(o, sx, sy, 5.0f, rgba);
    if (!label.empty()) {
        o->text(o->context, sx + 6.0f, sy - 4.0f, 8.0f, kLabel, label.c_str());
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
    // This tick's (or the last tick's) aim, while L2 is held: it goes when L2 is let go.
    if (aim.valid && now - aim.tick <= 1) {
        draw_aim(o, aim, aim.wrench ? kYellow : aim.shot ? kRed : kGreen);
    }
}

void draw_ghost(const openrac_overlay* o) {
    const wrench_ghost::Trail& t = wrench_ghost::trail();
    if (t.count == 0 || (!t.flying && t.ticks_since > kTrailShowTicks)) {
        return;
    }
    for (int i = 0; i < t.count; ++i) {
        float sx = 0.0f, sy = 0.0f;
        if (o->project(o->context, t.points[i], &sx, &sy)) {
            dot(o, sx, sy, 3.0f, kCyan);
        }
    }
    const float* last = t.points[t.count - 1];
    world_marker(o, last, kCyan, t.flying ? "wrench" : "wrench (caught)");
}

void draw_panel(const openrac_overlay* o) {
    if (g_panel_text.empty()) {
        return;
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
}

void draw(void* /*user*/, const openrac_overlay* o) {
    if (!o || !o->rect || !o->text || !o->project) {
        return;
    }
    if (g_laser) {
        draw_laser(o);
    }
    if (g_ghost) {
        draw_ghost(o);
    }
    if (g_panel) {
        draw_panel(o);
    }
}

}  // namespace

bool load(openrac::Mod& mod, bool aim_laser, bool info_panel, bool wrench_ghost) {
    g_laser = aim_laser;
    g_panel = info_panel;
    g_ghost = wrench_ghost;
    g_panel_text.clear();
    lock_cam::set_probe(aim_laser);
    if (!aim_laser && !info_panel && !wrench_ghost) {
        return true;
    }
    if (!mod.on_overlay(draw)) {
        mod.warn("The debug views need a newer OpenRAC (on-screen drawing): they stay off.");
        g_laser = g_panel = g_ghost = false;
        lock_cam::set_probe(false);
        return false;
    }
    return true;
}

void set_panel(const std::string& text) { g_panel_text = text; }

}  // namespace omni_controls::rac1::debug_view
