// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the triggers' feels from the Trigger Maker, live (trigger_tuning.h).
#include "rac1/trigger_tuning.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>

#include "rac1/mod_files.h"
#include "rac1/program_file.h"

namespace omni_controls::rac1::trigger_tuning {

namespace {
namespace fs = std::filesystem;
using trigger_feel::Block;
using Feels = std::map<std::pair<Moment, int>, Block>;

constexpr int kPollEvery = 25;  // pad polls: about twice a second
constexpr int kAnyWeapon = -1;

openrac::Mod* s_mod = nullptr;
ProgramFile s_file;
std::string s_status_file;
Feels s_feels;
bool s_running = false;
int s_polls = 0;

bool read_moment(const std::string& word, Moment& moment) {
    moment = word == "shoot" ? Moment::Shoot : word == "empty" ? Moment::Empty : Moment::Strafe;
    return word == "shoot" || word == "empty" || word == "strafe";
}

// The program's whole file. False when it isn't whole (written just now: the last read stands).
bool read_feels(Feels& out) {
    std::ifstream in(fs::u8path(s_file.path()));
    std::string line;
    while (std::getline(in, line)) {
        if (mod_files::trim(line) == ProgramFile::kEnd) {
            return true;
        }
        std::istringstream words(line);
        std::string word, hex;
        int item = 0;
        Moment moment;
        Block block;
        if (words >> word >> item >> hex && read_moment(word, moment) && trigger_feel::from_hex(hex, block)) {
            out[{moment, item}] = block;
        }
    }
    return false;
}
}  // namespace

void load(openrac::Mod& mod) {
    s_mod = &mod;
    s_feels.clear();
    s_running = false;
    std::string why;  // (not said: the program says itself that the game doesn't answer)
    const std::string dir = mod_files::data_folder(mod, why);
    const auto file = [&dir](const char* name) { return dir.empty() ? "" : (fs::u8path(dir) / name).u8string(); };
    s_file = ProgramFile(file("trigger-feels.txt"));
    s_status_file = file("trigger-status.txt");
}

void poll(int holding) {
    if (s_file.path().empty() || ++s_polls < kPollEvery) {
        return;
    }
    s_polls = 0;
    const bool running = s_file.running();
    if (running) {
        Feels read;
        if (read_feels(read)) {
            s_feels = std::move(read);
        }
        std::ofstream(fs::u8path(s_status_file), std::ios::binary | std::ios::trunc) << "holding = " << holding << "\n";
    } else {
        s_feels.clear();
    }
    if (running != s_running) {
        s_running = running;
        s_mod->info(running ? "Triggers: the Trigger Maker is running; its feels are in use"
                            : "Triggers: the Trigger Maker closed; the mod's own feels are back");
    }
}

const Block* find(Moment moment, int item) {
    auto it = s_feels.find({moment, item});
    if (it == s_feels.end()) {
        it = s_feels.find({moment, kAnyWeapon});
    }
    return it == s_feels.end() ? nullptr : &it->second;
}

}  // namespace omni_controls::rac1::trigger_tuning
