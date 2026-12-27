/* SPDX-License-Identifier: MIT */
/* The board functions an application calls: globalThis.epaper, for controls.ts. */
#pragma once

struct JSContext;

void epd_controls_guest_ready(void *context, struct JSContext *js);
