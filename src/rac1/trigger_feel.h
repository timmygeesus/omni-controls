// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: how a DualSense's trigger can feel, as pure decisions (1.2.730; tested by
// tests/trigger_feel_test.cpp). What asks for a feel: triggers.h. What sends it to the pad: dualsense.h.
//
// The pad divides a trigger's pull into ten zones, 0 to 9. A feel is one block of 11 bytes in the pad's output
// report: a mode, then ten numbers.
#ifndef OMNI_RAC1_TRIGGER_FEEL_H
#define OMNI_RAC1_TRIGGER_FEEL_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>

namespace omni_controls::rac1::trigger_feel {

// Two feels (owner, 1.2.735): Click for what is fired, Stiff for what is held down.
enum class Feel : std::uint8_t {
    Normal,  // no resistance
    Click,   // resists, then gives way with a click
    Stiff,   // resists, harder the further it is pulled
    Count,
};

// The modes the pad knows.
constexpr std::uint8_t kModeOff = 0x05, kModeResist = 0x21, kModeClick = 0x25;
// ...and four no feel here has, which the Trigger Maker can send (trigger_tuning.h): shakes; resists, then snaps back; two
// beats in turn; shakes at two strengths in turn.
constexpr std::uint8_t kModeShake = 0x26, kModeSnap = 0x22, kModeGallop = 0x23, kModeRattle = 0x27;
constexpr int kZones = 10;
struct Shape {
    std::uint8_t mode;
    std::uint8_t force[kZones];  // in each zone, 1 to 8; 0: none. Click: the first zone and the one it gives way at
    std::uint8_t per_second;     // Shake: how often
};
// Each feel's numbers. Click: short and not hard, for shots one after another. Stiff: the owner's, made in the Trigger Maker.
constexpr Shape k_shapes[] = {
    // mode        zone 0  1  2  3  4  5  6  7  8  9
    {kModeOff,    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0},  // Normal
    {kModeClick,  {0, 0, 0, 5, 5, 0, 0, 0, 0, 0}, 0},  // Click
    {kModeResist, {0, 0, 1, 2, 3, 4, 5, 6, 7, 8}, 0},  // Stiff
};
static_assert(std::size(k_shapes) == static_cast<std::size_t>(Feel::Count));
constexpr const Shape& shape(Feel feel) {
    return k_shapes[static_cast<std::size_t>(feel < Feel::Count ? feel : Feel::Normal)];
}
using Block = std::array<std::uint8_t, 11>;

// The feel's block at its full force.
inline Block full_block(Feel feel) {
    Block b{};
    const Shape& s = shape(feel);
    b[0] = s.mode;
    // A bit a zone; then three bits a zone for its force less one, or for Click the one force of its first zone.
    std::uint32_t zones = 0, forces = 0, first = 0;
    for (int zone = 0; zone < kZones; ++zone) {
        if (s.force[zone] != 0) {
            const std::uint32_t force = s.force[zone] - 1u;
            first = zones == 0 ? force : first;
            zones |= 1u << zone;
            forces |= force << (3 * zone);
        }
    }
    forces = s.mode == kModeClick ? first : forces;
    b[1] = static_cast<std::uint8_t>(zones);
    b[2] = static_cast<std::uint8_t>(zones >> 8);
    for (int i = 0; i < 4; ++i) {
        b[static_cast<std::size_t>(3 + i)] = static_cast<std::uint8_t>(forces >> (8 * i));
    }
    b[9] = s.per_second;
    return b;
}

// A block at `percent` of its force (0: Normal). Where the forces are, and whether 0 is one of them, is the mode's own.
inline Block scaled(Block b, int percent) {
    if (percent <= 0) {
        return full_block(Feel::Normal);
    }
    const double share = std::min(percent, 100) / 100.0;
    int fields = 0, least = 1;  // how many forces of three bits from byte 3 on; what a field of 0 means
    switch (b[0]) {
        case kModeResist:
        case kModeShake: fields = kZones; break;
        case kModeClick: fields = 1; break;
        case kModeSnap: fields = 2; break;
        case kModeRattle: fields = 2, least = 0; break;
        default: break;  // (Gallop has no force)
    }
    std::uint32_t packed = 0;
    for (int i = 0; i < 4; ++i) {
        packed |= static_cast<std::uint32_t>(b[static_cast<std::size_t>(3 + i)]) << (8 * i);
    }
    for (int i = 0; i < fields; ++i) {
        const int force = static_cast<int>((packed >> (3 * i)) & 7u) + least;
        const int now = std::max(static_cast<int>(std::lround(force * share)), least) - least;
        packed = (packed & ~(7u << (3 * i))) | (static_cast<std::uint32_t>(now) << (3 * i));
    }
    if (fields != 0) {
        const int bytes = fields == kZones ? 4 : 1;
        for (int i = 0; i < bytes; ++i) {
            b[static_cast<std::size_t>(3 + i)] = static_cast<std::uint8_t>(packed >> (8 * i));
        }
    }
    return b;
}
inline Block block(Feel feel, int percent) { return scaled(full_block(feel), percent); }

// A block written as 22 hex digits. False: it isn't one, or not of a mode the pad knows.
inline bool from_hex(const std::string& text, Block& out) {
    const auto digit = [](char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    };
    if (text.size() != 2 * out.size()) {
        return false;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int high = digit(text[2 * i]), low = digit(text[2 * i + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        out[i] = static_cast<std::uint8_t>(high * 16 + low);
    }
    constexpr std::uint8_t kModes[] = {kModeOff, kModeResist, kModeClick, kModeShake, kModeSnap, kModeGallop, kModeRattle};
    return std::find(std::begin(kModes), std::end(kModes), out[0]) != std::end(kModes);
}

// The pad's output report. By cable: id 0x02, then the common part. By Bluetooth: id 0x31, a sequence byte, a tag, the
// same common part, and a CRC-32 in the last four bytes. The common part's first byte says what the report changes:
// here the two triggers alone, so the rumble and the lights, which OpenRAC has, stay as they are.
constexpr std::size_t kCableSize = 48, kWirelessSize = 78;
constexpr std::uint8_t kChangesRight = 0x04, kChangesLeft = 0x08;
constexpr std::size_t kRightAt = 10, kLeftAt = 21;  // the blocks' places in the common part
struct Report {
    std::array<std::uint8_t, kWirelessSize> bytes{};
    std::size_t size = 0;
};

inline std::uint32_t crc32(std::uint32_t crc, std::uint8_t byte) {
    crc ^= byte;
    for (int i = 0; i < 8; ++i) {
        crc = (crc >> 1) ^ ((crc & 1u) != 0 ? 0xEDB88320u : 0u);
    }
    return crc;
}

inline Report report(const Block& left, const Block& right, bool wireless, unsigned sequence) {
    Report r;
    r.size = wireless ? kWirelessSize : kCableSize;
    r.bytes[0] = wireless ? 0x31 : 0x02;
    const std::size_t common = wireless ? 3 : 1;
    if (wireless) {
        r.bytes[1] = static_cast<std::uint8_t>((sequence & 0xFu) << 4);
        r.bytes[2] = 0x10;
    }
    r.bytes[common] = kChangesRight | kChangesLeft;
    std::copy(right.begin(), right.end(), r.bytes.begin() + static_cast<std::ptrdiff_t>(common + kRightAt));
    std::copy(left.begin(), left.end(), r.bytes.begin() + static_cast<std::ptrdiff_t>(common + kLeftAt));
    if (wireless) {
        std::uint32_t crc = crc32(0xFFFFFFFFu, 0xA2);  // (the pad's seed byte for what is sent to it)
        for (std::size_t i = 0; i < kWirelessSize - 4; ++i) {
            crc = crc32(crc, r.bytes[i]);
        }
        crc = ~crc;
        for (std::size_t i = 0; i < 4; ++i) {
            r.bytes[kWirelessSize - 4 + i] = static_cast<std::uint8_t>(crc >> (8 * i));
        }
    }
    return r;
}

// Where a trigger is, from the pad's input report: how far it is pulled (0 to 255) and the pad's own mark: with Click 0
// before the resistance, 1 in it, 2 once it has given way, until the pull is back before it. `doing`: which effect the pad
// has on the trigger now, 0 none. False: not such a report.
struct Pull {
    std::uint8_t far = 0;
    std::uint8_t mark = 0;
    std::uint8_t doing = 0;
};
inline bool read_pulls(const std::uint8_t* bytes, std::size_t size, bool wireless, Pull& left, Pull& right) {
    const std::size_t at = wireless ? 1 : 0;  // (by Bluetooth everything sits a byte later)
    if (size < at + 49 || bytes[0] != (wireless ? 0x31 : 0x01)) {
        return false;
    }
    const std::uint8_t doing = bytes[at + 48];
    left = {bytes[at + 5], static_cast<std::uint8_t>(bytes[at + 43] >> 4), static_cast<std::uint8_t>(doing >> 4)};
    right = {bytes[at + 6], static_cast<std::uint8_t>(bytes[at + 42] >> 4), static_cast<std::uint8_t>(doing & 0xF)};
    return true;
}

// "Shoot fires at the click": whether a trigger that gives way (the click mode) counts as pressed. OpenRAC counts it at a
// small pull (13% unless the player changed it), long before that; here it counts once the pad's own mark says it has
// given way, and until it is back where the resistance begins. A nearly full pull always counts.
constexpr int kGivenWay = 2;
constexpr int kAlwaysAt = 240;  // of 255
constexpr bool gives_way(const Block& b) { return b[0] == kModeClick; }
inline bool clicked(const Block& b, bool was, const Pull& pull) {
    int first = 0;
    while (first < kZones - 1 && ((b[1] | b[2] << 8) >> first & 1) == 0) {
        ++first;
    }
    return pull.far >= first * 255 / kZones && (was || pull.mark == kGivenWay || pull.far >= kAlwaysAt);
}

}  // namespace omni_controls::rac1::trigger_feel

#endif  // OMNI_RAC1_TRIGGER_FEEL_H
