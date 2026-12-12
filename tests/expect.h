/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: tiny test helpers. A failed expectation prints where and what, and is counted;
 * main returns the count, so CTest passes only on zero.
 */
#ifndef OMNI_EXPECT_H
#define OMNI_EXPECT_H

#include <math.h>
#include <stdio.h>

static int expect_failures;

static void expect_report(const char* file, int line, const char* what, double got, double want) {
    printf("%s:%d: %s gave %.9g, expected %.9g\n", file, line, what, got, want);
    expect_failures += 1;
}

/* Numbers equal to within `slack`. */
#define EXPECT_NEAR(got, want, slack)                                                     \
    do {                                                                                  \
        const double g_ = (double)(got), w_ = (double)(want);                             \
        if (!(fabs(g_ - w_) <= (slack))) expect_report(__FILE__, __LINE__, #got, g_, w_); \
    } while (0)

/* Whole numbers (and truth values) exactly equal. */
#define EXPECT_EQ(got, want)                                                                          \
    do {                                                                                              \
        const long g_ = (long)(got), w_ = (long)(want);                                               \
        if (g_ != w_) expect_report(__FILE__, __LINE__, #got, (double)g_, (double)w_);                \
    } while (0)

/* The end of main: say how it went and hand back the failure count. */
static int expect_summary(const char* suite) {
    printf("%s: %d failed\n", suite, expect_failures);
    return expect_failures;
}

/* Slack for values worked out by hand to about seven digits. */
#define HAND_SLACK 1e-6

#endif /* OMNI_EXPECT_H */
