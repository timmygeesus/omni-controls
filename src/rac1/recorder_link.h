// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the recorder's link (Debug, 1.2.365). The recorder (a program of its own beside
// the mod, Record.bat) records a game window's picture and the controller; in OpenRAC it asks the
// mod, through a file in the mod's folder, for two more things, each its own Debug setting:
//
//   "Recorder: game log" (recorder_log): while the recorder records, one line a game tick in
//     recorder-game.csv (camera, Ratchet, sticks: game.cpp's fields), ended with "# end".
//   "Recorder: controller replay" (controller_replay): plays a recorded controller file
//     (replay.csv, the recorder's controller.csv) into the game, from the moment the recorder
//     starts; the real controller is ignored while it plays (tag ControllerReplay).
//
// The file the recorder writes while it records is recorder.txt: "start <seconds>" (its clock,
// QueryPerformanceCounter's, the one this file reads too), "log", and "replay" when it replays.
// It is gone when the recorder stops. Times in both files are seconds since that start.
//
// The recorder's controller file is XInput's (pad 0): buttons, triggers 0-255, sticks
// -32768..32767 with up and right +. It is pressed into the pad report as OpenRAC's controller
// would (move/pad.h's report: bytes 0-1 the buttons, 0 = pressed; 2-5 the sticks, right then left;
// 6-17 the pressures). The sticks are shaped as OpenRAC shapes a real one (stick_bytes, measured in
// 1.2.367: 1.2.365-366 sent them straight, so a half push fell in the game's dead zone).
#ifndef OMNI_RAC1_RECORDER_LINK_H
#define OMNI_RAC1_RECORDER_LINK_H

#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::recorder_link {

// At load, before every other pad callback (the replay presses the buttons first, so the rest
// read them as the controller's). `header`: game.cpp's field names, for the log's first line.
// False with `why` when it can't work (no folder for the mod).
bool load(openrac::Mod& mod, bool log, bool replay, const std::string& header, std::string& why);

// Whether the recorder asks for the game's log now (game.cpp then gives a line each tick).
bool logging();

// One tick's fields (game.cpp's, comma separated); the time and the pad report's bytes are added.
void write(const std::string& fields);

// Whether a controller replay plays now.
bool replaying();

}  // namespace omni_controls::rac1::recorder_link

#endif  // OMNI_RAC1_RECORDER_LINK_H
