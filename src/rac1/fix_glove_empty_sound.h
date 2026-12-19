// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Fix the repeated glove empty sound" (fix_glove_empty_sound), a vanilla bug fix, its own
// feature (1.2.220). The gloves' shared fire case (item input L00 0x228FA8: the Bomb, Mine and Decoy Gloves, the
// Glove of Doom and the Drone Device, marked G1_MARK_GLOVE_FIRE) fires each tick that either
//   - a fire press is within the last 7 polls of the press history (pad_pressed_within 0x267BA8, which never
//     uses a press up), or
//   - fire is held while the glove has been out between 8 and 17 ticks (0x22906C; G1_GLOVE_HELD_FIRE_*),
// and with no ammo it plays the empty sound (0x28EEC0, at 0x2291A0) each of those ticks, with no "still playing"
// check (the guns' case has one, 0x28EB98): one press, or one hold through the glove coming out, several clicks.
// The fix lets one click through: a press is taken out of the press history once his transitions have seen it
// (1.2.220), and a hold is hidden from the transitions after its first click (1.2.221). As the Blaster's (whose
// case asks whether its last click still plays, 0x28EB98), a press or hold makes no new click while the last one
// still plays (1.2.222; the sound slots searched, since the gloves keep no slot).
#ifndef OMNI_RAC1_FIX_GLOVE_EMPTY_SOUND_H
#define OMNI_RAC1_FIX_GLOVE_EMPTY_SOUND_H

namespace omni_controls::rac1::fix_glove_empty_sound {

// At load: on or off (the setting, read in game.cpp's read_options).
void load(bool on);

// Before his transitions (after his motion input): hide a hold that has clicked already.
void before_transitions();
// After his transitions (the item input ran), before his items update: use the press up, put the hold back.
void after_transitions();

}  // namespace omni_controls::rac1::fix_glove_empty_sound

#endif  // OMNI_RAC1_FIX_GLOVE_EMPTY_SOUND_H