// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mod's settings in the game (owner, 1.2.520). A tab "Omni Controls" in OpenRAC's own menu (the
// overlay opened over the game) with every setting of the manifest, under its launcher section: a switch for each
// on/off setting, a choice for each choice setting, and for each number a choice that steps through its range (the
// launcher's slider). A change is saved into the launcher's settings at once (the next start has it, and the
// launcher shows it); the launcher's own changes while the game runs move the tab's rows too.
// The table of settings is made from the manifest at build time (tools/make_settings_table.py), so every setting
// is in the tab with no code of its own.
// Every setting counts while playing (1.2.524, connect.h), except the few game.cpp lists as start-only, whose rows
// say "(next start)".
#ifndef OMNI_RAC1_SETTINGS_MENU_H
#define OMNI_RAC1_SETTINGS_MENU_H

#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::settings_menu {

// Which settings count while playing (all but game.cpp's start-only list), and what runs once a setting changed
// (at a tick boundary): it returns false while it waits for a quiet moment, and is asked again each tick boundary
// until it returns true. `poll`, asked each tick boundary, says whether settings changed elsewhere (the Omni Controls
// Developer program, developer_link.h): handled as a change in the tab.
struct Live {
    bool (*is_live)(const char* key);
    bool (*changed)();
    bool (*poll)();
};

// During load: adds the tab. False (and `why` says so) when the port has no such menu.
bool load(openrac::Mod& mod, bool trace, const Live& live, std::string& why);

}  // namespace omni_controls::rac1::settings_menu

#endif  // OMNI_RAC1_SETTINGS_MENU_H
