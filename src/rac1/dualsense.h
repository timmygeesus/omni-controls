// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the DualSense itself (1.2.730): sends its triggers' feels (trigger_feel.h) and reads how far they are
// pulled. OpenRAC gives a mod neither, so the mod opens the pad beside it: Windows hands every program its own copy of
// what the pad sends, and a report here changes the triggers alone. Windows only; elsewhere there is never a pad.
//
// All of it runs on a thread of its own, so looking for the pad and waiting for it never hold the game up. That thread
// calls nothing of OpenRAC's (a mod may not, off the game's thread): it leaves its news here for the game's.
#ifndef OMNI_RAC1_DUALSENSE_H
#define OMNI_RAC1_DUALSENSE_H

#include <cstdint>

#include "rac1/trigger_feel.h"

namespace omni_controls::rac1::dualsense {

enum class Side { Left, Right };
enum class Link { None, Cable, Wireless, Refused };  // (Refused: Windows wouldn't open the pad for the mod)

// The feels the triggers should have now: every pad poll. Not asked for half a second (the game stopped, loading, or gone
// to a menu of OpenRAC's), both triggers go back to normal by themselves. Sent again when something else has switched a
// trigger's feel off meanwhile.
void want(const trigger_feel::Block& left, const trigger_feel::Block& right);

// Where a trigger is now. False: no pad, nothing heard from it for a moment, or it doesn't have the feel `expected`
// yet (its mark means nothing then).
bool pull(Side side, const trigger_feel::Block& expected, trigger_feel::Pull& out);

Link link();

// The program is ending: both triggers back to normal, the pad let go.
void stop();

}  // namespace omni_controls::rac1::dualsense

#endif  // OMNI_RAC1_DUALSENSE_H
