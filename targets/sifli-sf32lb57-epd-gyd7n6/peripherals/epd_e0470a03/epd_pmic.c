/*
 * SPDX-FileCopyrightText: 2026 SiFli Technologies(Nanjing) Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Changed from epd_tps.c of OpenSiFli/SiFli-EPD-Platform at 9ecfa95c: power-up
 * and its wait are one call, and there is no standby state. Register values and
 * delays are the original's. Registers: TI SLVSAQ8G, section 8.6. */

#include "epd_pmic.h"

#include <rtdevice.h>

#include "board.h"

#define DBG_TAG "epd.pmic"
#define DBG_LVL DBG_WARNING
#include <rtdbg.h>

#define ADDRESS 0x68
#define REG_ENABLE 0x01
#define REG_VADJ 0x02
#define REG_VCOM1 0x03
#define REG_VCOM2 0x04
#define REG_INT1 0x07
#define REG_INT2 0x08
#define REG_UPSEQ0 0x09
#define REG_PG 0x0f
#define REG_REVID 0x10
#define PG_ALL_RAILS 0xfa
#define WAKEUP_MS 10
#define VCOM_ON_MS 10
#define VCOM_OFF_MS 5
#define DISCHARGE_MS 150
#define RECOVERY_DISCHARGE_MS 40
#define POWERUP_ATTEMPT_MS 120
#define POWERUP_ATTEMPTS 3
#define PG_POLL_MS 2

static struct rt_i2c_bus_device *bus;
static uint16_t vcom;

static rt_err_t read_reg(rt_uint8_t reg, rt_uint8_t *value)
{
    struct rt_i2c_msg msg[2] = {
        {.addr = ADDRESS, .flags = RT_I2C_WR, .len = 1, .buf = &reg},
        {.addr = ADDRESS, .flags = RT_I2C_RD, .len = 1, .buf = value},
    };
    return bus && rt_i2c_transfer(bus, msg, 2) == 2 ? RT_EOK : -RT_ERROR;
}

static rt_err_t write_checked(rt_uint8_t reg, rt_uint8_t value)
{
    rt_uint8_t data[2] = {reg, value}, actual = 0;
    struct rt_i2c_msg msg = {.addr = ADDRESS, .flags = RT_I2C_WR, .len = 2, .buf = data};
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        if (rt_i2c_transfer(bus, &msg, 1) == 1 && read_reg(reg, &actual) == RT_EOK &&
            actual == value)
            return RT_EOK;
        rt_thread_mdelay(2);
    }
    LOG_E("register 0x%02x: wrote %02x, read %02x", reg, value, actual);
    return -RT_ERROR;
}

/* WAKEUP low resets the registers. Only volatile registers are written; the
 * PMIC's EEPROM is never programmed. */
static rt_err_t configure(void)
{
    /* Power-up order VGL, VNEG, VGH, VPOS; power-down in reverse. */
    static const rt_uint8_t sequence[] = {0xb1, 0x00, 0x4e, 0x84};
    for (rt_uint8_t i = 0; i < sizeof(sequence); ++i)
        if (write_checked(REG_UPSEQ0 + i, sequence[i]) != RT_EOK) return -RT_ERROR;
    if (write_checked(REG_VADJ, 0x03) != RT_EOK ||
        write_checked(REG_VCOM1, (vcom / 10) & 0xff) != RT_EOK ||
        write_checked(REG_VCOM2, (vcom / 10) >> 8) != RT_EOK)
        return -RT_ERROR;
    return RT_EOK;
}

static void sleep_chip(rt_uint32_t discharge_ms)
{
    rt_pin_write(EPD_TPS_PWRCOM_PIN, 0);
    rt_thread_mdelay(VCOM_OFF_MS);
    rt_pin_write(EPD_TPS_PWRUP_PIN, 0);
    /* WAKEUP stays high while the PMIC takes the rails down. */
    rt_thread_mdelay(discharge_ms);
    rt_pin_write(EPD_TPS_WAKEUP_PIN, 0);
    rt_thread_mdelay(WAKEUP_MS);
}

static rt_err_t wake_chip(void)
{
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        rt_pin_write(EPD_TPS_WAKEUP_PIN, 1);
        rt_thread_mdelay(WAKEUP_MS);
        if (configure() == RT_EOK) return RT_EOK;
        rt_pin_write(EPD_TPS_WAKEUP_PIN, 0);
        rt_thread_mdelay(WAKEUP_MS);
    }
    return -RT_ERROR;
}

rt_err_t epd_pmic_init(uint16_t vcom_mv)
{
    static const rt_base_t pins[] = {EPD_TPS_PWRCOM_PIN, EPD_TPS_PWRUP_PIN, EPD_TPS_WAKEUP_PIN};
    struct rt_i2c_configuration cfg = {.mode = 0, .addr = 0, .timeout = 500, .max_hz = 400000};
    rt_uint8_t id = 0;
    if (vcom_mv < 1200u || vcom_mv > 2800u) return -RT_EINVAL;
    vcom = vcom_mv;
    for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i)
    {
        rt_pin_mode(pins[i], PIN_MODE_OUTPUT);
        rt_pin_write(pins[i], 0);
    }
    rt_thread_mdelay(DISCHARGE_MS);
    bus = (struct rt_i2c_bus_device *)rt_device_find(EPD_TPS_I2C_DEVICE_NAME);
    if (!bus ||
        rt_device_open((rt_device_t)bus, RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_TX |
                                             RT_DEVICE_FLAG_INT_RX) != RT_EOK ||
        rt_i2c_configure(bus, &cfg) != RT_EOK)
    {
        LOG_E("no bus %s", EPD_TPS_I2C_DEVICE_NAME);
        bus = RT_NULL;
        return -RT_ERROR;
    }
    rt_err_t err = wake_chip();
    if (err == RT_EOK) err = read_reg(REG_REVID, &id);
    /* TI SLVSAQ8G, table 19: the low nibble is 5 for TPS65185, 6 for TPS651851. */
    if (err == RT_EOK && (id & 0x0f) != 5 && (id & 0x0f) != 6)
    {
        LOG_E("unsupported REVID 0x%02x", id);
        err = -RT_ERROR;
    }
    rt_pin_write(EPD_TPS_WAKEUP_PIN, 0);
    rt_thread_mdelay(WAKEUP_MS);
    return err;
}

rt_err_t epd_pmic_on(void)
{
    rt_uint8_t pg = 0, int1 = 0, int2 = 0, enable = 0;
    if (!bus) return -RT_ERROR;
    for (int attempt = 0; attempt < POWERUP_ATTEMPTS; ++attempt)
    {
        if (wake_chip() != RT_EOK) break;
        /* A latched fault keeps the rails off; reading clears it. */
        (void)read_reg(REG_INT1, &int1);
        (void)read_reg(REG_INT2, &int2);
        rt_pin_write(EPD_TPS_PWRUP_PIN, 1);
        const rt_tick_t started = rt_tick_get();
        do
        {
            if (read_reg(REG_PG, &pg) == RT_EOK && (pg & PG_ALL_RAILS) == PG_ALL_RAILS)
            {
                rt_pin_write(EPD_TPS_PWRCOM_PIN, 1);
                rt_thread_mdelay(VCOM_ON_MS);
                return RT_EOK;
            }
            rt_thread_mdelay(PG_POLL_MS);
        } while (rt_tick_get() - started < rt_tick_from_millisecond(POWERUP_ATTEMPT_MS));
        (void)read_reg(REG_INT1, &int1);
        (void)read_reg(REG_INT2, &int2);
        (void)read_reg(REG_ENABLE, &enable);
        LOG_W("power-up %d: PG=%02x INT1=%02x INT2=%02x ENABLE=%02x", attempt + 1, pg, int1,
              int2, enable);
        sleep_chip(RECOVERY_DISCHARGE_MS);
    }
    sleep_chip(DISCHARGE_MS);
    return -RT_ERROR;
}

bool epd_pmic_good(void)
{
    rt_uint8_t pg = 0;
    return read_reg(REG_PG, &pg) == RT_EOK && (pg & PG_ALL_RAILS) == PG_ALL_RAILS;
}

void epd_pmic_off(void) { sleep_chip(DISCHARGE_MS); }
