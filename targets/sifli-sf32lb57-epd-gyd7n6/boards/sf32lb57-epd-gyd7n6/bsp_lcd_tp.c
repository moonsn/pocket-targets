/*
 * SPDX-FileCopyrightText: 2026 SiFli Technologies(Nanjing) Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Changed from bsp_lcd_tp.c of boards/sf32lb57-epd-gyd7n6 of
 * OpenSiFli/SiFli-EPD-Platform at 9ecfa95c: no pad retention. */

#include "bsp_board.h"
#ifdef BSP_USING_RTTHREAD
#include <rtthread.h>
#endif

#define TOUCH_READY_MS 200
#define TOUCH_RESET_MS 5

void BSP_EPD_BusIdle(void);
void BSP_LCD_GMODE_Set(uint8_t level);

static void delay_ms(uint32_t ms)
{
#ifdef BSP_USING_RTTHREAD
    rt_thread_mdelay(ms);
#else
    HAL_Delay(ms);
#endif
}

void BSP_LCD_Reset(uint8_t level)
{
    (void)level; /* The panel has no reset pin. */
}

void BSP_LCD_PowerDown(void)
{
    BSP_GPIO_Set(43, 0, 1);
    BSP_GPIO_Set(44, 0, 1);
    /* WAKEUP stays high while the TPS65185 takes its rails down. */
    BSP_GPIO_Set(39, 0, 1);
}

static void connect(int pad, pin_function function)
{
    GPIO_InitTypeDef input = {.Pin = pad - PAD_PA00, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_NOPULL};
    HAL_GPIO_Init(hwp_gpio1, &input);
    HAL_PIN_SetMode(pad, 1, PIN_DIGITAL_IO_NORMAL);
    int result = HAL_PIN_Set(pad, function, PIN_NOPULL, 1);
    HAL_ASSERT(result == 0);
    (void)result;
}

/* The panel's inputs at ground: its logic supply is always on. */
void BSP_EPD_BusIdle(void)
{
    static const uint8_t pins[] = {24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 37, 38, 39, 40, 41};
    for (unsigned i = 0; i < sizeof(pins); ++i)
    {
        const unsigned pin = pins[i];
        HAL_PIN_Set(PAD_PA00 + pin, GPIO_A0 + pin, PIN_NOPULL, 1);
        BSP_GPIO_Set(pin, 0, 1);
        HAL_PIN_SetMode(PAD_PA00 + pin, 1, PIN_DIGITAL_O_NORMAL);
    }
}

void BSP_LCD_PowerUp(void)
{
    connect(PAD_PA24, LCDC1_TCON_SDCLK);
    connect(PAD_PA25, LCDC1_TCON_SDLE);
    connect(PAD_PA26, LCDC1_TCON_SDOE);
    connect(PAD_PA27, LCDC1_TCON_SDSTL);
    connect(PAD_PA28, LCDC1_TCON_SDAT0);
    connect(PAD_PA29, LCDC1_TCON_SDAT1);
    connect(PAD_PA30, LCDC1_TCON_SDAT2);
    connect(PAD_PA31, LCDC1_TCON_SDAT3);
    connect(PAD_PA32, LCDC1_TCON_SDAT4);
    connect(PAD_PA33, LCDC1_TCON_SDAT5);
    connect(PAD_PA37, LCDC1_TCON_SDAT6);
    connect(PAD_PA38, LCDC1_TCON_SDAT7);
    connect(PAD_PA40, LCDC1_TCON_GDCLK);
    connect(PAD_PA41, LCDC1_TCON_GDSP);
    BSP_LCD_GMODE_Set(0);
    HAL_RCC_HCPU_ClockSelect(RCC_CLK_MOD_LCDC, RCC_CLK_LCDC_SYSCLK);
}

void BSP_LCD_GMODE_Set(uint8_t level)
{
    HAL_PIN_Set(PAD_PA39, GPIO_A39, PIN_NOPULL, 1);
    BSP_GPIO_Set(39, level, 1);
}

void BSP_TP_Reset(uint8_t level)
{
    HAL_PIN_Set(PAD_PA01, GPIO_A1, PIN_NOPULL, 1);
    BSP_GPIO_Set(1, level, 1);
}

void BSP_TP_PowerUp(void)
{
    HAL_PIN_Set(PAD_PA05, GPIO_A5, PIN_NOPULL, 1);
    HAL_PIN_Set(PAD_PA02, GPIO_A2, PIN_NOPULL, 1);
    BSP_TP_Reset(0);
    HAL_Delay_us(100);
    BSP_GPIO_Set(5, 1, 1);
    delay_ms(TOUCH_RESET_MS);
    BSP_TP_Reset(1);
    delay_ms(TOUCH_READY_MS);
}

void BSP_TP_PowerDown(void)
{
    BSP_TP_Reset(0);
    HAL_Delay_us(100);
    BSP_GPIO_Set(5, 0, 1);
    delay_ms(TOUCH_RESET_MS);
}
