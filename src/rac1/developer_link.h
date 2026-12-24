// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the link to the Omni Controls Developer program (owner, 1.2.528). The program is a window of its own
// (developer/ in the working folder; never in the public upload) with a switch or slider for every setting: the
// player's (openrac-mod.json) and every one players don't see (developer-settings.json). Its changes are temporary:
// they last while it runs, and the saved settings are never touched.
//
// The program writes its changes to developer-changes.txt in the mod's data folder and touches the file each second
// while it runs. The mod reads it twice a second (poll), and the settings pass takes those values over the launcher's
// and the developer settings' own (game.cpp SettingReader). The program closed (the file gone) or crashed (not touched for 5 seconds):
// every change goes. The mod writes back developer-status.txt: every setting's value as the game uses it now, and
// which of the program's changes it has taken (the program shows "applied" or "waiting"). Each change taken shows on
// screen for a few seconds.
#ifndef OMNI_RAC1_DEVELOPER_LINK_H
#define OMNI_RAC1_DEVELOPER_LINK_H

#include <string>
#include <utility>
#include <vector>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::developer_link {

// Every setting's value as one settings pass took it: (key, value as the files write it: true/false, a number, a
// choice's value).
using Used = std::vector<std::pair<std::string, std::string>>;

// The start's pass only, before overlay::start: finds the data folder and adds the on-screen note's drawer. False
// when there is no folder (the test host): the program then changes nothing. Opt-in: game.cpp calls it only with
// OPENRAC_UYA_MOVEMENT_DEVELOPER=1 in the environment; never called, every function below does nothing.
bool load(openrac::Mod& mod);

// The program's value for setting `key` (nullptr: it doesn't change it).
const std::string* change_for(const char* key);

// At each tick boundary: reads the program's file when due. True when its changes differ from those the last
// settings pass took (the settings pass should run again, at a quiet moment).
bool poll();

// After each settings pass: writes the status file, and when the program's changes were new, shows on screen what
// changed.
void taken(const Used& used);

}  // namespace omni_controls::rac1::developer_link

#endif  // OMNI_RAC1_DEVELOPER_LINK_H
