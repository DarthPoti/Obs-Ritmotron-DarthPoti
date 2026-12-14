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

/* para el panel (ritmotron-filter.c); todos piden el primer filtro vivo */
struct rt_ui_estado;
struct rt_ui_resumen;
void ritmotron_ui_estado(struct rt_ui_estado *out);
void ritmotron_ui_pausa(bool on);  /* pausa manual de todos los filtros */
bool ritmotron_ui_pausado(void);
void ritmotron_ui_prueba(bool on); /* prueba manual de todos los filtros */
int ritmotron_ui_atender(const char *user);
bool ritmotron_ui_resumen_actual(struct rt_ui_resumen *out);
void ritmotron_ui_set_resumen_auto(bool on);
void ritmotron_ui_set_salida(const char *id); /* salida de los avisos en todos los filtros */
const char *ritmotron_ui_salida(void);        /* la elegida ("" = monitorizacion de OBS) */
/* micro del primer filtro (con referencia: obs_source_release) o NULL */
obs_source_t *ritmotron_ui_fuente(void);
/* ui-core.c */
obs_source_t *ritmotron_busca_micro(void);
void rt_ui_core_free(void);
void ritmotron_set_pausa(bool on); /* plugin-main.c: tambien marca el menu */
