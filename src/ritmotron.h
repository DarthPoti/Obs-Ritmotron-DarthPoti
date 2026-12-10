/* Ritmotron by DarthPoti - funciones compartidas del plugin
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <obs-module.h>
#include <stdbool.h>

/* plugin-main.c */
void ritmotron_add_info(obs_properties_t *props, const char *text);
bool ritmotron_totalchatron_presente(void);

/* ritmotron-filter.c */
void ritmotron_estado_obs(bool emitiendo, bool grabando);
void ritmotron_escena(const char *nombre);
void ritmotron_mensaje_totalchatron(const char *plat, const char *user, const char *texto, int kind);
