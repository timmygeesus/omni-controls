// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: what every part that keeps a text file in the mod's own data folder shares (bindings.txt,
// camera.txt, the recorder's and the developer program's files): where the folder is, a line's text without
// the blanks round it, and a path as a log line may show it.
#ifndef OMNI_RAC1_MOD_FILES_H
#define OMNI_RAC1_MOD_FILES_H

#include <cctype>
#include <cstdlib>
#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::mod_files {

// `s` without the blanks, tabs and line ends at its two ends.
inline std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return "";
    }
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// The mod's own data folder; "" with the reason in `why` when this OpenRAC gives none.
inline std::string data_folder(openrac::Mod& mod, std::string& why) {
    if (!mod.has_api_11() || mod.api().data_dir == nullptr) {  // (the test host has no folder call)
        why = "this OpenRAC can't give the mod a folder";
        return "";
    }
    const std::string dir = mod.data_dir();
    if (dir.empty()) {
        why = "OpenRAC gave the mod no folder";
    }
    return dir;
}

// A file's path as a log line shows it: the player's own folder written as its variable (%LOCALAPPDATA%, ~ ...), so a
// log that is shared doesn't give the player's user name. The line still says where the file is.
inline std::string for_log(const std::string& path) {
    struct Home {
        const char* variable;
        const char* shown;
    };
    static const Home k_homes[] = {
        {"LOCALAPPDATA", "%LOCALAPPDATA%"}, {"APPDATA", "%APPDATA%"}, {"USERPROFILE", "%USERPROFILE%"}, {"HOME", "~"}};
    const auto same = [](char a, char b) {
        const bool slash_a = a == '/' || a == '\\', slash_b = b == '/' || b == '\\';
        return (slash_a && slash_b)
               || std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    for (const Home& home : k_homes) {
        const char* value = std::getenv(home.variable);
        const std::string folder = value != nullptr ? value : "";
        if (folder.size() < 2 || path.size() <= folder.size()) {
            continue;
        }
        bool inside = path[folder.size()] == '/' || path[folder.size()] == '\\';
        for (std::size_t i = 0; inside && i < folder.size(); ++i) {
            inside = same(path[i], folder[i]);
        }
        if (inside) {
            return home.shown + path.substr(folder.size());
        }
    }
    return path;
}

}  // namespace omni_controls::rac1::mod_files

#endif  // OMNI_RAC1_MOD_FILES_H
