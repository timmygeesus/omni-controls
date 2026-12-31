// SPDX-License-Identifier: GPL-3.0-or-later
//
// A DualSense's triggers (src/rac1/trigger_feel.h): what is sent to the pad, and when a pull counts.
#include <cstdio>
#include <string>
#include <vector>

#include "rac1/trigger_feel.h"

namespace tf = omni_controls::rac1::trigger_feel;
using tf::Feel;

static int s_failed = 0;

static void expect(bool good, const char* what) {
    if (!good) {
        std::printf("wrong: %s\n", what);
        ++s_failed;
    }
}
template <class Bytes>
static std::string hex(const Bytes& bytes, std::size_t from, std::size_t count) {
    std::string text;
    char two[4];
    for (std::size_t i = from; i < from + count; ++i) {
        std::snprintf(two, sizeof two, "%02x", bytes[i]);
        text += two;
    }
    return text;
}

int main() {
    // The blocks, against the ones the Trigger Maker makes.
    expect(hex(tf::block(Feel::Normal, 100), 0, 11) == "0500000000000000000000", "Normal");
    expect(hex(tf::block(Feel::Click, 100), 0, 11) == "2518000400000000000000", "Click");
    expect(hex(tf::block(Feel::Stiff, 100), 0, 11) == "21fc0300a2b13e00000000", "Stiff");
    expect(tf::block(Feel::Click, 0) == tf::block(Feel::Normal, 100), "no strength is Normal");
    expect(tf::block(Feel::Click, 60)[3] == 2, "three fifths of the strength");
    expect(tf::block(Feel::Stiff, 1)[1] == 0xFC, "the least strength still resists");

    // The whole reports, against the ones the test program (Python's own CRC) makes.
    const tf::Report cable = tf::report(tf::block(Feel::Stiff, 100), tf::block(Feel::Click, 100), false, 0);
    expect(cable.size == 48 && hex(cable.bytes, 0, 3) == "020c00", "by cable: the head");
    expect(hex(cable.bytes, 11, 4) == "25180004" && cable.bytes[22] == 0x21, "by cable: right, then left");
    expect(hex(cable.bytes, 33, 15) == std::string(30, '0'), "by cable: nothing else changes");
    const tf::Report air = tf::report(tf::block(Feel::Normal, 100), tf::block(Feel::Normal, 100), true, 17);
    expect(air.size == 78 && hex(air.bytes, 0, 4) == "3110100c", "by Bluetooth: the head");
    const tf::Report air2 = tf::report(tf::block(Feel::Stiff, 100), tf::block(Feel::Click, 100), true, 5);
    expect(hex(air2.bytes, 0, 78) == "3150100c000000000000000000251800040000000000000021fc0300a2b13e0000000000000000000000000000000000000000000000000000000000000000000000000000000000000020de0575", "by Bluetooth: the whole, its CRC too");
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const char c : std::string("123456789")) {
        crc = tf::crc32(crc, static_cast<std::uint8_t>(c));
    }
    expect(~crc == 0xCBF43926u, "CRC-32's own check value");

    // The pad's report, as read from the owner's with Click on the right, nothing pulled, then a click.
    std::vector<std::uint8_t> in(64, 0);
    in[0] = 1;
    in[5] = 10;
    in[6] = 140;
    in[42] = 0x25;
    in[43] = 0x09;
    in[48] = 0x12;
    tf::Pull left, right;
    expect(tf::read_pulls(in.data(), in.size(), false, left, right), "a report by cable");
    expect(left.far == 10 && left.mark == 0 && right.far == 140 && right.mark == 2 && left.doing == 1 && right.doing == 2, "its pulls");
    expect(!tf::read_pulls(in.data(), in.size(), true, left, right), "not one by Bluetooth");
    expect(!tf::read_pulls(in.data(), 10, false, left, right), "a short one");

    // One pull: nothing on the way in, the shot at the click, held until it is back before the resistance.
    struct { int far, mark; bool counts; } const pull[] = {
        {0, 0, false}, {40, 0, false}, {90, 1, false}, {120, 1, false}, {135, 2, true},   {255, 2, true},
        {110, 2, true}, {80, 2, true}, {70, 2, false}, {40, 0, false},  {130, 1, false},  {245, 1, true},
    };
    bool was = false;
    const tf::Block click = tf::block(Feel::Click, 100);
    for (const auto& p : pull) {
        was = tf::clicked(click, was, {static_cast<std::uint8_t>(p.far), static_cast<std::uint8_t>(p.mark), 2});
        expect(was == p.counts, ("a pull of " + std::to_string(p.far) + ", mark " + std::to_string(p.mark)).c_str());
    }

    // Only Click waits; Stiff shoots at the pull OpenRAC counts.
    for (const Feel feel : {Feel::Normal, Feel::Click, Feel::Stiff}) {
        expect(tf::gives_way(tf::full_block(feel)) == (feel == Feel::Click), "which feels give way");
    }
    // A click that begins and ends deeper is let go of deeper too.
    tf::Block deep;
    expect(tf::from_hex("2540010700000000000000", deep), "a block as text");
    expect(tf::clicked(deep, false, {200, 2, 2}) && !tf::clicked(deep, true, {150, 0, 2}), "a deeper click");

    // The Trigger Maker's blocks: read from its text, and weakened as each mode keeps its forces.
    tf::Block b;
    expect(!tf::from_hex("25", b) && !tf::from_hex("2528000700000000000zz0", b) && !tf::from_hex("9928000700000000000000", b),
           "not blocks");
    expect(tf::from_hex("22440 0", b) == false, "not a block, blanks");
    expect(tf::from_hex("2244003f00000000000000", b) && tf::scaled(b, 50)[3] == (3 | 3 << 3), "a snap at half");
    expect(tf::from_hex("2702021f14050000000000", b) && tf::scaled(b, 50)[3] == (4 | 2 << 3) && tf::scaled(b, 50)[4] == 0x14,
           "a rattle at half");
    expect(tf::from_hex("2301021503000000000000", b) && tf::scaled(b, 50) == b, "a gallop has no force");
    expect(tf::scaled(b, 0) == tf::full_block(Feel::Normal), "no strength at all");

    std::puts(s_failed == 0 ? "trigger feels: right" : "trigger feels: WRONG");
    return s_failed == 0 ? 0 : 1;
}
