/*
 * Ritmotron by DarthPoti - plugin de OBS que te avisa en privado del ritmo
 * de tu directo: silencios largos, chat sin atender y recordatorios
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <stdlib.h>
#include <string.h>
#include "version.h"
#include "ritmotron.h"
#include "pitido.h"
#include "qtbridge.h"
#include "guide.h"
#include "updater.h"
#include "ui-core.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("ritmotron", "es-ES")
OBS_MODULE_AUTHOR("DarthPoti")

extern struct obs_source_info ritmotron_filter_info;
static bool tc_conectado = false;

const char *obs_module_name(void)
{
	return "Ritmotron";
}

const char *obs_module_description(void)
{
	return "Ritmotron by DarthPoti: te avisa en privado de silencios largos, chat sin atender y recordatorios";
}

void ritmotron_add_info(obs_properties_t *props, const char *text)
{
	/* URL file:/// absoluta: en Windows obs_module_file da una ruta relativa
	 * y Qt no encuentra la imagen (arreglo de Clipatron) */
	char *rel = obs_module_file("logo-ritmotron.png");
	char *logo = rel ? os_get_abs_path_ptr(rel) : NULL;
	bfree(rel);
	if (!logo) {
		obs_properties_add_text(props, "info", text, OBS_TEXT_INFO);
		return;
	}
	struct dstr url = {0};
	dstr_copy(&url, "file://");
	if (logo[0] != '/')
		dstr_cat(&url, "/");
	for (const unsigned char *c = (const unsigned char *)logo; *c; c++) {
		if (*c == '\\')
			dstr_cat_ch(&url, '/');
		else if (*c <= ' ' || *c >= 0x7f || *c == '%' || *c == '#' || *c == '?' || *c == '"' ||
			 *c == '\'' || *c == '<' || *c == '>')
			dstr_catf(&url, "%%%02X", *c);
		else
			dstr_cat_ch(&url, (char)*c);
	}
	struct dstr s = {0};
	dstr_printf(&s,
		    "<table><tr><td><img src=\"%s\" width=\"48\" height=\"48\"></td>"
		    "<td style=\"padding-left:10px;vertical-align:middle\">%s</td></tr></table>",
		    url.array, text);
	obs_properties_add_text(props, "info", s.array, OBS_TEXT_INFO);
	dstr_free(&s);
	dstr_free(&url);
	bfree(logo);
}

/* ---------- TotalChatron ---------- */

bool ritmotron_totalchatron_presente(void)
{
	/* RITMOTRON_TOTALCHATRON=1 solo para las pruebas automaticas */
	return obs_get_module("totalchatron") != NULL || getenv("RITMOTRON_TOTALCHATRON") != NULL;
}

static void on_totalchatron(void *data, calldata_t *cd)
{
	(void)data;
	long long kind = calldata_int(cd, "kind");
	if (kind != 0 && kind != 1)
		return;
	const char *plat = calldata_string(cd, "platform");
	const char *user = calldata_string(cd, "user");
	const char *text = calldata_string(cd, "text");
	if (plat && user && *user)
		ritmotron_mensaje_totalchatron(plat, user, text ? text : "", (int)kind);
}

static void conectar_totalchatron(void)
{
	if (tc_conectado || !ritmotron_totalchatron_presente())
		return;
	signal_handler_connect(obs_get_signal_handler(), "totalchatron_message", on_totalchatron, NULL);
	tc_conectado = true;
	blog(LOG_INFO, "[Ritmotron] TotalChatron encontrado: se lee el chat de todas sus redes");
}

/* ---------- menu, atajos y panel ---------- */

static obs_hotkey_id atajo_pausa = OBS_INVALID_HOTKEY_ID, atajo_atendido = OBS_INVALID_HOTKEY_ID;
static void *menu_pausa = NULL;

static void marca_menu(void *data)
{
	(void)data;
	rt_menu_check(menu_pausa, ritmotron_ui_pausado());
}

/* desde cualquier hilo: el menu se actualiza en el de la interfaz */
void ritmotron_set_pausa(bool on)
{
	ritmotron_ui_pausa(on);
	if (menu_pausa)
		obs_queue_task(OBS_TASK_UI, marca_menu, NULL, false);
}

static void menu_alternar_pausa(void *data)
{
	(void)data;
	ritmotron_set_pausa(!ritmotron_ui_pausado());
}

static void menu_anadir(void *data)
{
	(void)data;
	char nombre[128];
	if (rt_core_api_get()->anadir_al_micro(nombre, sizeof(nombre))) {
		obs_source_t *mic = ritmotron_busca_micro();
		if (mic) {
			obs_frontend_open_source_filters(mic);
			obs_source_release(mic);
		}
	} else {
		blog(LOG_WARNING, "[Ritmotron] no hay ningún micrófono en OBS al que poner el filtro");
		rt_qt_dock_show();
	}
}

static void menu_cascos(void *data)
{
	(void)data;
	if (!rt_qt_cascos_show())
		blog(LOG_WARNING, "[Ritmotron] la ayuda de los cascos no está disponible (falta la parte Qt)");
}

static void menu_resumen(void *data)
{
	(void)data;
	if (!rt_qt_resumen_show(-1))
		blog(LOG_WARNING, "[Ritmotron] la ventana del resumen no está disponible (falta la parte Qt)");
}

static void menu_panel(void *data)
{
	(void)data;
	rt_qt_dock_show();
}

static void al_pulsar(void *data, obs_hotkey_id id, obs_hotkey_t *hk, bool pulsado)
{
	(void)id;
	(void)hk;
	if (!pulsado)
		return;
	if (data == (void *)1)
		ritmotron_set_pausa(!ritmotron_ui_pausado());
	else
		ritmotron_ui_atender(NULL);
}

static void al_guardar(obs_data_t *datos, bool guardando, void *p)
{
	(void)p;
	if (guardando) {
		obs_data_array_t *a = obs_hotkey_save(atajo_pausa);
		obs_data_set_array(datos, "ritmotron_pausa", a);
		obs_data_array_release(a);
		a = obs_hotkey_save(atajo_atendido);
		obs_data_set_array(datos, "ritmotron_atendido", a);
		obs_data_array_release(a);
	} else {
		obs_data_array_t *a = obs_data_get_array(datos, "ritmotron_pausa");
		obs_hotkey_load(atajo_pausa, a);
		obs_data_array_release(a);
		a = obs_data_get_array(datos, "ritmotron_atendido");
		obs_hotkey_load(atajo_atendido, a);
		obs_data_array_release(a);
	}
}

/* La primera vez el panel acoplable se muestra solo (la guia sale encima) */
static void primera_vez_panel(void)
{
	char *p = obs_module_config_path("estado.json");
	if (!p)
		return;
	obs_data_t *st = obs_data_create_from_json_file_safe(p, "bak");
	if (!st)
		st = obs_data_create();
	if (!obs_data_get_bool(st, "panel_mostrado") || getenv("RITMOTRON_ABRIR_PANEL")) {
		obs_data_set_bool(st, "panel_mostrado", true);
		char *dir = obs_module_config_path("");
		if (dir) {
			os_mkdirs(dir);
			bfree(dir);
		}
		obs_data_save_json_safe(st, p, "tmp", "bak");
		rt_qt_dock_show();
	}
	obs_data_release(st);
	bfree(p);
	if (getenv("RITMOTRON_DEMO")) {
		char n[128];
		rt_core_api_get()->anadir_al_micro(n, sizeof(n));
	}
	const char *res = getenv("RITMOTRON_ABRIR_RESUMEN");
	if (res)
		rt_qt_resumen_show(strcmp(res, "guardado") == 0 ? 0 : -1);
	if (getenv("RITMOTRON_ABRIR_CASCOS"))
		rt_qt_cascos_show();
	if (getenv("RITMOTRON_ABRIR_FILTROS"))
		rt_core_api_get()->abrir_ajustes();
}

/* ---------- eventos de OBS ---------- */

static void escena_actual(void)
{
	obs_source_t *s = obs_frontend_get_current_scene();
	ritmotron_escena(s ? obs_source_get_name(s) : "");
	obs_source_release(s);
}

static void on_frontend(enum obs_frontend_event ev, void *data)
{
	(void)data;
	switch (ev) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
		ritmotron_estado_obs(obs_frontend_streaming_active(), obs_frontend_recording_active());
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		escena_actual();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		escena_actual();
		rt_pitido_preparar();
		rt_pitido_auto_probar_luego();
		primera_vez_panel();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		rt_pitido_soltar();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		escena_actual();
		rt_pitido_preparar();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		rt_pitido_soltar();
		rt_pitido_liberar();
		break;
	default:
		break;
	}
}

bool obs_module_load(void)
{
	rt_pin_module();
	rt_qt_init();
	rt_pitido_iniciar();
	signal_handler_add(obs_get_signal_handler(), "void ritmotron_aviso(string tipo, string texto, int nivel, bool pitido)");
	signal_handler_add(obs_get_signal_handler(), "void ritmotron_resumen(string ruta, string texto)");
	obs_register_source(&ritmotron_filter_info);
	obs_register_source(&ritmotron_pitido_info);
	blog(LOG_INFO, "[Ritmotron] by DarthPoti, versión %s cargado", RITMOTRON_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	conectar_totalchatron();
	obs_frontend_add_event_callback(on_frontend, NULL);
	atajo_pausa = obs_hotkey_register_frontend("ritmotron.pausa", obs_module_text("Atajo.Pausa"), al_pulsar,
						   (void *)1);
	atajo_atendido = obs_hotkey_register_frontend("ritmotron.atendido", obs_module_text("Atajo.Atendido"),
						      al_pulsar, (void *)2);
	obs_frontend_add_save_callback(al_guardar, NULL);
	/* sin interfaz de OBS (pruebas) no hay menu ni panel */
	if (!obs_frontend_get_main_window())
		return;
	rt_qt_dock_add();
	rt_guide_init();
	rt_menu_add(obs_module_text("Menu.Sub.Panel"), obs_module_text("Menu.Panel"), -1, menu_panel, NULL);
	rt_menu_add(obs_module_text("Menu.Sub.Anadir"), obs_module_text("Menu.Anadir"), -1, menu_anadir, NULL);
	rt_menu_add(obs_module_text("Menu.Sub.Resumen"), obs_module_text("Menu.Resumen"), -1, menu_resumen, NULL);
	rt_menu_add(obs_module_text("Menu.Sub.Cascos"), obs_module_text("Menu.Cascos"), -1, menu_cascos, NULL);
	menu_pausa = rt_menu_add(obs_module_text("Menu.Sub.Pausa"), obs_module_text("Menu.Pausa"), 0,
				 menu_alternar_pausa, NULL);
	rt_updater_init();
}

void obs_module_unload(void)
{
	if (tc_conectado)
		signal_handler_disconnect(obs_get_signal_handler(), "totalchatron_message", on_totalchatron, NULL);
	obs_frontend_remove_event_callback(on_frontend, NULL);
	obs_frontend_remove_save_callback(al_guardar, NULL);
	if (atajo_pausa != OBS_INVALID_HOTKEY_ID)
		obs_hotkey_unregister(atajo_pausa);
	if (atajo_atendido != OBS_INVALID_HOTKEY_ID)
		obs_hotkey_unregister(atajo_atendido);
	rt_guide_shutdown();
	rt_menu_shutdown();
	rt_updater_shutdown();
	rt_ui_core_free();
	rt_pitido_liberar();
}
