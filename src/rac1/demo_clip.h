// SPDX-License-Identifier: GPL-3.0-or-later
//
// An item demo's animation as data (the Clip part of docs-archive/ANIMATION-FRAMEWORK.md), apart
// from game memory: the pause menu's demos of Ratchet using each item are not in his level class
// but in the disc's global lump ratchet_sequences, one file an item. Each file is packed ("WAD":
// the letters, its packed size at +3, the stream from +0x10) and holds one sequence record in the
// game's own layout, with pointers counted from the file's start:
//   +0x10 key count (u8), +0x12 sound cue count (u8), +0x18 rate for every key (f32, 0 = each
//   key's own), +0x1C one pointer a key;
//   a key: its rate (f32), +8 its quaternions' bytes (u16, 8 a joint), +0xA scale count, +0xC the
//   translation records' offset, +0xE their count; quaternions from +0x10 (four s16 each, the
//   game's form), then the translation records (s16 x, y, z, s8 joint), as in his level class.
#ifndef G1_UYA_MOVEMENT_DEMO_CLIP_H
#define G1_UYA_MOVEMENT_DEMO_CLIP_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "rac1/throw_pose.h"

namespace omni_controls::rac1::demo_clip {

using throw_pose::Quat;
using throw_pose::Vec3;

// ---- Unpacking ----

// The packed stream: runs of bytes copied as they are, and copies of earlier output (a distance
// back and a length), each instruction's low two bits carrying up to three more plain bytes. A
// copy with distance 0 ends a 0x1000-byte block: the rest of the block is padding (its length 1
// form is a no-op). Returns the unpacked bytes, or nothing when the data is not well formed.
inline std::vector<std::uint8_t> unpack(const std::vector<std::uint8_t>& src) {
    std::vector<std::uint8_t> out;
    if (src.size() < 0x11 || std::memcmp(src.data(), "WAD", 3) != 0) {
        return {};
    }
    std::uint32_t total = 0;
    std::memcpy(&total, src.data() + 3, 4);
    const std::size_t end = total < src.size() ? total : src.size();
    std::size_t ip = 0x10;
    int state = 0;  // plain bytes after the last copy (4: a run)
    bool bad = false;
    auto byte = [&]() -> std::uint32_t {
        if (ip >= src.size()) {
            bad = true;
            return 0;
        }
        return src[ip++];
    };
    auto plain = [&](std::size_t n) {
        if (ip + n > src.size()) {
            bad = true;
            return;
        }
        out.insert(out.end(), src.begin() + static_cast<std::ptrdiff_t>(ip), src.begin() + static_cast<std::ptrdiff_t>(ip + n));
        ip += n;
    };
    auto copy = [&](std::size_t distance, std::size_t n) {
        if (distance == 0 || distance > out.size()) {
            bad = true;
            return;
        }
        const std::size_t from = out.size() - distance;
        for (std::size_t i = 0; i < n; ++i) {
            out.push_back(out[from + i]);
        }
    };
    auto long_count = [&](std::uint32_t base) {
        std::uint32_t n = 0;
        while (!bad && ip < src.size() && src[ip] == 0) {
            n += 255;
            ++ip;
        }
        return n + base + byte();
    };
    if (src[ip] > 17) {
        const std::size_t n = src[ip] - 17u;
        ++ip;
        plain(n);
        state = n >= 4 ? 4 : static_cast<int>(n);
    }
    while (!bad && ip < end) {
        const std::uint32_t t = byte();
        std::uint32_t extra = 0;
        if (t < 16) {
            if (state == 0) {
                const std::uint32_t n = (t == 0 ? long_count(15) : t) + 3;
                plain(n);
                state = 4;
                continue;
            }
            const std::uint32_t d = (t >> 2) + (byte() << 2);
            if (state < 4) {
                copy(d + 1, 2);
            } else {
                copy(d + 2049, 3);
            }
            extra = t & 3;
        } else if (t >= 64) {
            copy(((t >> 2) & 7) + (byte() << 3) + 1, (t >> 5) + 1);
            extra = t & 3;
        } else if (t >= 32) {
            const std::uint32_t n = (t & 31) == 0 ? long_count(31) : (t & 31);
            const std::uint32_t v = byte() | (byte() << 8);
            copy((v >> 2) + 1, n + 2);
            extra = v & 3;
        } else {
            const std::uint32_t n = (t & 7) == 0 ? long_count(7) : (t & 7);
            const std::uint32_t v = byte() | (byte() << 8);
            const std::uint32_t d = ((t & 8) << 11) + (v >> 2);
            if (d == 0) {
                if (n != 1) {
                    while (ip % 0x1000 != 0x10) {
                        ++ip;
                    }
                    continue;
                }
            } else {
                copy(d + 16384, n + 2);
            }
            extra = v & 3;
        }
        if (extra != 0) {
            plain(extra);
        }
        state = static_cast<int>(extra);
    }
    return bad ? std::vector<std::uint8_t>{} : out;
}

// ---- The clip ----

struct Key {
    float rate = 1.0f;          // keys a tick
    std::vector<Quat> turn;     // each joint's, the game's form
    std::vector<int> moved;     // each joint's translation record, -1 for none (the rest one)
    std::vector<Vec3> place;    // the records' translations, packed units
};

struct Clip {
    int joints = 0;
    std::vector<Key> keys;
    bool empty() const { return keys.size() < 2; }
};

template <class T>
bool get(const std::vector<std::uint8_t>& d, std::size_t at, T& out) {
    if (at + sizeof(T) > d.size()) {
        return false;
    }
    std::memcpy(&out, d.data() + at, sizeof(T));
    return true;
}

// Reads one sequence record (`d`, unpacked) for a skeleton of `joints` joints; an empty clip when
// it doesn't fit it.
inline Clip parse(const std::vector<std::uint8_t>& d, int joints) {
    Clip c;
    std::uint8_t count = 0;
    float every = 0.0f;
    if (joints <= 0 || !get(d, 0x10, count) || !get(d, 0x18, every)) {
        return c;
    }
    c.joints = joints;
    for (int k = 0; k < count; ++k) {
        std::uint32_t at = 0;
        float rate = 0.0f;
        std::uint16_t quat_bytes = 0, scales = 0, offset = 0, records = 0;
        if (!get(d, 0x1C + 4u * static_cast<std::uint32_t>(k), at) || !get(d, at, rate) || !get(d, at + 8, quat_bytes)
            || !get(d, at + 0xA, scales) || !get(d, at + 0xC, offset) || !get(d, at + 0xE, records)
            || quat_bytes < 8 * joints || at + 0x10u + quat_bytes > d.size()) {
            return Clip{};
        }
        Key key;
        const float r = every != 0.0f ? every : rate;
        key.rate = r > 0.0f && r < 8.0f ? r : 1.0f;
        key.turn.resize(static_cast<std::size_t>(joints));
        key.moved.assign(static_cast<std::size_t>(joints), -1);
        for (int j = 0; j < joints; ++j) {
            std::int16_t q[4] = {};
            for (int i = 0; i < 4; ++i) {
                get(d, at + 0x10u + 8u * static_cast<std::uint32_t>(j) + 2u * static_cast<std::uint32_t>(i), q[i]);
            }
            Quat t{q[0] / 32768.0f, q[1] / 32768.0f, q[2] / 32768.0f, q[3] / 32768.0f};
            const float l = std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z + t.w * t.w);
            key.turn[static_cast<std::size_t>(j)] = l > 1e-4f ? Quat{t.x / l, t.y / l, t.z / l, t.w / l} : Quat{};
        }
        if (offset == quat_bytes + 8u * scales) {
            for (std::uint32_t i = 0; i < records; ++i) {
                const std::size_t r_at = at + 0x10u + offset + 8u * i;
                std::int16_t x = 0, y = 0, z = 0;
                std::int8_t j = -1;
                if (!get(d, r_at, x) || !get(d, r_at + 2, y) || !get(d, r_at + 4, z) || !get(d, r_at + 6, j)) {
                    break;
                }
                if (j >= 0 && j < joints) {
                    key.moved[static_cast<std::size_t>(j)] = static_cast<int>(key.place.size());
                    key.place.push_back(Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)});
                }
            }
        }
        c.keys.push_back(std::move(key));
    }
    return c;
}

// Joint `j`'s translation in key `k`: its record's, else `rest`.
inline Vec3 place(const Key& k, int j, const Vec3& rest) {
    const int r = k.moved[static_cast<std::size_t>(j)];
    return r >= 0 ? k.place[static_cast<std::size_t>(r)] : rest;
}

// The joint count a sequence record's first key is made for (its quaternion bytes / 8), 0 when unreadable.
inline int joints_of(const std::vector<std::uint8_t>& d) {
    std::uint32_t at = 0;
    std::uint16_t quat_bytes = 0;
    if (!get(d, 0x1C, at) || !get(d, at + 8, quat_bytes)) {
        return 0;
    }
    return quat_bytes / 8;
}

}  // namespace omni_controls::rac1::demo_clip

#endif  // G1_UYA_MOVEMENT_DEMO_CLIP_H
