// Tests the throw swing's decisions (src/throw_pose.h).
#include <cmath>
#include <cstdio>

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

    std::printf("throw_pose: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail;
}
