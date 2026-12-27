/*
 * SPDX-FileCopyrightText: 2026 SiFli Technologies(Nanjing) Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* AW99703 driver of the frontlight: one string of cool LEDs, one of warm. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { AW99703_MIXED, AW99703_COOL, AW99703_WARM } aw99703_tone;

/* Set the brightness, 0 (the chip is off) to 100, and the LEDs in use. Equal
 * steps look equal. All three tones are equally bright. A call that changes
 * nothing returns at once; others take an I2C transfer of a few bytes, and 1 ms
 * more when the light was off. False when the chip does not answer; the light is
 * off then. Call from one thread. */
bool aw99703_set(uint8_t percent, aw99703_tone tone);
