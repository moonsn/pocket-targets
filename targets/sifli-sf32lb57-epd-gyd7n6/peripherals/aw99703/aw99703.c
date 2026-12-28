/*
 * SPDX-FileCopyrightText: 2026 SiFli Technologies(Nanjing) Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Changed from boards/sf32lb57-epd-gyd7n6/bsp_frontlight.c of
 * OpenSiFli/SiFli-EPD-Platform at 9ecfa95c: a function instead of an RT-Thread
 * device. Register values and the brightness table are the original's. */

#include "aw99703.h"

#include <rtdevice.h>
#include <rtthread.h>

#include "rtconfig.h"

#define ADDRESS 0x36
#define REG_MODE 0x02
#define REG_LEDCUR 0x03
#define REG_BSTCTR2 0x05
#define REG_LEDLSB 0x06
#define REG_LEDMSB 0x07
#define MODE_STANDBY 0x14 /* linear, brightness over I2C; the PWM pin is not connected */
#define MODE_BACKLIGHT (MODE_STANDBY | 0x01)
#define BOOST_10_UH 0x40
#define CURRENT_20_MA (19 << 3)
#define STRING_WARM 0x02 /* HVLED2 */
#define STRING_COOL 0x04 /* HVLED3 */

/* Gamma 2.2 over the chip's 11 bits, of which half are used: 20 mA is 2047. */
static const uint16_t levels[101] = {
    0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  13,  15,  17,   19,  21,
    23,  25,  28,  30,  33,  37,  40,  44,  49,  53,  57,  62,  67,  72,  78,   83,  89,
    95,  102, 108, 115, 122, 129, 136, 144, 152, 160, 168, 177, 186, 194, 204,  213, 223,
    233, 243, 253, 264, 275, 286, 297, 309, 321, 333, 345, 358, 371, 384, 397,  410, 424,
    438, 453, 467, 482, 497, 512, 528, 544, 560, 576, 593, 610, 627, 644, 662,  680, 698,
    716, 735, 754, 773, 792, 812, 832, 852, 873, 894, 915, 936, 958, 979, 1002, 1024};

static struct rt_i2c_bus_device *bus;
static uint8_t shown_percent;
static aw99703_tone shown_tone;

static bool write_reg(uint8_t reg, uint8_t value)
{
    uint8_t data[2] = {reg, value};
    struct rt_i2c_msg msg = {.addr = ADDRESS, .flags = RT_I2C_WR, .len = 2, .buf = data};
    return rt_i2c_transfer(bus, &msg, 1) == 1;
}

/* Two strings at 54% are as bright as one. */
static uint16_t level_for(uint8_t percent, aw99703_tone tone)
{
    const uint32_t level = levels[percent];
    if (tone != AW99703_MIXED) return (uint16_t)level;
    const uint32_t each = (level * 54u + 50u) / 100u;
    return (uint16_t)(each > 0u ? each : 1u);
}

static uint8_t strings_for(aw99703_tone tone)
{
    return tone == AW99703_COOL ? STRING_COOL
           : tone == AW99703_WARM ? STRING_WARM
                                  : STRING_COOL | STRING_WARM;
}

static bool power_off(void)
{
    rt_pin_write(FRONTLIGHT_ENABLE_PIN, PIN_LOW);
    shown_percent = 0;
    return true;
}

bool aw99703_set(uint8_t percent, aw99703_tone tone)
{
    if (percent > 100u) percent = 100u;
    if (percent == shown_percent && (tone == shown_tone || percent == 0u)) return true;
    if (percent == 0u) return power_off();
    if (bus == RT_NULL)
    {
        /* The panel's power chip is on this bus and has configured it. */
        bus = (struct rt_i2c_bus_device *)rt_device_find(FRONTLIGHT_I2C_DEVICE_NAME);
        if (bus == RT_NULL) return false;
        rt_pin_mode(FRONTLIGHT_ENABLE_PIN, PIN_MODE_OUTPUT);
    }

    const bool starts = shown_percent == 0u;
    const uint16_t level = level_for(percent, tone);
    bool ok = true;
    if (starts)
    {
        rt_pin_write(FRONTLIGHT_ENABLE_PIN, PIN_HIGH);
        rt_thread_mdelay(1); /* I2C answers 250 us after the enable pin. */
        ok = write_reg(REG_MODE, MODE_STANDBY) && write_reg(REG_BSTCTR2, BOOST_10_UH);
    }
    if (starts || tone != shown_tone)
        ok = ok && write_reg(REG_LEDCUR, CURRENT_20_MA | strings_for(tone));
    /* The chip takes both bytes when the high one is written. */
    ok = ok && write_reg(REG_LEDLSB, level & 7u) && write_reg(REG_LEDMSB, (uint8_t)(level >> 3)) &&
         (!starts || write_reg(REG_MODE, MODE_BACKLIGHT));
    if (!ok)
    {
        (void)power_off();
        return false;
    }
    shown_percent = percent;
    shown_tone = tone;
    return true;
}
