/*
 * Ritmotron by DarthPoti - plugin de OBS que te avisa en privado del ritmo
 * de tu directo: silencios largos, chat sin atender y recordatorios
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dladdr */
#endif
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <stdlib.h>
#include "version.h"
#include "ritmotron.h"
#include "pitido.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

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

/* El modulo se queda en memoria hasta que se cierra el proceso: si OBS lo
 * descargara con un hilo nuestro aun vivo, se cerraria de golpe. */
static void fijar_modulo(void)
{
#ifdef _WIN32
	HMODULE h = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
			   (LPCWSTR)(void *)fijar_modulo, &h);
#else
	Dl_info info;
	if (dladdr((void *)fijar_modulo, &info) && info.dli_fname)
		dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
#endif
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
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		escena_actual();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		escena_actual();
		rt_pitido_olvidar_prueba();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		rt_pitido_liberar();
		break;
	default:
		break;
	}
}

bool obs_module_load(void)
{
	fijar_modulo();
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
}

void obs_module_unload(void)
{
	if (tc_conectado)
		signal_handler_disconnect(obs_get_signal_handler(), "totalchatron_message", on_totalchatron, NULL);
	obs_frontend_remove_event_callback(on_frontend, NULL);
	rt_pitido_liberar();
}
