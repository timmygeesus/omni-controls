// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: aim assist in the aim camera (aim_assist.h).
#include "rac1/aim_assist.h"

#include "rac1/data/memory.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"
#include "rac1/move/aim_assist.h"
#include "rac1/move/angles.h"

#include <cmath>
#include <string>

namespace omni_controls::rac1::aim_assist {

using game::hero_at;

namespace {

// Its numbers (chosen; the two sliders scale the slowdown and the pull).
constexpr float kSlowMost = 1.0f;                    // the slider is the share of the speed taken away (1.2.668; 0.8 until then)
constexpr float kSlowEase = 0.08f;                   // seconds: the slowdown comes and goes over this
constexpr float kPullTop = 45.0f * OMNI_RAD_PER_DEG; // the pull's top speed, a second's
constexpr float kPullUp = 0.5f;                      // up and down, this share of the pull round
constexpr float kWarp = 2.0f;                        // units a tick: more is a warp, not a move to follow

float s_slowdown = 0.0f;  // the settings, 0..1
float s_pull = 0.0f;
bool s_trace = false;

openrac::gaddr s_target = 0;  // the enemy held (0: none)
float s_at[3] = {0, 0, 0};    // where it was last tick (its aim point)
float s_him[3] = {0, 0, 0};   // ...and he
float s_scale = 1.0f;         // turn_scale's answer
float s_pull_yaw = 0.0f;      // pull's answers
float s_pull_pitch = 0.0f;

void note(const char* what) {
    if (s_trace) {
        game::mod().info(std::string("aim assist: ") + what);
    }
}

void let_go(float dt) {
    if (s_target != 0) {
        note("the crosshair's enemy let go");
    }
    s_target = 0;
    // The slowdown goes as it came, eased (the crosshair leaving the cone is no jolt); at once with no tick's length.
    s_scale = dt > 0.0f ? s_scale + (1.0f - s_scale) * (1.0f - std::exp(-dt / kSlowEase)) : 1.0f;
    if (s_scale > 0.999f) {
        s_scale = 1.0f;
    }
    s_pull_yaw = s_pull_pitch = 0.0f;
}

}  // namespace

void set(float slowdown, float pull, bool trace) {
    s_slowdown = slowdown;
    s_pull = pull;
    s_trace = trace;
    if (!(s_slowdown > 0.0f) && !(s_pull > 0.0f)) {
        let_go(0.0f);
    }
}

void after_level_tick(bool aiming, const openrac_camera& view, float dt) {
    const bool on = s_slowdown > 0.0f || s_pull > 0.0f;
    if (!on || !aiming || !(dt > 0.0f) || !game::on_controller()) {
        let_go(0.0f);
        return;
    }
    // The enemy is the crosshair's own: the one in the player's lock-on cone that the crosshair turns red on and the
    // target reticle marks (lock_cam). Aim assist has no cone or pick of its own.
    float at[3], him[3];
    const openrac::gaddr target = lock_cam::crosshair_enemy_now(at);
    if (target == 0) {
        let_go(dt);
        return;
    }
    game::peek3(hero_at(OMNI_HERO_POS), him);

    // The slowdown, eased so it has no edge.
    const float want = omni_aim_assist_scale(s_slowdown, kSlowMost);
    s_scale += (want - s_scale) * (1.0f - std::exp(-dt / kSlowEase));

    // The pull: how far it turned across the view since last tick, by its own move and his (the eye goes with him on
    // the flat; his jumps don't lift the view, so his height isn't counted).
    s_pull_yaw = s_pull_pitch = 0.0f;
    if (s_pull > 0.0f && target == s_target) {
        const float moved[3] = {(at[0] - s_at[0]) - (him[0] - s_him[0]), (at[1] - s_at[1]) - (him[1] - s_him[1]),
                                at[2] - s_at[2]};
        const float step2 = moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2];
        if (step2 <= kWarp * kWarp) {
            const float to[3] = {at[0] - view.eye[0], at[1] - view.eye[1], at[2] - view.eye[2]};
            float yaw = 0.0f, pitch = 0.0f;
            omni_aim_assist_turn(to, moved, &yaw, &pitch);
            s_pull_yaw = omni_aim_assist_pull(yaw, s_pull, kPullTop * dt);
            s_pull_pitch = omni_aim_assist_pull(pitch, s_pull * kPullUp, kPullTop * dt);
        }
    }
    if (target != s_target) {
        note("on the crosshair's enemy");
    }
    s_target = target;
    for (int i = 0; i < 3; ++i) {
        s_at[i] = at[i];
        s_him[i] = him[i];
    }
}

float turn_scale() { return s_scale; }

bool pull(float& yaw, float& pitch) {
    yaw = s_pull_yaw;
    pitch = s_pull_pitch;
    return yaw != 0.0f || pitch != 0.0f;
}

}  // namespace omni_controls::rac1::aim_assist
