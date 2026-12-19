/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the pad's buttons and press history, as pure decisions. The game keeps the last
 * OMNI_PAD_HIST_LEN polls in a ring (buttons pressed, the stick's angle); pad +0x18E is the slot it
 * writes next.
 */
#ifndef OMNI_MOVE_PAD_H
#define OMNI_MOVE_PAD_H

#include <stdint.h>

#include "rac1/data/memory.h"

/* The ring slot `back` polls before the next one the game writes (`back` 1 = the newest poll). */
static inline int omni_pad_ring_slot(int next, int back) {
    const int raw = (next - back) % OMNI_PAD_HIST_LEN;
    return raw < 0 ? raw + OMNI_PAD_HIST_LEN : raw;
}

/* A button's bit in the raw pad report's first 16 bits (0 = pressed): the game's held bits OMNI_PAD_L2
 * to OMNI_PAD_SQUARE (0x01..0x80) are the report's bits 8..15, in the same order. -1: none of them. */
static inline int omni_pad_raw_bit(uint32_t mask) {
    for (int i = 0; i < 8; ++i) {
        if (mask == (1u << i)) {
            return 8 + i;
        }
    }
    return -1;
}

/* A button's pressure among the pad's analog values (OMNI_PAD_ANALOG, one float each), or -1 where
 * it isn't known: L2's (14), R2's (15) and Circle's (9) are. */
static inline int omni_pad_pressure_slot(uint32_t mask) {
    switch (mask) {
        case OMNI_PAD_L2: return 14;
        case OMNI_PAD_R2: return 15;
        case OMNI_PAD_CIRCLE: return 9;
        default: return -1;
    }
}

/* The game's button bits `mask` (OMNI_PAD_*, 16 bits) as the raw pad report's first 16 bits: its low byte (L2 to
 * Square) is the report's second byte, its high byte (Select to Left) the first. */
static inline unsigned omni_pad_raw_bits(uint32_t mask) {
    return ((mask & 0xFFu) << 8) | ((mask >> 8) & 0xFFu);
}

/* Whether a button is down in the raw pad report's first two bytes (`word`; 0 = pressed). */
static inline int omni_pad_raw_held(unsigned word, uint32_t mask) {
    const int bit = omni_pad_raw_bit(mask);
    return bit >= 0 && ((word >> bit) & 1u) == 0;
}

#endif /* OMNI_MOVE_PAD_H */
