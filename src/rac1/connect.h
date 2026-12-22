// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: every setting changes while playing (owner, 1.2.524: "a global way").
//
// OpenRAC lets a mod take hooks and callbacks only while it loads. So the mod takes every one it could need at the
// start, whatever the settings (only those marked start-only below wait for a setting at start), and each one asks
// its feature's switch each time it runs: off, it passes straight through to the game. The settings pass (game.cpp
// configure: read the settings, hand each file its values) runs at the start and again, at a quiet moment, whenever
// a setting changes; it takes nothing then. A line that takes a hook or a callback asks `first()`.
//
// Start-only (a setting at start decides whether it is taken at all; changes count from the next start): what one
// mod alone may hold or what changes the controller's report itself: Keep moving in Quick Select (the owner's rule:
// no Quick Select hook when off, for other Quick Select mods), the Suck Cannon blast's hit watch, Keyboard bindings,
// the recorder's log and replay. game.cpp k_start_only lists their settings.
#ifndef OMNI_RAC1_CONNECT_H
#define OMNI_RAC1_CONNECT_H

namespace omni_controls::rac1::connect {

// True during the start's settings pass, the one that takes the hooks and callbacks.
bool first();
// Called by game.cpp's load: at its start (the tests load the mod several times) and once the start's pass is over.
void begin_first();
void end_first();

}  // namespace omni_controls::rac1::connect

#endif  // OMNI_RAC1_CONNECT_H
