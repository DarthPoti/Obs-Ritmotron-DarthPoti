/* Ritmotron by DarthPoti - tabla de funciones del plugin para el panel
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "ui-api.h"

const struct rt_core_api *rt_core_api_get(void);
/* Los ponen guide.c y updater.c al arrancar */
extern void (*rt_ui_open_guide)(void);
extern void (*rt_ui_check_updates)(void);
