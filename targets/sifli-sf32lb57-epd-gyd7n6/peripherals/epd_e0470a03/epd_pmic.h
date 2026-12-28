/*
 * SPDX-FileCopyrightText: 2026 SiFli Technologies(Nanjing) Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* TPS65185 e-paper PMIC on I2C1, address 0x68. Changed from epd_tps.{h,c} of
 * OpenSiFli/SiFli-EPD-Platform. Every call sleeps; call from one thread. */
#ifndef EPD_PMIC_H
#define EPD_PMIC_H

#include <rtthread.h>
#include <stdbool.h>
#include <stdint.h>

/* Checks the chip and leaves it asleep. `vcom_mv` is the panel's VCOM below
 * ground, 1200 to 2800 mV. */
rt_err_t epd_pmic_init(uint16_t vcom_mv);
/* Brings up VGL, VNEG, VGH and VPOS, then VCOM. On failure every rail is off. */
rt_err_t epd_pmic_on(void);
bool epd_pmic_good(void);
/* VCOM off, rails down in reverse order, 150 ms of discharge, then sleep. */
void epd_pmic_off(void);

#endif
