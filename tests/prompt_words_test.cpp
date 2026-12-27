// SPDX-License-Identifier: GPL-3.0-or-later
//
// The prompts' words on the keyboard (src/rac1/prompt_words.h).
#include <cstdio>
#include <string>

#include "rac1/prompt_words.h"

namespace pw = omni_controls::rac1::prompt_words;

static int s_failed = 0;

static void expect(const std::string& got, const std::string& want) {
    if (got != want) {
        std::printf("got \"%s\", want \"%s\"\n", got.c_str(), want.c_str());
        ++s_failed;
    }
}

int main() {
    expect(pw::key_name("KeyE"), "E");
    expect(pw::key_name("Digit4"), "4");
    expect(pw::key_name("F10"), "F10");
    expect(pw::key_name("Tab"), "Tab");
    expect(pw::key_name("Space"), "Space");
    expect(pw::key_name("MouseLeft"), "Left Click");
    expect(pw::key_name("MouseForward"), "Mouse Forward");
    expect(pw::key_name("ShiftLeft"), "Left Shift");
    expect(pw::key_name("ControlRight"), "Right Ctrl");
    expect(pw::key_name("BracketLeft"), "Left Bracket");
    expect(pw::key_name("ArrowUp"), "Up Arrow");
    expect(pw::key_name("PageDown"), "Page Down");
    expect(pw::key_name("Numpad5"), "Numpad 5");

    expect(pw::with_key("\x12 Enter ship", "E"), "Press \x0c" "E\x08 to enter ship");
    expect(pw::with_key("\x12 Talk", "E"), "Press \x0c" "E\x08 to talk");
    expect(pw::with_key("\x12 Buy the Gold X for\x01" "9 bolts", "E"), "Press \x0c" "E\x08 to buy the Gold X for\x01" "9 bolts");
    // Begins otherwise, a question, another language, or too long in full: the short form.
    expect(pw::with_key("\x12 Back to overlook", "E"), "\x0c" "E\x08: Back to overlook");
    expect(pw::with_key("\x12 Explore outside?", "E"), "\x0c" "E\x08: Explore outside?");
    expect(pw::with_key("\x12 Retourner au vaisseau", "E"), "\x0c" "E\x08: Retourner au vaisseau");
    expect(pw::with_key("\x12 Teleport zum Raum", "E"), "\x0c" "E\x08: Teleport zum Raum");
    expect(pw::with_key("\x12 Send Clank to explore outside the station", "E"),
           "\x0c" "E\x08: Send Clank to explore outside the station");
    // Not a prompt, changed already, or no key: as it is.
    expect(pw::with_key("You need the O2 Mask", "E"), "You need the O2 Mask");
    expect(pw::with_key("Press \x0c" "E\x08 to talk", "E"), "Press \x0c" "E\x08 to talk");
    expect(pw::with_key("\x12 Talk", ""), "\x12 Talk");
    expect(pw::with_key("\x12", "E"), "\x0c" "E\x08: ");
    expect(pw::with_key("", "E"), "");
    std::printf(s_failed == 0 ? "prompt words: all right\n" : "prompt words: %d wrong\n", s_failed);
    return s_failed == 0 ? 0 : 1;
}
