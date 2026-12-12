/* Ritmotron by DarthPoti - puente con la parte Qt
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include "guide-qt.h"
#include "ui-api.h"

struct rt_qt_fns {
	ct_guide_qt_show_fn guide_show;
	ct_codepoti_menu_add_fn menu_add;
	ct_codepoti_menu_check_fn menu_check;
	ct_codepoti_menu_remove_fn menu_remove;
	rt_resumen_show_fn resumen_show;
	rt_cascos_show_fn cascos_show;
	rt_panel_close_fn panel_close;
	rt_dock_create_fn dock_create;
	rt_dock_show_fn dock_show;
};

/* Carga la parte Qt (en Windows, ritmotron-ui.dll). Llamar una vez al
 * cargar el plugin, desde el hilo principal. */
void rt_qt_init(void);
/* Funciones de la parte Qt (alguna puede ser NULL si no se pudo cargar) */
const struct rt_qt_fns *rt_qt(void);

/* Abre la ventana del resumen (hilo de la interfaz). false si no hay Qt. */
bool rt_qt_resumen_show(int i);
/* Ventana «Como oir los avisos solo en tus cascos» (hilo de la interfaz) */
bool rt_qt_cascos_show(void);
/* Paneles › Ritmotron (una vez, hilo de la interfaz) */
void rt_qt_dock_add(void);
void rt_qt_dock_show(void);
/* Herramientas › CodePoti › Ritmotron › text (o Herramientas › flat sin Qt) */
void *rt_menu_add(const char *text, const char *flat, int checked, void (*cb)(void *), void *data);
void rt_menu_check(void *item, bool checked);
void rt_menu_shutdown(void);
void rt_pin_module(void);
