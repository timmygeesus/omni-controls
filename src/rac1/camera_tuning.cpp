// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: live camera tuning (camera_tuning.h says what and how).
#include "rac1/camera_tuning.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace omni_controls::rac1::camera_tuning {

namespace {

namespace fs = std::filesystem;

struct Number {
    const char* name;
    float* value;
    float scale;
    const char* note;
};

std::vector<Number> s_numbers;
openrac::Mod* s_mod = nullptr;
std::string s_file;
fs::file_time_type s_file_time{};
int s_frames = 0;

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return "";
    }
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// A number as the file shows it (no trailing zeros).
std::string shown(const Number& n) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.4g", static_cast<double>(*n.value / n.scale));
    return buf;
}

bool write_file() {
    std::ofstream out(fs::u8path(s_file), std::ios::binary | std::ios::trunc);
    out << "# Omni Controls: live camera tuning. Change a number and save: the game uses it within a second.\n"
           "# Written afresh each time the game starts (from the launcher's settings and the mod's own numbers).\n\n";
    for (const Number& n : s_numbers) {
        out << n.name << " = " << shown(n) << "    # " << n.note << "\n";
    }
    return static_cast<bool>(out);
}

// Reads the file; each number it names and can read is used, and each change is logged.
void read_file() {
    std::ifstream in(fs::u8path(s_file));
    if (!in) {
        return;
    }
    std::string line, changes;
    while (std::getline(in, line)) {
        const auto hash = line.find('#');
        line = trim(hash == std::string::npos ? line : line.substr(0, hash));
        const auto eq = line.find('=');
        if (line.empty() || eq == std::string::npos) {
            continue;
        }
        const std::string name = trim(line.substr(0, eq));
        const std::string text = trim(line.substr(eq + 1));
        Number* found = nullptr;
        for (Number& n : s_numbers) {
            if (name == n.name) {
                found = &n;
            }
        }
        if (found == nullptr) {
            s_mod->warn("Live camera tuning: no number called \"" + name + "\".");
            continue;
        }
        char* end = nullptr;
        const float v = std::strtof(text.c_str(), &end);
        if (end == text.c_str() || !std::isfinite(v)) {
            s_mod->warn("Live camera tuning: \"" + text + "\" isn't a number (" + name + ").");
            continue;
        }
        const std::string before = shown(*found);
        *found->value = v * found->scale;
        if (shown(*found) != before) {
            changes += (changes.empty() ? "" : ", ") + name + " " + before + " -> " + shown(*found);
        }
    }
    if (!changes.empty()) {
        s_mod->info("Live camera tuning: " + changes);
    }
}

}  // namespace

void watch() {
    if (s_file.empty() || ++s_frames < 30) {
        return;
    }
    s_frames = 0;
    std::error_code e;
    const auto time = fs::last_write_time(fs::u8path(s_file), e);
    if (e || time == s_file_time) {
        return;
    }
    s_file_time = time;
    read_file();
}

void add(const char* name, float* value, float scale, const char* note) {
    for (Number& n : s_numbers) {  // (loaded again: the same line, not a second one)
        if (std::string(n.name) == name) {
            n = {name, value, scale, note};
            return;
        }
    }
    s_numbers.push_back({name, value, scale, note});
}

bool load(openrac::Mod& mod, std::string& why) {
    s_mod = &mod;
    if (!mod.has_api_11() || mod.api().data_dir == nullptr) {  // (the test host has no folder call)
        why = "this OpenRAC can't give the mod a folder";
        return false;
    }
    const std::string dir = mod.data_dir();
    if (dir.empty()) {
        why = "OpenRAC gave the mod no folder";
        return false;
    }
    s_file = (fs::u8path(dir) / "camera.txt").u8string();
    if (!write_file()) {
        why = "couldn't write " + s_file;
        return false;
    }
    std::error_code e;
    s_file_time = fs::last_write_time(fs::u8path(s_file), e);
    mod.info("Live camera tuning: " + s_file + " (change a number and save; read again within a second)");
    return true;
}

}  // namespace omni_controls::rac1::camera_tuning
