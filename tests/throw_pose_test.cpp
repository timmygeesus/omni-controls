// Tests the throw swing's decisions (src/throw_pose.h).
#include <cmath>
#include <cstdio>

#include "rac1/hand_hold.h"
#include "rac1/throw_pose.h"

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: FAIL %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                               \
        }                                                           \
    } while (0)

int main() {
    using namespace throw_pose;

    // A small skeleton: 0 root, 1 pelvis; 2 spine, 3 head, 4 ear, 5 arm, 6 hand; 7 thigh, 8 ankle;
    // 9 tail.
    const std::vector<int> parent{-1, 0, 1, 2, 3, 2, 5, 1, 7, 1};
    const std::vector<int> up = upper_body(parent, 4, 8);
    CHECK((up == std::vector<int>{2, 3, 4, 5, 6}));
    // Not in one tree, or out of range: none.
    CHECK(upper_body({-1, -1, 1}, 2, 0).empty());
    CHECK(upper_body(parent, 4, 99).empty());

    // nlerp: the ends, and the shorter way round.
    const Quat a{0, 0, 0, 1};
    const Quat b{0, 0, 0.7071068f, 0.7071068f};
    Quat q = nlerp(a, b, 0.0f);
    CHECK(std::fabs(q.w - 1.0f) < 1e-6f);
    q = nlerp(a, b, 1.0f);
    CHECK(std::fabs(q.z - 0.7071068f) < 1e-6f);
    q = nlerp(a, Quat{0, 0, -0.7071068f, -0.7071068f}, 1.0f);  // the same turn, negated
    CHECK(std::fabs(q.z - 0.7071068f) < 1e-6f && q.w > 0.0f);
    q = nlerp(a, b, 0.5f);
    CHECK(std::fabs(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1.0f) < 1e-5f);

    // The play: steps by rate x speed, fades in over 3 ticks and out over the last 4 frames.
    Play p{0.0f, 0};
    CHECK(std::fabs(weight(p, 31.0f, 3, 4.0f) - 1.0f / 3.0f) < 1e-6f);
    step(p, 0.5f, 1.0f);
    CHECK(std::fabs(p.frame - 0.5f) < 1e-6f && p.ticks == 1);
    step(p, 0.5f, 2.0f);
    CHECK(std::fabs(p.frame - 1.5f) < 1e-6f);
    p.ticks = 10;
    CHECK(weight(p, 31.0f, 3, 4.0f) == 1.0f);
    p.frame = 29.0f;
    CHECK(std::fabs(weight(p, 31.0f, 3, 4.0f) - 0.5f) < 1e-6f);
    p.frame = 32.0f;
    CHECK(weight(p, 31.0f, 3, 4.0f) == 0.0f);
    // A rate of 0 still moves on.
    p = Play{};
    step(p, 0.0f, 1.0f);
    CHECK(p.frame == 1.0f);

    // The arm layer: from standing to the crouch, on top of whatever the arm is doing.
    {
        const Quat stand = about_axis(normalise(Vec3{0.3f, 1.0f, 0.2f}), 0.4f);
        const Quat crouch = about_axis(normalise(Vec3{1.0f, 0.1f, 0.5f}), 1.1f);
        auto same = [](const Quat& a, const Quat& b) {
            return std::fabs(std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w) - 1.0f) < 1e-5f;
        };
        CHECK(same(layer(stand, stand, crouch, 1.0f), crouch));  // standing + all of it = the crouch
        CHECK(same(layer(stand, stand, crouch, 0.0f), stand));   // none: unchanged
        const Quat swing = about_axis(Vec3{0, 0, 1}, 0.5f);       // the arm mid-run, elsewhere
        CHECK(same(layer(swing, stand, crouch, 0.0f), swing));
        // Half of it lies between the two ends.
        const Quat half = layer(stand, stand, crouch, 0.5f);
        CHECK(!same(half, stand) && !same(half, crouch));
    }

    // The twist about an axis: the forward-and-back tilt out of a mixed turn.
    {
        const Vec3 side{0, 1, 0}, up{0, 0, 1};
        const Quat tilt = about_axis(side, 0.4f);
        const Quat mixed = mul(tilt, about_axis(up, 0.3f));  // a tilt, then a turn
        const Quat got = twist_about(tilt, side);
        CHECK(std::fabs(got.y - tilt.y) < 1e-5f && std::fabs(got.w - tilt.w) < 1e-5f);
        const Quat part = twist_about(mixed, side);
        CHECK(std::fabs(part.x) < 1e-6f && std::fabs(part.z) < 1e-6f && part.y > 0.0f);  // only about y
        const Quat none = twist_about(about_axis(up, 0.5f), side);
        CHECK(std::fabs(none.w - 1.0f) < 1e-6f);  // a pure turn about up has no tilt
    }

    // Scaling a turn, and the middle of a swing.
    {
        const Vec3 up{0, 0, 1};
        const Quat q = about_axis(up, 0.3f);
        const Quat twice = scale_turn(q, 2.0f);
        CHECK(std::fabs(twice.z - std::sin(0.3f)) < 1e-5f && std::fabs(twice.w - std::cos(0.3f)) < 1e-5f);
        CHECK(std::fabs(scale_turn(q, 0.0f).w - 1.0f) < 1e-6f);
        const Quat one = scale_turn(q, 1.0f);
        CHECK(std::fabs(one.z - q.z) < 1e-6f);
        // A swing from -0.4 to +0.4 about up: its middle is no turn.
        const Quat mid = average({about_axis(up, -0.4f), about_axis(up, 0.0f), about_axis(up, 0.4f)});
        CHECK(std::fabs(mid.w - 1.0f) < 1e-5f);
    }

    // One run cycle drives exactly one skating cycle, including interpolation at wrap.
    {
        const CycleSample middle = match_cycle(2, 0.0f, 4, 10);
        CHECK(middle.key == 5 && middle.next == 6 && middle.blend == 0.0f);
        const CycleSample end = match_cycle(3, 0.8f, 4, 10);
        CHECK(end.key == 9 && end.next == 0 && std::fabs(end.blend - 0.5f) < 1e-5f);
        const CycleSample wrap = match_cycle(3, 1.0f, 4, 10);
        CHECK(wrap.key == 0 && wrap.next == 1 && wrap.blend == 0.0f);
    }

    // The left hand on a weapon (hand_hold.h): the arm bent onto a place puts its hand there, turned as asked.
    {
        using namespace hand_hold;
        Arm arm;
        arm.shoulder = Frame{about_axis(Vec3{0, 0, 1}, 0.3f), Vec3{0.1f, 0.5f, 2.0f}};
        arm.upper = conj(about_axis(Vec3{1, 0, 0}, 0.4f));
        arm.elbow = conj(about_axis(Vec3{0, 0, 1}, -0.9f));
        arm.fore = conj(about_axis(Vec3{0, 1, 0}, 0.2f));
        arm.hand = conj(about_axis(Vec3{1, 0, 0}, -0.3f));
        arm.upper_at = Vec3{0.0f, 0.45f, 0.08f};
        arm.elbow_at = Vec3{-0.12f, 1.37f, -0.30f};
        arm.fore_at = Vec3{0.02f, 0.30f, 0.0f};
        arm.hand_at = Vec3{0.10f, 0.86f, 0.0f};
        const auto hand_of = [&](const Quat& upper, const Quat& elbow, const Quat& hand) {
            const Frame u = under(arm.shoulder, upper, arm.upper_at);
            const Frame e = under(u, elbow, arm.elbow_at);
            return under(under(e, arm.fore, arm.fore_at), hand, arm.hand_at);
        };
        const Frame start = hand_of(arm.upper, arm.elbow, arm.hand);
        // A place he reaches: a little off where the hand is, turned another way.
        const Frame target{about_axis(Vec3{0, 1, 0}, 0.7f), add(start.place, Vec3{0.3f, -0.4f, 0.25f})};
        const Solved s = solve(arm, target);
        const Frame got = hand_of(s.upper, s.elbow, s.hand);
        CHECK(length(sub(got.place, target.place)) < 1e-3f);
        CHECK(std::fabs(std::fabs(got.turn.x * target.turn.x + got.turn.y * target.turn.y + got.turn.z * target.turn.z
                                  + got.turn.w * target.turn.w) - 1.0f) < 1e-4f);
        CHECK(s.short_by == 0.0f);
        // Where the hand already is: nothing changes.
        const Solved same = solve(arm, start);
        const Frame still = hand_of(same.upper, same.elbow, same.hand);
        CHECK(length(sub(still.place, start.place)) < 1e-3f);
        CHECK(std::fabs(same.elbow.w - arm.elbow.w) < 1e-3f && std::fabs(same.upper.w - arm.upper.w) < 1e-3f);
        // Past his reach: the arm points at it, and says how far short.
        const Frame far{Quat{}, add(arm.shoulder.place, Vec3{0.0f, 9.0f, 0.0f})};
        const Solved reach = solve(arm, far);
        const Frame out = hand_of(reach.upper, reach.elbow, reach.hand);
        const Frame root = under(arm.shoulder, reach.upper, arm.upper_at);
        CHECK(reach.short_by > 5.0f);
        CHECK(length(cross(normalise(sub(out.place, root.place)), normalise(sub(far.place, root.place)))) < 1e-3f);
        // The place kept on the weapon: within and out_of undo each other; a steadying time of 0 follows at once.
        const Frame on = within(arm.shoulder, start);
        CHECK(length(sub(out_of(arm.shoulder, on).place, start.place)) < 1e-4f);
        CHECK(length(sub(steadied(start, target, 0.02f, 0.0f, 9.0f, 9.0f).place, target.place)) < 1e-6f);
        CHECK(std::fabs(steadied(start, target, 0.02f, 1.0f, 9.0f, 9.0f).place.x - (start.place.x + 0.3f * 0.02f)) < 1e-5f);
        // A real move of the hand is followed at once: the kept place is never left further than the slack.
        const Frame near = steadied(start, target, 0.02f, 1.0f, 0.05f, 0.1f);
        CHECK(std::fabs(apart(near, target) - 0.05f) < 1e-4f);
        CHECK(turned(near, target) < 0.1f + 1e-3f);
        CHECK(apart(steadied(start, target, 0.02f, 1.0f, 0.0f, 0.0f), target) < 1e-6f);
    }

    std::printf("throw_pose: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail;
}
