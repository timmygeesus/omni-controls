// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: every setting changes while playing (connect.h).
#include "rac1/connect.h"

namespace omni_controls::rac1::connect {

namespace {
bool s_first = true;
}  // namespace

bool first() { return s_first; }

void begin_first() { s_first = true; }

void end_first() { s_first = false; }

}  // namespace omni_controls::rac1::connect
