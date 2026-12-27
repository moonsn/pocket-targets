/* SPDX-License-Identifier: MIT */
/* Accessors for native modules composed into the SF32LB57 e-paper host. */
#pragma once
#include <stdbool.h>

#include "epd_display.h"
#include "pocket/sifli.h"

pocket_runtime *sifli_epd_runtime(void);
pocket_sifli_guest *sifli_epd_guest(void);

/* Register an additional input source from a module's `init`, before boot. */
bool sifli_epd_register_input(const pocket_input_source_v1 *vtable, void *context);
