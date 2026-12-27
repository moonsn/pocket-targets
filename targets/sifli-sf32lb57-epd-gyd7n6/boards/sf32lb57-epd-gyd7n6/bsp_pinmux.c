/*
 * SPDX-FileCopyrightText: 2026 SiFli Technologies(Nanjing) Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Pins from boards/sf32lb57-epd-gyd7n6 of OpenSiFli/SiFli-EPD-Platform. The
 * supplies this target does not use stay off. */

#include "bsp_board.h"

void BSP_EPD_BusIdle(void);

static void output_low(unsigned pin)
{
    HAL_PIN_Set(PAD_PA00 + pin, GPIO_A0 + pin, PIN_NOPULL, 1);
    BSP_GPIO_Set(pin, 0, 1);
}

void BSP_PIN_Init(void)
{
#ifdef SOC_BF0_HCPU
    output_low(42); /* TPS65185 WAKEUP */
    output_low(43); /* TPS65185 PWRCOM */
    output_low(44); /* TPS65185 PWRUP */
    BSP_EPD_BusIdle();

#ifdef BSP_USING_I2C1
    HAL_PIN_Set(PAD_PA20, I2C1_SCL, PIN_PULLUP, 1);
    HAL_PIN_Set(PAD_PA21, I2C1_SDA, PIN_PULLUP, 1);
#endif
#ifdef BSP_USING_I2C2
    /* The touch bus has its pull-ups on the switched CTP_3.3V supply. */
    HAL_PIN_Set(PAD_PA04, I2C2_SCL, PIN_NOPULL, 1);
    HAL_PIN_Set(PAD_PA03, I2C2_SDA, PIN_NOPULL, 1);
#endif
#ifdef BSP_USING_KEY1
    HAL_PIN_Set(PAD_PA34, GPIO_A34, PIN_NOPULL, 1);
    HAL_PIN_SetMode(PAD_PA34, 1, PIN_DIGITAL_IO_NORMAL);
#endif
    HAL_PIN_Set(PAD_PA06, GPIO_A6, PIN_NOPULL, 1); /* USB_DET */
    HAL_PIN_Set(PAD_PA07, GPIO_A7, PIN_PULLUP, 1); /* CHG_STATUS */

    output_low(9);  /* Wi-Fi PDN */
    output_low(8);  /* Wi-Fi supply */
    output_low(10); /* SD1 card supply */
    output_low(53); /* Frontlight, until aw99703_set */
    output_low(54); /* Speaker amplifier */
    output_low(57); /* Microphone supply */
#endif
}
