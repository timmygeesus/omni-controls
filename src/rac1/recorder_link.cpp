// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the recorder's link (recorder_link.h says what and how).
#include "rac1/recorder_link.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>  // QueryPerformanceCounter: the recorder's clock
#else
#include <time.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

#include <cmath>

#include "rac1/data/memory.h"
#include "rac1/stick_shape.h"
#include "rac1/tags.h"
#include "version.h"

namespace omni_controls::rac1::recorder_link {

namespace {

namespace fs = std::filesystem;

// The recorder's clock, in seconds.
double now() {
#ifdef _WIN32
    LARGE_INTEGER count, frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(count.QuadPart) / static_cast<double>(frequency.QuadPart);
#else
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
#endif
}

// One line of the controller file: XInput's pad as it was from `t` on.
struct Sample {
    double t;
    std::uint16_t buttons;
    std::uint8_t lt, rt;
    std::int16_t lx, ly, rx, ry;
};
using Samples = std::vector<Sample>;

// XInput's buttons as the game's (memory.h), and each one's pressure among the report's analog
// values (move/pad.h's numbering: the report's byte is the slot + 2), -1 for none. The triggers are
// L2 and R2 (kTriggerPress), their pressure the trigger's.
struct Press {
    std::uint16_t xinput;
    std::uint32_t button;
    int pressure;
};
constexpr Press kPresses[] = {
    {0x0020, OMNI_PAD_SELECT, -1},   {0x0040, OMNI_PAD_L3, -1},      {0x0080, OMNI_PAD_R3, -1},
    {0x0010, OMNI_PAD_START, -1},    {0x0001, OMNI_PAD_UP, 6},       {0x0008, OMNI_PAD_RIGHT, 4},
    {0x0002, OMNI_PAD_DOWN, 7},      {0x0004, OMNI_PAD_LEFT, 5},     {0x0100, OMNI_PAD_L1, 12},
    {0x0200, OMNI_PAD_R1, 13},       {0x8000, OMNI_PAD_TRIANGLE, 8}, {0x2000, OMNI_PAD_CIRCLE, 9},
    {0x1000, OMNI_PAD_CROSS, 10},    {0x4000, OMNI_PAD_SQUARE, 11},
};
constexpr int kTriggerPress = 30;       // XInput's own (XINPUT_GAMEPAD_TRIGGER_THRESHOLD)
constexpr int kL2Pressure = 14, kR2Pressure = 15;
constexpr double kEndAfter = 1.0;       // the replay lets go this long after its last line

openrac::Mod* s_mod = nullptr;
bool s_log_on = false;
bool s_replay_on = false;
std::string s_header;
std::string s_flag, s_log_path, s_replay_path;
fs::file_time_type s_flag_time{};

bool s_active = false;  // the recorder is recording (its file is there)
double s_start = 0.0;   // its start, the recorder's clock
long s_ticks = 0;
std::ofstream s_log;

// Read by the pad callback, which may run on another thread than the frame's.
std::shared_ptr<const Samples> s_samples;
std::atomic<bool> s_playing{false};
std::atomic<bool> s_ended{false};
std::atomic<double> s_play_start{0.0};
std::atomic<std::uint64_t> s_report{0};  // the pad report's bytes 0-5 as the game got them last

// A stick as OpenRAC sends a real one: stick_shape::openrac_bytes (measured in 1.2.367).

void press(const Sample& s, std::uint8_t* report, int size) {
    std::uint32_t held = 0;
    for (const Press& p : kPresses) {
        held |= (s.buttons & p.xinput) != 0 ? p.button : 0u;
    }
    held |= s.lt > kTriggerPress ? static_cast<std::uint32_t>(OMNI_PAD_L2) : 0u;
    held |= s.rt > kTriggerPress ? static_cast<std::uint32_t>(OMNI_PAD_R2) : 0u;
    report[0] = static_cast<std::uint8_t>(~(held >> 8) & 0xFFu);  // 0 = pressed
    report[1] = static_cast<std::uint8_t>(~held & 0xFFu);
    stick_shape::openrac_bytes(s.rx, s.ry, report[2], report[3]);
    stick_shape::openrac_bytes(s.lx, s.ly, report[4], report[5]);
    if (size >= 18) {
        for (const Press& p : kPresses) {
            if (p.pressure >= 0) {
                report[p.pressure + 2] = (held & p.button) != 0 ? 0xFF : 0x00;
            }
        }
        report[kL2Pressure + 2] = s.lt;
        report[kR2Pressure + 2] = s.rt;
    }
}

void on_report(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 6) {
        return;
    }
    if (s_playing.load()) {
        const std::shared_ptr<const Samples> samples = std::atomic_load(&s_samples);
        const double t = now() - s_play_start.load();
        if (!samples || samples->empty() || t > samples->back().t + kEndAfter) {
            s_playing = false;
            s_ended = true;
        } else {
            // The newest line at or before now (the lines are in time order).
            auto it = std::upper_bound(samples->begin(), samples->end(), t,
                                       [](double at, const Sample& s) { return at < s.t; });
            press(it == samples->begin() ? Sample{0.0, 0, 0, 0, 0, 0, 0, 0} : *(it - 1), report, size);
        }
    }
    std::uint64_t bytes = 0;
    for (int i = 0; i < 6; ++i) {
        bytes |= static_cast<std::uint64_t>(report[i]) << (8 * i);
    }
    s_report = bytes;
}

// The recorder's controller file: "t,buttons,lt,rt,lx,ly,rx,ry" lines (others skipped).
std::shared_ptr<const Samples> read_samples() {
    std::ifstream in(fs::u8path(s_replay_path));
    auto samples = std::make_shared<Samples>();
    std::string line;
    while (std::getline(in, line)) {
        double t = 0.0;
        int v[7] = {};
        if (std::sscanf(line.c_str(), "%lf,%d,%d,%d,%d,%d,%d,%d", &t, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) != 8) {
            continue;
        }
        samples->push_back({t, static_cast<std::uint16_t>(v[0]), static_cast<std::uint8_t>(v[1]),
                            static_cast<std::uint8_t>(v[2]), static_cast<std::int16_t>(v[3]),
                            static_cast<std::int16_t>(v[4]), static_cast<std::int16_t>(v[5]),
                            static_cast<std::int16_t>(v[6])});
    }
    std::stable_sort(samples->begin(), samples->end(), [](const Sample& a, const Sample& b) { return a.t < b.t; });
    return samples;
}

void stop() {
    s_playing = false;
    if (s_log.is_open()) {
        s_log << "# end\n";
        s_log.close();
        s_mod->info("Recorder: stopped; " + std::to_string(s_ticks) + " game ticks logged");
    } else {
        s_mod->info("Recorder: stopped");
    }
    s_active = false;
}

void begin(double start, bool log, bool replay) {
    s_active = true;
    s_start = start;
    s_ticks = 0;
    if (log && s_log_on) {
        s_log.open(fs::u8path(s_log_path), std::ios::binary | std::ios::trunc);
        if (s_log) {
            s_log << "# Omni Controls " OMNI_CONTROLS_VERSION ": the game, one line a game tick. t = seconds since the "
                     "recorder's start; the bytes are the pad report as the game got it (the replay's, while it plays).\n"
                  << "t,tick," << s_header << ",b0,b1,rx_byte,ry_byte,lx_byte,ly_byte,replay\n";
            s_mod->info("Recorder: writing the game's log to " + s_log_path);
        } else {
            s_mod->warn("Recorder: couldn't write " + s_log_path);
        }
    } else if (log) {
        s_mod->info("Recorder: recording; no game log (Debug setting \"Recorder: game log\" is off)");
    }
    if (replay && s_replay_on) {
        std::shared_ptr<const Samples> samples = read_samples();
        if (samples->empty()) {
            s_mod->warn("Recorder: nothing to replay in " + s_replay_path);
        } else {
            std::atomic_store(&s_samples, samples);
            s_play_start = start;
            s_playing = true;
            char line[160];
            std::snprintf(line, sizeof line, "Recorder: replaying the controller (%zu changes, %.1f s)", samples->size(),
                          samples->back().t);
            s_mod->info(line);
        }
    } else if (replay) {
        s_mod->warn("Recorder: asked to replay, but the Debug setting \"Recorder: controller replay\" is off");
    }
}

// Each frame: the recorder's file, read again when it changed; gone = the recording ended.
void frame() {
    if (s_ended.exchange(false)) {
        s_mod->info("Recorder: the controller replay ended");
    }
    std::error_code e;
    const auto time = fs::last_write_time(fs::u8path(s_flag), e);
    if (e) {
        if (s_active) {
            stop();
        }
        return;
    }
    if (s_active && time == s_flag_time) {
        return;
    }
    s_flag_time = time;
    std::ifstream in(fs::u8path(s_flag));
    std::string word;
    double start = 0.0;
    bool have_start = false, log = false, replay = false;
    while (in >> word) {
        if (word == "start") {
            have_start = static_cast<bool>(in >> start);
        }
        log = log || word == "log";
        replay = replay || word == "replay";
    }
    if (!have_start || (s_active && start == s_start)) {
        return;  // still being written, or the same recording
    }
    if (s_active) {
        stop();
    }
    begin(start, log, replay);
}

}  // namespace

bool load(openrac::Mod& mod, bool log, bool replay, const std::string& header, std::string& why) {
    s_mod = &mod;
    s_log_on = log;
    s_replay_on = replay;
    s_header = header;
    s_active = false;
    s_playing = false;
    if (!mod.has_api_11() || mod.api().data_dir == nullptr) {  // (the test host has no folder call)
        why = "this OpenRAC can't give the mod a folder";
        return false;
    }
    const std::string dir = mod.data_dir();
    if (dir.empty()) {
        why = "OpenRAC gave the mod no folder";
        return false;
    }
    s_flag = (fs::u8path(dir) / "recorder.txt").u8string();
    s_log_path = (fs::u8path(dir) / "recorder-game.csv").u8string();
    s_replay_path = (fs::u8path(dir) / "replay.csv").u8string();
    std::error_code e;
    fs::remove(fs::u8path(s_flag), e);  // a recorder that stopped without tidying up
    tags::provide(tags::Tag::ControllerReplay, [] { return s_playing.load(); });
    if (replay) {
        mod.on_pad([](int port, std::uint8_t* report, int size) { on_report(port, report, size); });
    } else if (log) {
        mod.on_pad([](int port, std::uint8_t* report, int size) {  // only to log the bytes
            if (port == 0 && size >= 6) {
                std::uint64_t bytes = 0;
                for (int i = 0; i < 6; ++i) {
                    bytes |= static_cast<std::uint64_t>(report[i]) << (8 * i);
                }
                s_report = bytes;
            }
        });
    }
    mod.on_frame([] { frame(); });
    mod.info(std::string("Recorder link: ") + (log ? "game log" : "") + (log && replay ? " and " : "")
             + (replay ? "controller replay" : "") + ", from " + dir);
    return true;
}

bool logging() { return s_log.is_open(); }

void write(const std::string& fields) {
    if (!s_log.is_open()) {
        return;
    }
    const std::uint64_t b = s_report.load();
    char head[48], tail[64];
    std::snprintf(head, sizeof head, "%.4f,%ld,", now() - s_start, ++s_ticks);
    std::snprintf(tail, sizeof tail, ",%u,%u,%u,%u,%u,%u,%d\n", static_cast<unsigned>(b & 0xFF),
                  static_cast<unsigned>((b >> 8) & 0xFF), static_cast<unsigned>((b >> 16) & 0xFF),
                  static_cast<unsigned>((b >> 24) & 0xFF), static_cast<unsigned>((b >> 32) & 0xFF),
                  static_cast<unsigned>((b >> 40) & 0xFF), s_playing.load() ? 1 : 0);
    s_log << head << fields << tail;
}

bool replaying() { return s_playing.load(); }

}  // namespace omni_controls::rac1::recorder_link
