// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the DualSense itself (dualsense.h).
#include "rac1/dualsense.h"

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// clang-format off
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
// clang-format on
#undef near
#undef far

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cwchar>
#include <vector>

namespace omni_controls::rac1::dualsense {

namespace {
using trigger_feel::Block;
using trigger_feel::Pull;

constexpr std::uint16_t kSony = 0x054C;
constexpr std::uint16_t kPads[] = {0x0CE6, 0x0DF2};  // the DualSense, the DualSense Edge
constexpr DWORD kStaleMs = 500;    // the game hasn't asked for this long: normal triggers
constexpr DWORD kLeaveMs = 5000;   // ...and for this long: the pad is let go
constexpr DWORD kLookMs = 2000;    // with no pad, how often to look for one
constexpr DWORD kHeardMs = 100;    // a pull older than this is not known
constexpr DWORD kWriteMs = 250;    // a report the pad hasn't taken by then has failed
constexpr DWORD kLostMs = 300;     // a feel sent this long ago and not on the trigger: something else took it off

// Both triggers' feels.
struct Feels {
    Block left = trigger_feel::full_block(trigger_feel::Feel::Normal);
    Block right = left;
    bool operator==(const Feels& other) const { return left == other.left && right == other.right; }
    bool operator!=(const Feels& other) const { return !(*this == other); }
};
const Feels k_normal;

// What the two threads share.
SRWLOCK s_lock = SRWLOCK_INIT;
struct Lock {
    Lock() { AcquireSRWLockExclusive(&s_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&s_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};
struct Shared {
    Feels wish;       // the game's
    DWORD wished_at = 0;
    Feels shown;      // what the pad has now
    Pull left, right;
    DWORD heard_at = 0;
} s_shared;           // (under s_lock)
std::atomic<Link> s_link{Link::None};
std::atomic<bool> s_leave{false};
HANDLE s_wake = nullptr;    // (these two: the game's thread alone, after the start)
HANDLE s_thread = nullptr;

// The system's calls, found while running: OpenRAC loads a mod only if everything it names is there.
struct Calls {
    decltype(&HidD_GetHidGuid) hid_guid = nullptr;
    decltype(&HidD_GetAttributes) attributes = nullptr;
    decltype(&HidD_GetPreparsedData) preparsed = nullptr;
    decltype(&HidD_FreePreparsedData) free_preparsed = nullptr;
    decltype(&HidP_GetCaps) caps = nullptr;
    decltype(&SetupDiGetClassDevsW) class_devs = nullptr;
    decltype(&SetupDiEnumDeviceInterfaces) interfaces = nullptr;
    decltype(&SetupDiGetDeviceInterfaceDetailW) detail = nullptr;
    decltype(&SetupDiDestroyDeviceInfoList) destroy_list = nullptr;

    bool load() {
        if (destroy_list != nullptr) {
            return true;
        }
        const HMODULE hid = LoadLibraryExW(L"hid.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const HMODULE setup = LoadLibraryExW(L"setupapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return hid != nullptr && setup != nullptr && get(hid, "HidD_GetHidGuid", hid_guid)
               && get(hid, "HidD_GetAttributes", attributes) && get(hid, "HidD_GetPreparsedData", preparsed)
               && get(hid, "HidD_FreePreparsedData", free_preparsed) && get(hid, "HidP_GetCaps", caps)
               && get(setup, "SetupDiGetClassDevsW", class_devs)
               && get(setup, "SetupDiEnumDeviceInterfaces", interfaces)
               && get(setup, "SetupDiGetDeviceInterfaceDetailW", detail)
               && get(setup, "SetupDiDestroyDeviceInfoList", destroy_list);
    }

private:
    template <class Function>
    static bool get(HMODULE library, const char* name, Function& out) {
        const FARPROC found = GetProcAddress(library, name);
        static_assert(sizeof found == sizeof out);
        std::memcpy(&out, &found, sizeof out);
        return found != nullptr;
    }
};

// The pad, open: used by the thread alone.
class Pad {
public:
    ~Pad() { close(); }
    bool is_open() const { return m_handle != INVALID_HANDLE_VALUE; }
    // Whether the pad has these feels, as far as the mod can tell.
    bool has(const Feels& feels) const { return m_sent && m_shown == feels; }

    // Looks for a pad and opens the first.
    bool find(Calls& calls) {
        GUID guid;
        calls.hid_guid(&guid);
        const HDEVINFO list = calls.class_devs(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (list == INVALID_HANDLE_VALUE) {
            return false;
        }
        bool refused = false;
        SP_DEVICE_INTERFACE_DATA item{};
        item.cbSize = sizeof item;
        for (DWORD i = 0; !is_open() && calls.interfaces(list, nullptr, &guid, i, &item); ++i) {
            DWORD size = 0;
            calls.detail(list, &item, nullptr, 0, &size, nullptr);
            if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) {
                continue;
            }
            std::vector<DWORD> room(size / sizeof(DWORD) + 1);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(room.data());
            detail->cbSize = sizeof *detail;
            // (Only Sony's are opened at all: the path names the maker.)
            if (calls.detail(list, &item, detail, size, nullptr, nullptr) && names_sony(detail->DevicePath)) {
                refused = open(calls, detail->DevicePath) || refused;
            }
        }
        calls.destroy_list(list);
        s_link = is_open() ? (m_wireless ? Link::Wireless : Link::Cable) : refused ? Link::Refused : Link::None;
        return is_open();
    }

    bool send(const Feels& wish) {
        const trigger_feel::Report r = trigger_feel::report(wish.left, wish.right, m_wireless, m_sequence++);
        std::fill(m_out.begin(), m_out.end(), std::uint8_t{0});  // (Windows wants the pad's full length)
        std::copy_n(r.bytes.begin(), std::min(r.size, m_out.size()), m_out.begin());
        OVERLAPPED io{};
        io.hEvent = m_write_done;
        DWORD wrote = 0;
        if (!WriteFile(m_handle, m_out.data(), static_cast<DWORD>(m_out.size()), nullptr, &io)
            && GetLastError() != ERROR_IO_PENDING) {
            return false;
        }
        if (WaitForSingleObject(m_write_done, kWriteMs) != WAIT_OBJECT_0) {
            CancelIoEx(m_handle, &io);
        }
        if (!GetOverlappedResult(m_handle, &io, &wrote, TRUE)) {
            return false;
        }
        m_sent = true;
        m_shown = wish;
        m_sent_at = GetTickCount();
        const Lock lock;
        s_shared.shown = wish;
        return true;
    }

    // Waits a moment for the pad's next report (or the game's next wish) and keeps what it says of the triggers.
    // False: the pad is gone.
    bool listen(DWORD ms) {
        if (!m_reading && !start_reading()) {
            return false;
        }
        const HANDLE either[] = {m_read_done, s_wake};
        if (WaitForMultipleObjects(2, either, FALSE, ms) != WAIT_OBJECT_0) {
            return true;
        }
        DWORD got = 0;
        m_reading = false;
        if (!GetOverlappedResult(m_handle, &m_read, &got, FALSE)) {
            return false;
        }
        Pull left, right;
        if (trigger_feel::read_pulls(m_in.data(), std::min<std::size_t>(got, m_in.size()), m_wireless, left, right)) {
            const auto off = [](const Block& sent, const Pull& now) {
                return sent[0] != trigger_feel::kModeOff && now.doing == 0;
            };
            if (m_sent && (off(m_shown.left, left) || off(m_shown.right, right)) && GetTickCount() - m_sent_at > kLostMs) {
                m_sent = false;
            }
            const Lock lock;
            s_shared.left = left;
            s_shared.right = right;
            s_shared.heard_at = GetTickCount();
        }
        return true;
    }

    void close() {
        if (!is_open()) {
            return;
        }
        if (m_reading) {
            DWORD got = 0;
            CancelIoEx(m_handle, &m_read);
            GetOverlappedResult(m_handle, &m_read, &got, TRUE);
            m_reading = false;
        }
        CloseHandle(m_handle);
        CloseHandle(m_read_done);
        CloseHandle(m_write_done);
        m_handle = INVALID_HANDLE_VALUE;
        s_link = Link::None;
        const Lock lock;
        s_shared.shown = k_normal;
    }

private:
    static bool names_sony(const wchar_t* path) {
        for (; *path != 0; ++path) {
            if (_wcsnicmp(path, L"054c", 4) == 0) {
                return true;
            }
        }
        return false;
    }

    // Opens this path if it is a pad's controls. True: it is, but Windows wouldn't.
    bool open(Calls& calls, const wchar_t* path) {
        constexpr DWORD kShared = FILE_SHARE_READ | FILE_SHARE_WRITE;  // OpenRAC has it open as well
        const HANDLE asked = CreateFileW(path, 0, kShared, nullptr, OPEN_EXISTING, 0, nullptr);
        if (asked == INVALID_HANDLE_VALUE) {
            return false;
        }
        HIDD_ATTRIBUTES who{};
        who.Size = sizeof who;
        HIDP_CAPS caps{};
        PHIDP_PREPARSED_DATA data = nullptr;
        const bool pad = calls.attributes(asked, &who) && who.VendorID == kSony
                         && std::find(std::begin(kPads), std::end(kPads), who.ProductID) != std::end(kPads);
        if (pad && calls.preparsed(asked, &data)) {
            calls.caps(data, &caps);
            calls.free_preparsed(data);
        }
        CloseHandle(asked);
        const bool controls = caps.UsagePage == 1 && (caps.Usage == 4 || caps.Usage == 5);  // a joystick or a gamepad
        if (!controls || caps.OutputReportByteLength < trigger_feel::kCableSize) {
            return false;
        }
        m_handle = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, kShared, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OVERLAPPED, nullptr);
        if (!is_open()) {
            return true;
        }
        m_wireless = caps.OutputReportByteLength > 64;  // by cable 48 (the Edge's 64), by Bluetooth hundreds
        m_out.assign(caps.OutputReportByteLength, 0);
        m_in.assign(caps.InputReportByteLength, 0);
        m_read_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_write_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_sent = false;
        return false;
    }

    bool start_reading() {
        m_read = {};
        m_read.hEvent = m_read_done;
        m_reading = ReadFile(m_handle, m_in.data(), static_cast<DWORD>(m_in.size()), nullptr, &m_read)
                    || GetLastError() == ERROR_IO_PENDING;
        return m_reading;
    }

    HANDLE m_handle = INVALID_HANDLE_VALUE;
    HANDLE m_read_done = nullptr, m_write_done = nullptr;
    OVERLAPPED m_read{};
    bool m_reading = false;
    bool m_wireless = false;
    unsigned m_sequence = 0;
    bool m_sent = false;  // m_shown is on the pad
    Feels m_shown;
    DWORD m_sent_at = 0;
    std::vector<std::uint8_t> m_in, m_out;
};

DWORD WINAPI work(void*) {
    Calls calls;
    Pad pad;
    if (!calls.load()) {
        return 0;
    }
    DWORD looked_at = GetTickCount() - kLookMs;
    while (!s_leave) {
        Feels wish;
        DWORD silent = 0;
        {
            const Lock lock;
            silent = GetTickCount() - s_shared.wished_at;
            if (silent < kStaleMs) {
                wish = s_shared.wish;
            }
        }
        if (!pad.is_open()) {
            if (wish != k_normal && GetTickCount() - looked_at >= kLookMs) {
                looked_at = GetTickCount();
                pad.find(calls);
            }
            if (!pad.is_open()) {
                WaitForSingleObject(s_wake, 250);
                continue;
            }
        }
        if ((!pad.has(wish) && !pad.send(wish)) || silent >= kLeaveMs || !pad.listen(50)) {
            pad.close();
        }
    }
    if (pad.is_open() && !pad.has(k_normal)) {
        pad.send(k_normal);
    }
    return 0;
}

}  // namespace

void want(const Block& left, const Block& right) {
    const Feels wish{left, right};
    bool changed = false;
    {
        const Lock lock;
        changed = s_shared.wish != wish;
        s_shared.wish = wish;
        s_shared.wished_at = GetTickCount();
    }
    if (s_thread == nullptr && wish != k_normal) {
        s_leave = false;
        s_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        s_thread = CreateThread(nullptr, 0, work, nullptr, 0, nullptr);
    } else if (changed && s_wake != nullptr) {
        SetEvent(s_wake);
    }
}

bool pull(Side side, const Block& expected, Pull& out) {
    const Link now = s_link;
    if (now != Link::Cable && now != Link::Wireless) {
        return false;
    }
    const Lock lock;
    const bool left = side == Side::Left;
    out = left ? s_shared.left : s_shared.right;
    return GetTickCount() - s_shared.heard_at <= kHeardMs && (left ? s_shared.shown.left : s_shared.shown.right) == expected;
}

Link link() { return s_link; }

void stop() {
    if (s_thread == nullptr) {
        return;
    }
    s_leave = true;
    SetEvent(s_wake);
    if (WaitForSingleObject(s_thread, 1000) != WAIT_OBJECT_0) {
        return;  // stuck in the system: left to the program's end
    }
    CloseHandle(s_thread);
    CloseHandle(s_wake);
    s_thread = nullptr;
    s_wake = nullptr;
}

}  // namespace omni_controls::rac1::dualsense

#else  // not Windows

namespace omni_controls::rac1::dualsense {
void want(const trigger_feel::Block&, const trigger_feel::Block&) {}
bool pull(Side, const trigger_feel::Block&, trigger_feel::Pull&) { return false; }
Link link() { return Link::None; }
void stop() {}
}  // namespace omni_controls::rac1::dualsense

#endif
