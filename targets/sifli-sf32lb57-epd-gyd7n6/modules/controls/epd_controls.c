/* SPDX-License-Identifier: MIT */
#include "epd_controls.h"

#include <rtthread.h>

#include "aw99703.h"
#include "epd_display.h"
#include "quickjs.h"

/* epaper.frontlight(percent, tone): tone is an aw99703_tone. */
static JSValue frontlight(JSContext *js, JSValueConst self, int argc, JSValueConst *argv) {
  (void)self;
  int32_t percent = 0, tone = AW99703_MIXED;
  if (argc < 1 || JS_ToInt32(js, &percent, argv[0]) != 0 ||
      (argc > 1 && JS_ToInt32(js, &tone, argv[1]) != 0))
    return JS_EXCEPTION;
  if (percent < 0 || percent > 100 || tone < AW99703_MIXED || tone > AW99703_WARM)
    return JS_ThrowRangeError(js, "frontlight takes 0 to 100 and a tone");
  return JS_NewBool(js, aw99703_set((uint8_t)percent, (aw99703_tone)tone));
}

static JSValue refresh(JSContext *js, JSValueConst self, int argc, JSValueConst *argv) {
  (void)js;
  (void)self;
  (void)argc;
  (void)argv;
  epd_display_refresh();
  return JS_UNDEFINED;
}

/* epaper.milliseconds(): since power-on. */
static JSValue milliseconds(JSContext *js, JSValueConst self, int argc, JSValueConst *argv) {
  (void)self;
  (void)argc;
  (void)argv;
  return JS_NewFloat64(js, (double)rt_tick_get() * 1000.0 / RT_TICK_PER_SECOND);
}

void epd_controls_guest_ready(void *context, struct JSContext *js) {
  (void)context;
  JSValue global = JS_GetGlobalObject(js);
  JSValue controls = JS_NewObject(js);
  const int status =
      JS_IsException(controls) ||
      JS_SetPropertyStr(js, controls, "frontlight",
                        JS_NewCFunction(js, frontlight, "frontlight", 2)) < 0 ||
      JS_SetPropertyStr(js, controls, "milliseconds",
                        JS_NewCFunction(js, milliseconds, "milliseconds", 0)) < 0 ||
      JS_SetPropertyStr(js, controls, "refresh", JS_NewCFunction(js, refresh, "refresh", 0)) < 0 ||
      JS_SetPropertyStr(js, global, "epaper", controls) < 0;
  if (status)
    rt_kprintf("[epd] globalThis.epaper is missing\n");
  JS_FreeValue(js, global);
}
