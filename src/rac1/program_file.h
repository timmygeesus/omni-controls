// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: a file that one of the developer programs keeps in the mod's data folder and touches each second while
// it runs (developer_link.h, trigger_tuning.h). The program is running while the file's time has changed in the last
// five seconds, by this game's own clock: a file left behind by a program that stopped never counts.
#ifndef OMNI_RAC1_PROGRAM_FILE_H
#define OMNI_RAC1_PROGRAM_FILE_H

#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>

namespace omni_controls::rac1 {

class ProgramFile {
public:
    // Each file's last line: a file without it is half-written.
    static constexpr const char* kEnd = "# end";

    ProgramFile() = default;
    explicit ProgramFile(std::string path) : m_path(std::move(path)) {}
    const std::string& path() const { return m_path; }

    // Asked about twice a second.
    bool running() {
        namespace fs = std::filesystem;
        std::error_code e;
        const auto time = fs::last_write_time(fs::u8path(m_path), e);
        if (e) {
            m_seen = false;
        } else {
            if (m_seen && time != m_time) {
                m_touched = true;
                m_touched_at = Clock::now();
            }
            m_seen = true;
            m_time = time;
        }
        return m_seen && m_touched && Clock::now() - m_touched_at < std::chrono::seconds(5);
    }

private:
    using Clock = std::chrono::steady_clock;
    std::string m_path;
    bool m_seen = false;     // the file was there at the last ask, with this time:
    std::filesystem::file_time_type m_time{};
    bool m_touched = false;  // its time has changed since the mod first saw it
    Clock::time_point m_touched_at{};
};

}  // namespace omni_controls::rac1

#endif  // OMNI_RAC1_PROGRAM_FILE_H
