// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: what a prompt says on the keyboard (prompt_text.h). The game's prompts are its Quick Select button's
// picture and a few words ("<triangle> Enter ship"); here the picture is replaced by the key's name: "Press E to enter
// ship". Only words, no game: tests/prompt_words_test.cpp.
#ifndef OMNI_RAC1_PROMPT_WORDS_H
#define OMNI_RAC1_PROMPT_WORDS_H

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

namespace omni_controls::rac1::prompt_words {

// The game's text codes (rac1-decomp draw.c, FontPrint): the Quick Select button's picture, a new line, and the colours
// its texts give an item's name and take back.
constexpr char kButton = 0x12;
constexpr char kNewLine = 0x01;
constexpr char kLit = 0x0C;
constexpr char kPlain = 0x08;

// The longest first line said in full, in characters: the panel is one line of the 512-wide picture. A longer one gets the
// short form.
constexpr std::size_t kLongestLine = 46;

// A key's name for a player, from its name in bindings.txt: "KeyE" E, "ShiftLeft" Left Shift, "MouseRight" Right Click.
// (The game's font has no square brackets, so those keys are words too.)
inline std::string key_name(std::string_view bind) {
    const auto starts = [&](std::string_view with) { return bind.substr(0, with.size()) == with; };
    if (bind.size() == 4 && starts("Key")) {
        return std::string(bind.substr(3));
    }
    if (bind.size() == 6 && starts("Digit")) {
        return std::string(bind.substr(5));
    }
    if (bind.size() <= 3) {
        return std::string(bind);  // F1 to F12, End, Tab
    }
    if (bind == "MouseLeft" || bind == "MouseRight" || bind == "MouseMiddle") {
        return std::string(bind.substr(5)) + " Click";
    }
    // The side or way first: Left Shift, Up Arrow.
    for (const std::string_view what : {"Shift", "Control", "Alt", "Meta", "Bracket", "Arrow"}) {
        if (starts(what) && bind.size() > what.size()) {
            return std::string(bind.substr(what.size())) + " "
                   + (what == "Control" ? std::string("Ctrl") : what == "Meta" ? std::string("Win") : std::string(what));
        }
    }
    std::string words;  // PageUp: Page Up; Numpad5: Numpad 5
    for (std::size_t i = 0; i < bind.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(bind[i]);
        if (i > 0 && (std::isupper(c) != 0 || std::isdigit(c) != 0)) {
            words += ' ';
        }
        words += bind[i];
    }
    return words;
}

// The words begin with what the player does, so "Press E to" goes before them. Whole English words only: a text that
// begins otherwise ("Going Up?", "Back to overlook") or in another language gets the short form.
inline bool says_what_to_do(std::string_view words) {
    if (words.substr(0, 12) == "Teleport to ") {  // (German's begins "Teleport zum")
        return true;
    }
    const std::string_view word = words.substr(0, words.find(' '));
    for (const std::string_view w :
         {"Activate", "Become", "Blast", "Board", "Bribe", "Buy", "Drop", "Enter", "Explore", "Fly", "Get", "Go", "Head", "Pay",
          "Return", "Send", "Take", "Talk", "Trade", "Transform", "Visit"}) {
        if (word == w) {
            return true;
        }
    }
    return false;
}

// The prompt with the key in the button's place; as it is when it doesn't begin with the button.
inline std::string with_key(std::string_view prompt, std::string_view key) {
    if (prompt.empty() || prompt.front() != kButton || key.empty()) {
        return std::string(prompt);
    }
    std::string_view words = prompt.substr(1);
    while (!words.empty() && words.front() == ' ') {
        words.remove_prefix(1);
    }
    const std::string lit = kLit + std::string(key) + kPlain;
    const std::string_view line = words.substr(0, words.find(kNewLine));
    std::size_t length = key.size() + std::string_view("Press  to ").size();
    for (const char c : line) {
        length += static_cast<unsigned char>(c) >= ' ' ? 1 : 0;
    }
    if (says_what_to_do(words) && words.back() != '?' && length <= kLongestLine) {
        std::string said(words);
        said[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(said[0])));
        return "Press " + lit + " to " + said;
    }
    return lit + ": " + std::string(words);
}

}  // namespace omni_controls::rac1::prompt_words

#endif  // OMNI_RAC1_PROMPT_WORDS_H
