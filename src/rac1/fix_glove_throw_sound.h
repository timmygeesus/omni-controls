// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Fix the double glove throw sound" (fix_double_glove_throw_sound), a vanilla bug
// fix, its own feature (1.2.163). A standing throw with a glove also runs full-body sequence 0x2C
// through Hero_AdvanceAnimation, which plays its sound cues, so the throw sound plays twice (a moving
// throw's upper-body blend plays no cues). The sequence's copy is muted around the advance; the
// glove plays its own release sound as usual.
#ifndef OMNI_RAC1_FIX_GLOVE_THROW_SOUND_H
#define OMNI_RAC1_FIX_GLOVE_THROW_SOUND_H

namespace omni_controls::rac1::fix_glove_throw_sound {

// At load: on or off (the setting, read in game.cpp's read_options).
void load(bool on);
bool on();

// Whether this tick's animation advance is the fix's (on, and the standing glove throw state).
bool applies();
// Around the hero's animation advance, when applies(): mute the sequence's throw sound, then put it
// back.
void before_advance();
void after_advance();

}  // namespace omni_controls::rac1::fix_glove_throw_sound

#endif  // OMNI_RAC1_FIX_GLOVE_THROW_SOUND_H
