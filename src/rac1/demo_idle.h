// SPDX-License-Identifier: GPL-3.0-or-later
//
// The weapon demo idles (demo_idle.cpp): standing still with the Blaster (or the R.Y.N.O.) in
// hand, after a few seconds with the stick and buttons left alone, Ratchet plays that weapon's
// pause menu demo (the item demo animation from the disc, demo_clip.h), whole, then eases back into
// his own idle. Any input, another move or another item blends it out. A picture only: nothing
// about play changes. Each weapon has its own setting.
#ifndef G1_UYA_MOVEMENT_DEMO_IDLE_H
#define G1_UYA_MOVEMENT_DEMO_IDLE_H

#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::demo_idle {

// Each weapon's setting (read in game.cpp's read_options, as every setting is).
struct Settings {
    bool blaster = false;     // blaster_demo_idle
    bool ryno = false;        // ryno_demo_idle
    bool browser = false;     // demo_browser (Debug): [ and ] play each item demo, named on screen
};

// Takes a callback after each game tick. True if any weapon's idle (the list in demo_idle.cpp) or
// the demo browser is on.
bool load(openrac::Mod& mod, const Settings& settings, bool trace);

// ", Blaster demo idle" and so on, one for each weapon whose setting is on (the log's summary).
std::string summary();

// For the trace: the demo idle's last tick.
std::string trace_note();

}  // namespace omni_controls::rac1::demo_idle

#endif  // G1_UYA_MOVEMENT_DEMO_IDLE_H
