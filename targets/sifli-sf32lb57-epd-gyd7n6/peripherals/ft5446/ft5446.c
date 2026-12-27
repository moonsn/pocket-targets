/* SPDX-License-Identifier: MIT */
/* FocalTech FT5446 touch controller for the SDK's touch device: one contact in
 * the panel's portrait pixels. The controller pulses INT for every report. */

#include <rtthread.h>
#include <stdbool.h>

#include "board.h"
#include "drv_io.h"
#include "drv_touch.h"

#define DBG_TAG "ft5446"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>

#define ADDRESS 0x38
#define REG_CONTACTS 0x02
#define REG_INT_MODE 0xa4
#define INT_PULSE 0x01
#define EVENT_DOWN 0u
#define EVENT_CONTACT 2u
#define START_ATTEMPTS 3

static struct rt_i2c_bus_device *bus;
static struct touch_drivers driver;
static rt_uint16_t last_x, last_y;

static rt_err_t read_regs(rt_uint8_t reg, rt_uint8_t *data, rt_uint16_t size) {
  struct rt_i2c_msg messages[2] = {
      {.addr = ADDRESS, .flags = RT_I2C_WR, .len = 1, .buf = &reg},
      {.addr = ADDRESS, .flags = RT_I2C_RD, .len = size, .buf = data},
  };
  return rt_i2c_transfer(bus, messages, 2) == 2 ? RT_EOK : -RT_ERROR;
}

static rt_err_t write_reg(rt_uint8_t reg, rt_uint8_t value) {
  rt_uint8_t data[2] = {reg, value};
  struct rt_i2c_msg message = {.addr = ADDRESS, .flags = RT_I2C_WR, .len = 2, .buf = data};
  return rt_i2c_transfer(bus, &message, 1) == 1 ? RT_EOK : -RT_ERROR;
}

static rt_err_t start(void) {
  for (int attempt = 0; attempt < START_ATTEMPTS; ++attempt) {
    rt_uint8_t mode = 0;
    BSP_TP_PowerUp();
    if (write_reg(REG_INT_MODE, INT_PULSE) == RT_EOK &&
        read_regs(REG_INT_MODE, &mode, 1) == RT_EOK && mode == INT_PULSE)
      return RT_EOK;
    BSP_TP_PowerDown();
  }
  LOG_E("no answer");
  return -RT_ERROR;
}

static void on_report(void *argument) {
  (void)argument;
  (void)rt_sem_release(driver.isr_sem);
}

/* RT_EOK asks the touch thread to read again without an interrupt. */
static rt_err_t read_point(touch_msg_t message) {
  rt_uint8_t report[5];
  rt_err_t result = RT_EEMPTY;
  message->event = TOUCH_EVENT_UP;
  if (read_regs(REG_CONTACTS, report, sizeof(report)) == RT_EOK) {
    const unsigned contacts = report[0] & 0x0fu, event = report[1] >> 6;
    if (contacts > 0u && (report[0] & 0xf0u) == 0u && (report[3] >> 4) != 0x0fu &&
        (event == EVENT_DOWN || event == EVENT_CONTACT)) {
      last_x = (rt_uint16_t)((report[1] & 0x07u) << 8 | report[2]);
      last_y = (rt_uint16_t)((report[3] & 0x07u) << 8 | report[4]);
      message->event = TOUCH_EVENT_DOWN;
    }
  } else {
    result = -RT_ERROR;
  }
  message->x = last_x;
  message->y = last_y;
  return result;
}

static rt_err_t init(void) {
  rt_touch_irq_pin_attach(PIN_IRQ_MODE_FALLING, on_report, RT_NULL);
  return rt_touch_irq_pin_enable(1);
}

static rt_err_t deinit(void) {
  rt_touch_irq_pin_enable(0);
  BSP_TP_PowerDown();
  return RT_EOK;
}

static rt_bool_t probe(void) {
  struct rt_i2c_configuration config = {
      .mode = 0, .addr = 0, .timeout = 50, .max_hz = 400000};
  bus = (struct rt_i2c_bus_device *)rt_device_find(TOUCH_DEVICE_NAME);
  if (bus == RT_NULL ||
      rt_device_open(&bus->parent, RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_TX |
                                       RT_DEVICE_FLAG_INT_RX) != RT_EOK) {
    LOG_E("no bus %s", TOUCH_DEVICE_NAME);
    return RT_FALSE;
  }
  rt_i2c_configure(bus, &config);
  return start() == RT_EOK ? RT_TRUE : RT_FALSE;
}

static struct touch_ops ops = {.read_point = read_point, .init = init, .deinit = deinit};

static int ft5446_register(void) {
  driver.probe = probe;
  driver.ops = &ops;
  driver.user_data = RT_NULL;
  driver.isr_sem = rt_sem_create("ft5446", 0, RT_IPC_FLAG_FIFO);
  if (driver.isr_sem == RT_NULL)
    return -RT_ENOMEM;
  rt_touch_drivers_register(&driver);
  return RT_EOK;
}
INIT_COMPONENT_EXPORT(ft5446_register);
