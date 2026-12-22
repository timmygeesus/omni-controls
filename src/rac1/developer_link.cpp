// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the link to the Omni Controls Developer program (developer_link.h says what and how).
#include "rac1/developer_link.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

#include "settings_table.h"
#include "version.h"
#include "rac1/overlay.h"

namespace omni_controls::rac1::developer_link {

namespace {

namespace fs = std::filesystem;
using Changes = std::map<std::string, std::string>;
using Clock = std::chrono::steady_clock;

constexpr const char* kChangesFile = "developer-changes.txt";  // the program's
constexpr const char* kStatusFile = "developer-status.txt";    // the mod's
constexpr const char* kEnd = "# end";                          // each file's last line: a file without it is half-written
constexpr int kPollTicks = 25;                                 // read twice a second or so
constexpr auto kStale = std::chrono::seconds(5);               // not touched this long: the program is gone
constexpr auto kNoteTime = std::chrono::seconds(4);            // how long a note stays on screen
constexpr int kNoteLines = 5;                                  // settings named in a note (then "and N more")

openrac::Mod* s_mod = nullptr;
bool s_trace = false;
std::string s_changes_file, s_status_file;
Changes s_changes;        // the program's changes, as last read
Changes s_taken;          // those the last settings pass took
long s_number = 0;        // the program's change count (its "change" line), as last read
long s_taken_number = 0;  // ... as the last settings pass took it
bool s_present = false;   // the program runs (its file was touched in the last kStale)
bool s_seen = false;      // the file was there at the last poll, with this time:
fs::file_time_type s_seen_time{};
bool s_touched = false;   // its time has changed since the mod first saw it (a file left behind never counts)
Clock::time_point s_touched_at{};
int s_ticks = 0;
int s_beats = 0;
Used s_used;              // every setting's value as the last settings pass took it
std::vector<std::string> s_note;
Clock::time_point s_note_until{};

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return "";
    }
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Reads the program's file. False when it can't be read whole (written just now: the last read stands).
bool read_changes(Changes& out, long& number) {
    std::ifstream in(fs::u8path(s_changes_file));
    if (!in) {
        return false;
    }
    std::string line;
    bool ended = false;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line == kEnd) {
            ended = true;
            break;
        }
        const auto eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) {
            continue;
        }
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));
        if (key == "change") {
            number = std::strtol(value.c_str(), nullptr, 10);
        } else if (!key.empty() && !value.empty()) {
            out[key] = value;
        }
    }
    return ended;
}

void write_status() {
    if (s_status_file.empty()) {
        return;
    }
    std::ofstream out(fs::u8path(s_status_file), std::ios::binary | std::ios::trunc);
    out << "# Omni Controls: the settings as the game uses them now. Written by the mod for the Omni Controls "
           "Developer program.\n"
        << "version = " << OMNI_CONTROLS_VERSION << "\n"
        << "taken = " << s_taken_number << "\n"
        << "waiting = " << (s_changes != s_taken || s_number != s_taken_number ? 1 : 0) << "\n";
    for (const auto& [key, value] : s_used) {
        out << key << " = " << value << "\n";
    }
    out << kEnd << "\n";
}

// A setting's name and its value as the player reads it (on/off, a choice's name, a number).
std::string shown(const std::string& key, const std::string& value) {
    const char* name = key.c_str();
    int type = -1, count = 0;
    const char* const* values = nullptr;
    const char* const* names = nullptr;
    for (const OmniSettingInfo& s : k_omni_settings) {
        if (key == s.key) {
            name = s.name, type = s.type, count = s.choice_count, values = s.choice_values, names = s.choice_names;
        }
    }
    for (const OmniHiddenSetting& s : k_omni_hidden) {
        if (key == s.key) {
            name = s.name, type = s.type, count = s.choice_count, values = s.choice_values, names = s.choice_names;
        }
    }
    std::string said = value;
    if (type == 0) {
        said = value == "true" ? "on" : "off";
    }
    for (int i = 0; i < count; ++i) {
        if (value == values[i]) {
            said = names[i];
        }
    }
    return std::string(name) + ": " + said;
}

// The note: what this settings pass changed, against the last.
void make_note(const Used& before, const Used& now) {
    std::vector<std::string> lines;
    for (const auto& [key, value] : now) {
        bool same = false;
        for (const auto& [k, v] : before) {
            if (k == key) {
                same = v == value;
                break;
            }
        }
        if (!same) {
            lines.push_back(shown(key, value));
        }
    }
    s_note.clear();
    s_note.push_back(s_changes.empty() ? "Omni Controls Developer closed: your own settings are back"
                                       : "Omni Controls Developer");
    if (lines.empty()) {
        s_note.push_back("(nothing the game uses changed)");
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i == kNoteLines && lines.size() > kNoteLines + 1) {
            s_note.push_back("and " + std::to_string(lines.size() - i) + " more");
            break;
        }
        s_note.push_back(lines[i]);
    }
    s_note_until = Clock::now() + kNoteTime;
    std::string log;
    for (const std::string& line : lines) {
        log += (log.empty() ? "" : ", ") + line;
    }
    s_mod->info(std::string(s_changes.empty() ? "Developer program closed, back to the saved settings: "
                                              : "Developer program changes taken: ")
                + (log.empty() ? "nothing the game uses changed" : log));
}

void draw(void* /*user*/, const openrac_overlay* o) {
    if (s_note.empty() || !o->rect || !o->text) {
        return;
    }
    if (Clock::now() > s_note_until) {
        s_note.clear();
        return;
    }
    constexpr float kHeight = 10.0f, kGap = 2.0f, kTop = 28.0f, kMiddle = 256.0f;
    float widest = 0.0f;
    for (const std::string& line : s_note) {
        const float w = o->text_width ? o->text_width(o->context, kHeight, line.c_str()) : 0.0f;
        widest = std::max(widest, w > 0.0f ? w : 6.0f * static_cast<float>(line.size()));
    }
    const float left = kMiddle - widest * 0.5f;
    const float tall = static_cast<float>(s_note.size()) * (kHeight + kGap);
    o->rect(o->context, left - 5.0f, kTop - 3.0f, widest + 10.0f, tall + 4.0f, 0x000000B0u);
    float y = kTop;
    for (std::size_t i = 0; i < s_note.size(); ++i) {
        o->text(o->context, left, y, kHeight, i == 0 ? 0xFFD030FFu : 0xFFFFFFFFu, s_note[i].c_str());
        y += kHeight + kGap;
    }
}

}  // namespace

bool load(openrac::Mod& mod, bool trace) {
    s_mod = &mod;
    s_trace = trace;
    s_changes.clear();
    s_taken.clear();
    s_number = s_taken_number = 0;
    s_present = s_seen = s_touched = false;
    s_used.clear();
    s_note.clear();
    s_changes_file.clear();
    s_status_file.clear();
    if (!mod.has_api_11() || mod.api().data_dir == nullptr) {  // (the test host has no folder call)
        return false;
    }
    const std::string dir = mod.data_dir();
    if (dir.empty()) {
        return false;
    }
    s_changes_file = (fs::u8path(dir) / kChangesFile).u8string();
    s_status_file = (fs::u8path(dir) / kStatusFile).u8string();
    overlay::add(draw);
    return true;
}

const std::string* change_for(const char* key) {
    const auto it = s_changes.find(key);
    return it == s_changes.end() ? nullptr : &it->second;
}

bool poll() {
    if (s_changes_file.empty() || ++s_ticks < kPollTicks) {
        return false;
    }
    s_ticks = 0;
    // The program runs while it touches its file (each second): its time changed in the last kStale, by this game's
    // own clock (a file left behind by a program that stopped never counts).
    std::error_code e;
    const auto time = fs::last_write_time(fs::u8path(s_changes_file), e);
    if (e) {
        s_seen = false;
    } else {
        if (s_seen && time != s_seen_time) {
            s_touched = true;
            s_touched_at = Clock::now();
        }
        s_seen = true;
        s_seen_time = time;
    }
    const bool present = s_seen && s_touched && Clock::now() - s_touched_at < kStale;
    if (present) {
        Changes read;
        long number = s_number;
        if (read_changes(read, number)) {
            s_changes = std::move(read);
            s_number = number;
        }
    } else {
        s_changes.clear();
    }
    if (present != s_present) {
        s_present = present;
        s_mod->info(present ? "Developer program: running; its changes last until it closes"
                            : "Developer program: closed; its changes go");
        write_status();
    }
    // While it runs, the status file is written each second or so: the program knows the game runs.
    if (present && ++s_beats >= 2) {
        s_beats = 0;
        write_status();
    }
    return s_changes != s_taken || s_number != s_taken_number;
}

void taken(const Used& used) {
    const bool program = s_changes != s_taken;
    if (program && !s_used.empty()) {
        make_note(s_used, used);
    }
    s_taken = s_changes;
    s_taken_number = s_number;
    s_used = used;
    write_status();
}

}  // namespace omni_controls::rac1::developer_link
