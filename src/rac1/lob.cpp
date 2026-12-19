// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lobbed shots (lob.h). Moved from suck_cannon.cpp (1.2.201), for any weapon whose shots are lobbed.
#include "rac1/lob.h"

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"
#include "rac1/tags.h"

#include <cmath>

namespace omni_controls::rac1::lob {

namespace {

float length(const float* v) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

// The arc line's look (owner 1.2.196-1.2.197): white at half opacity; its shadow on the ground below (a
// line test straight down every kShadowEvery points, dark, half opacity) and thin drop lines from the arc
// to the shadow every kDropEvery shadow points and at its end. No line test along the arc itself: it goes
// through walls the shot would stop on.
constexpr std::uint32_t kArcColour = 0xFFFFFF80u;     // white, half opacity
constexpr std::uint32_t kShadowColour = 0x00000080u;  // black, half opacity
constexpr std::uint32_t kDropColour = 0xFFFFFF40u;    // white, a quarter
constexpr int kShadowEvery = 3;
constexpr int kDropEvery = 4;
constexpr float kShadowDepth = 60.0f;  // how far below the arc the ground is looked for

openrac::Mod* s_key_mod = nullptr;
bool s_shown = false;  // the arc lines shown (the Slash key shows and hides them; hidden at first, owner 1.2.210)

void read_arc_key() {
    static const int arc_key = openrac::bind_from_name("Slash");
    if (s_key_mod == nullptr || s_key_mod->loaded_level() < 0 || s_key_mod->api().input == nullptr) {
        return;
    }
    const openrac::Input in = s_key_mod->input();
    if (!in.focused() || in.overlay()) {
        return;
    }
    if (in.pressed(arc_key)) {
        s_shown = !s_shown;
        s_key_mod->info(s_shown ? "Arc lines: shown" : "Arc lines: hidden");
    }
}

}  // namespace

const char* name(Lob lob) {
    switch (lob) {
    case Lob::kEnemy: return ", arcs onto the crosshair's enemy";
    case Lob::kPoint: return ", arcs onto the crosshair's point";
    case Lob::kAhead: return ", arcs onto the point ahead of Ratchet";
    case Lob::kTooFar: return ", arcs at 45 degrees (too far for its speed: lands short)";
    default: return ", falls along its own aim (no point to aim at)";
    }
}

Lob land_point(const float from[3], openrac::gaddr target, float height, float reach, int ignore, projectile::Skip skip,
               float (&out)[3]) {
    if (target != 0) {
        for (std::uint32_t i = 0; i < 3; ++i) {
            out[i] = game::peek<float>(target + OMNI_MOBY_POS + 4u * i);
        }
        out[2] += height;
        return Lob::kEnemy;
    }
    const std::int32_t state = game::peek<std::int32_t>(game::hero_at(OMNI_HERO_STATE));
    if (tags::has(tags::Tag::PassiveCamera) || state == G1_STATE_LOOK || state == G1_STATE_LOOK_RELEASE_WAIT) {
        return lock_cam::crosshair_aim_point(from, reach, out) ? Lob::kPoint : Lob::kStraight;
    }
    float ahead[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        ahead[i] = game::peek<float>(game::hero_at(OMNI_HERO_FORWARD + 4u * i));
    }
    const float len = length(ahead);
    if (!(len > 1e-4f)) {
        return Lob::kStraight;
    }
    projectile::Shot line;  // the line ahead, flown once with the shot's own line test
    for (int i = 0; i < 3; ++i) {
        line.point[i] = from[i];
        line.velocity[i] = ahead[i] / len * reach;
    }
    projectile::fly(game::mod(), line, 0.0f, ignore, skip, nullptr);
    for (int i = 0; i < 3; ++i) {
        out[i] = line.point[i];
    }
    return Lob::kAhead;
}

Lob launch(float v[3], const float from[3], openrac::gaddr target, float height, float reach, float gravity, int ignore,
           projectile::Skip skip, float (&aim)[3]) {
    const Lob lob = land_point(from, target, height, reach, ignore, skip, aim);
    if (lob == Lob::kStraight) {
        return lob;
    }
    const float gap[3] = {aim[0] - from[0], aim[1] - from[1], aim[2] - from[2]};
    const float speed = length(v);
    const float len = length(gap);
    if (len < 1e-3f) {
        return Lob::kStraight;
    }
    for (int i = 0; i < 3; ++i) {  // first straight at it, so lob_at takes the flatter way (nearer this)
        v[i] = gap[i] / len * speed;
    }
    return projectile::lob_at(v, from, aim, gravity) ? lob : Lob::kTooFar;
}

void ArcPreview::clear() {
    count_ = 0;
    fresh_ = true;
}

void ArcPreview::work_out(const float from[3], const float v_in[3], float gravity, const float aim[3], Lob lob) {
    clear();
    if (lob == Lob::kStraight) {
        return;
    }
    float v[3] = {v_in[0], v_in[1], v_in[2]};
    const bool short_of_it = lob == Lob::kTooFar;  // lands short: drawn till it falls below the aim's height
    const float flat_left = std::sqrt((aim[0] - from[0]) * (aim[0] - from[0]) + (aim[1] - from[1]) * (aim[1] - from[1]));
    const float flat_step = std::sqrt(v[0] * v[0] + v[1] * v[1]);
    float p[3] = {from[0], from[1], from[2]};
    for (int n = 0; n < kPointsMax; ++n) {  // a point a tick, as fly moves it, till it is over the aim
        const bool over = short_of_it ? v[2] < 0.0f && p[2] <= aim[2] : flat_step * static_cast<float>(n) >= flat_left;
        const bool last = n == kPointsMax - 1 || over;
        for (int i = 0; i < 3; ++i) {
            points_[n][i] = last && !short_of_it ? aim[i] : p[i];
            p[i] += v[i];
        }
        v[2] -= gravity;
        count_ = n + 1;
        if (last) {
            break;
        }
    }
    for (int n = 0; n < count_; ++n) {
        shadow_found_[n] = false;
        if (n % kShadowEvery != 0 && n != count_ - 1) {
            continue;
        }
        const float* a = points_[n];
        const float below[3] = {a[0], a[1], a[2] - kShadowDepth};
        openrac_line_hit hit{};
        if (game::mod().collision_line(a, below, hit, OPENRAC_LINE_LEVEL, -1) && hit.hit) {
            shadow_found_[n] = true;
            for (int i = 0; i < 3; ++i) {
                shadow_[n][i] = hit.point[i];
            }
        }
    }
}

int ArcPreview::lines(debug_view::Line* out, int max) {
    const bool fresh = fresh_;
    fresh_ = false;
    int n = 0;
    auto add = [&](const float* a, const float* b, std::uint32_t rgba) {
        if (n < max) {
            debug_view::Line& l = out[n++];
            for (int i = 0; i < 3; ++i) {
                l.from[i] = a[i];
                l.to[i] = b[i];
            }
            l.rgba = rgba;
        }
    };
    if (!fresh) {
        return 0;
    }
    for (int k = 1; k < count_; ++k) {
        add(points_[k - 1], points_[k], kArcColour);
    }
    int prev = -1;  // the last point with its shadow found
    int samples = 0;
    for (int k = 0; k < count_; ++k) {
        if (!shadow_found_[k]) {
            continue;
        }
        if (prev >= 0) {
            add(shadow_[prev], shadow_[k], kShadowColour);
        }
        if (samples % kDropEvery == 0 || k == count_ - 1) {
            add(points_[k], shadow_[k], kDropColour);
        }
        ++samples;
        prev = k;
    }
    return n;
}

void load_arc_key(openrac::Mod& mod) {
    s_shown = false;
    if (s_key_mod == nullptr && mod.has_input()) {
        mod.on_frame([] { read_arc_key(); });
    }
    s_key_mod = &mod;
}

bool arc_shown() {
    return s_shown;
}

}  // namespace omni_controls::rac1::lob
