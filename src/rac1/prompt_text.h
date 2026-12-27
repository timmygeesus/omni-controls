// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the prompts say the player's key on the keyboard (1.2.640): "Press E to enter ship". OpenRAC draws its own
// Quick Select key in the place of the game's Triangle there, whatever the mod's bindings.txt says, and a mod can't choose
// that picture. So the words are changed instead, in the game's own text: the font, a texture pack's too, and OpenRAC's
// settings stay as they are. The game copies a prompt's text afresh each tick (func_001FFE88, from a prompt's owner and
// from someone to talk to alike) and draws it after the tick; between the two it is changed here (prompt_words.h).
// Not on a controller, and not the help window's hints: those are about the button itself.
#ifndef OMNI_RAC1_PROMPT_TEXT_H
#define OMNI_RAC1_PROMPT_TEXT_H

namespace omni_controls::rac1::prompt_text {

// After each of the level's ticks in play: puts the key in the prompt's text.
void after_level_tick();

// A prompt with the button in it was asked for in the last ticks. The one sign of someone to talk to, who has no owner in
// help_owner (activate.h).
bool asked();

}  // namespace omni_controls::rac1::prompt_text

#endif  // OMNI_RAC1_PROMPT_TEXT_H
