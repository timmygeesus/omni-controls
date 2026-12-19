// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Suck Cannon pull cone (suck_cone.h). The aim mirrors the game's (L00 0x2DB700, weapons.h's
// G1_SUCK_* notes). Two things are drawn simpler than the game tests them: the reach is measured from
// the muzzle (the game measures it from the gun moby's place, close by), and in first person the cone
// starts at the muzzle too (the game starts it 1.2 ahead of him along the camera).
#include "rac1/suck_cone.h"

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/lock_cam.h"
#include "rac1/suck_cannon.h"

#include <cmath>

namespace omni_controls::rac1::suck_cone {

namespace {

openrac::Mod* s_mod = nullptr;
openrac::gaddr s_hero = 0;
openrac::gaddr s_game_camera = 0;  // gCameraLvl (level data)

constexpr std::uint32_t kFar = 0x30E0FFE0u;   // cyan: the cone
constexpr std::uint32_t kNear = 0xFFD030E0u;  // yellow: the close-in zone
constexpr int kEdgeSteps = 8;                 // lines along each edge of a rim

// The point `distance` out from `from` whose yaw and pitch, measured as the game measures them, are
// yaw and pitch (pitch: atan2 of the height gap over the whole distance, so the gap is sin of the
// slope = tan(pitch), at most 45 degrees either way).
void point_at(const float from[3], float yaw, float pitch, float distance, float out[3]) {
    const float s = std::fmax(-1.0f, std::fmin(1.0f, std::tan(pitch)));
    const float flat = std::sqrt(1.0f - s * s);
    out[0] = from[0] + distance * flat * std::cos(yaw);
    out[1] = from[1] + distance * flat * std::sin(yaw);
    out[2] = from[2] + distance * s;
}

struct Out {
    debug_view::Line* lines;
    int max;
    int n = 0;
    void add(const float a[3], const float b[3], std::uint32_t rgba) {
        if (n < max) {
            debug_view::Line& l = lines[n++];
            for (int i = 0; i < 3; ++i) {
                l.from[i] = a[i];
                l.to[i] = b[i];
            }
            l.rgba = rgba;
        }
    }
};

// A rim at `distance`: the edge of yaw +-half_yaw by pitch pitch_lo..pitch_hi, each edge in steps.
void rim(Out& o, const float apex[3], float yaw, float half_yaw, float pitch_lo, float pitch_hi, float distance,
         std::uint32_t rgba) {
    float corner[4][2] = {{yaw - half_yaw, pitch_lo}, {yaw + half_yaw, pitch_lo}, {yaw + half_yaw, pitch_hi}, {yaw - half_yaw, pitch_hi}};
    for (int e = 0; e < 4; ++e) {
        const float* a = corner[e];
        const float* b = corner[(e + 1) % 4];
        float last[3];
        point_at(apex, a[0], a[1], distance, last);
        for (int i = 1; i <= kEdgeSteps; ++i) {
            const float t = static_cast<float>(i) / kEdgeSteps;
            float p[3];
            point_at(apex, a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, distance, p);
            o.add(last, p, rgba);
            for (int k = 0; k < 3; ++k) {
                last[k] = p[k];
            }
        }
        float c[3];
        point_at(apex, a[0], a[1], distance, c);
        o.add(apex, c, rgba);  // the side line from the apex to this corner
    }
}

}  // namespace

void load(openrac::Mod& mod, const omni_disc& disc) {
    s_mod = &mod;
    s_hero = disc.hero;
    s_game_camera = disc.game_camera;
}

int lines(debug_view::Line* out, int max) {
    if (s_mod == nullptr || s_hero == 0) {
        return 0;
    }
    auto m = s_mod->memory();
    const openrac::gaddr gun = m.read<std::uint32_t>(s_hero + OMNI_HERO_ITEM_MOBY);
    if (m.read<std::int32_t>(s_hero + OMNI_HERO_ITEM_ID) != G1_ITEM_SUCK_CANNON || gun == 0 || gun >= 0x02000000u) {
        return 0;
    }
    float apex[3];
    if (!lock_cam::muzzle_point(gun, apex)) {
        return 0;
    }
    // The aim, as the game reads it (L00 0x2DB700).
    float yaw = 0.0f;
    float pitch = 0.0f;
    const std::int32_t state = m.read<std::int32_t>(s_hero + OMNI_HERO_STATE);
    if (state == G1_STATE_LOOK || state == G1_STATE_LOOK_RELEASE_WAIT) {
        const openrac::gaddr cam = s_mod->relocate_level(0, s_game_camera);
        yaw = m.read<float>(cam + OMNI_GAME_CAMERA_YAW);
        pitch = -m.read<float>(cam + OMNI_GAME_CAMERA_PITCH);
    } else {
        yaw = m.read<float>(s_hero + OMNI_HERO_ITEM_YAW);
        pitch = m.read<std::int16_t>(s_hero + OMNI_HERO_ITEM_PITCH_FROM_GUN) == 1 ? m.read<float>(gun + OMNI_MOBY_PITCH)
                                                                                   : m.read<float>(s_hero + OMNI_HERO_ITEM_PITCH);
        suck_cannon::pull_pitch(pitch);  // the camera's pitch, when suck_cannon_pull_aim gave it this tick
    }
    if (!std::isfinite(yaw) || !std::isfinite(pitch)) {
        return 0;
    }
    Out o{out, max};
    constexpr float kMostPitch = 0.785398f;  // the game's pitch to a point never passes 45 degrees
    rim(o, apex, yaw, G1_SUCK_CONE, std::fmax(pitch - G1_SUCK_CONE, -kMostPitch), std::fmin(pitch + G1_SUCK_CONE, kMostPitch),
        G1_SUCK_REACH, kFar);
    rim(o, apex, yaw, G1_SUCK_NEAR_CONE, std::fmax(pitch - G1_SUCK_NEAR_CONE, -kMostPitch),
        std::fmin(pitch + G1_SUCK_NEAR_CONE, kMostPitch), G1_SUCK_NEAR, kNear);
    return o.n;
}

}  // namespace omni_controls::rac1::suck_cone
