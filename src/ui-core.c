/* Ritmotron by DarthPoti - tabla de funciones del plugin para el panel
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui-core.h"
#include "ritmotron.h"
#include "pitido.h"
#include "version.h"

void (*rt_ui_open_guide)(void);
void (*rt_ui_check_updates)(void);

static const char *text(const char *key)
{
	return obs_module_text(key);
}

static const char *footer(void)
{
	return "Ritmotron " RITMOTRON_VERSION " by DarthPoti";
}

static int atender(const char *user)
{
	return ritmotron_ui_atender(user);
}

static void probar_pitido(void)
{
	rt_pitido_probar_en_hilo();
}

/* ---------- poner el filtro en el micro ---------- */

static bool es_micro(obs_source_t *src)
{
	const char *id = obs_source_get_unversioned_id(src);
	if (!id)
		return false;
	return !strcmp(id, "wasapi_input_capture") || !strcmp(id, "pulse_input_capture") ||
	       !strcmp(id, "coreaudio_input_capture") || !strcmp(id, "alsa_input_capture") ||
	       !strcmp(id, "jack_input_client");
}

struct busca {
	obs_source_t *micro;
};

static bool busca_cb(void *d, obs_source_t *src)
{
	struct busca *b = d;
	if (!b->micro && es_micro(src) && (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) &&
	    obs_source_active(src))
		b->micro = obs_source_get_ref(src);
	return true;
}

static bool tiene_filtro(obs_source_t *src)
{
	obs_source_t *f = obs_source_get_filter_by_name(src, "Ritmotron");
	if (f) {
		obs_source_release(f);
		return true;
	}
	return false;
}

/* El micro principal: el «Mic/Aux» de Audio (canales 3 a 6 de la salida) o,
 * si no hay, la primera captura de entrada de audio que se esta usando. */
obs_source_t *ritmotron_busca_micro(void)
{
	for (uint32_t ch = 3; ch <= 6; ch++) {
		obs_source_t *s = obs_get_output_source(ch);
		if (s && es_micro(s))
			return s;
		obs_source_release(s);
	}
	struct busca b = {NULL};
	obs_enum_sources(busca_cb, &b);
	return b.micro;
}

static bool anadir_al_micro(char *nombre, size_t n)
{
	if (nombre && n)
		nombre[0] = 0;
	obs_source_t *mic = ritmotron_busca_micro();
	if (!mic)
		return false;
	if (nombre && n)
		snprintf(nombre, n, "%s", obs_source_get_name(mic));
	if (!tiene_filtro(mic)) {
		obs_source_t *f = obs_source_create("ritmotron_audio_filter", "Ritmotron", NULL, NULL);
		if (f) {
			obs_source_filter_add(mic, f);
			obs_source_release(f);
			blog(LOG_INFO, "[Ritmotron] filtro añadido al micro «%s»", obs_source_get_name(mic));
		}
	}
	obs_source_release(mic);
	return true;
}

static void abrir_ajustes(void)
{
	obs_source_t *src = ritmotron_ui_fuente();
	if (!src) {
		src = ritmotron_busca_micro();
	}
	if (src) {
		obs_frontend_open_source_filters(src);
		obs_source_release(src);
	}
}

/* ---------- resumenes guardados ---------- */

#define MAX_GUARDADOS 200
static char *guardados[MAX_GUARDADOS];
static int n_guardados = 0;

static int cmp_desc(const void *a, const void *b)
{
	return strcmp(*(char *const *)b, *(char *const *)a);
}

static int resumenes(void)
{
	for (int i = 0; i < n_guardados; i++)
		bfree(guardados[i]);
	n_guardados = 0;
	char *dir = obs_module_config_path("resumenes");
	os_dir_t *d = dir ? os_opendir(dir) : NULL;
	struct os_dirent *e;
	while (d && (e = os_readdir(d)) != NULL && n_guardados < MAX_GUARDADOS) {
		size_t l = strlen(e->d_name);
		if (e->directory || l < 5 || strcmp(e->d_name + l - 4, ".txt") != 0)
			continue;
		guardados[n_guardados++] = bstrdup_n(e->d_name, l - 4);
	}
	if (d)
		os_closedir(d);
	bfree(dir);
	qsort(guardados, (size_t)n_guardados, sizeof(char *), cmp_desc);
	return n_guardados;
}

/* «2026-12-10_21-30» -> «2026-12-10 21:30» */
static void bonito(const char *base, char *out, size_t n)
{
	int y, mo, d, h, mi;
	if (sscanf(base, "%d-%d-%d_%d-%d", &y, &mo, &d, &h, &mi) == 5)
		snprintf(out, n, "%04d-%02d-%02d %02d:%02d", y, mo, d, h, mi);
	else
		snprintf(out, n, "%s", base);
}

static bool resumen_nombre(int i, char *out, size_t n)
{
	if (i < 0 || i >= n_guardados)
		return false;
	bonito(guardados[i], out, n);
	return true;
}

static bool en_ingles(void)
{
	const char *loc = obs_get_locale();
	return !(loc && strncmp(loc, "es", 2) == 0);
}

static bool resumen(int i, struct rt_ui_resumen *out)
{
	memset(out, 0, sizeof(*out));
	if (i < 0) {
		snprintf(out->titulo, sizeof(out->titulo), "%s", obs_module_text("Resumen.Ahora"));
		return ritmotron_ui_resumen_actual(out);
	}
	if (i >= n_guardados)
		return false;
	bonito(guardados[i], out->titulo, sizeof(out->titulo));
	struct dstr rel = {0};
	dstr_printf(&rel, "resumenes/%s.txt", guardados[i]);
	char *ruta = obs_module_config_path(rel.array);
	char *txt = ruta ? os_quick_read_utf8_file(ruta) : NULL;
	bfree(ruta);
	if (!txt) {
		dstr_free(&rel);
		return false;
	}
	/* el archivo lleva el resumen en español y luego en ingles */
	const char *marca = "Ritmotron by DarthPoti - stream summary";
	char *ing = strstr(txt, marca);
	const char *parte = txt;
	if (ing && en_ingles())
		parte = ing;
	else if (ing)
		*ing = 0;
	snprintf(out->texto, sizeof(out->texto), "%s", parte);
	/* silencio largo: «Silencios largos (75 s o más)» / «Long silences (75 s or more)» */
	const char *p = strstr(out->texto, "Silencios largos (");
	if (!p)
		p = strstr(out->texto, "Long silences (");
	p = p ? strchr(p, '(') : NULL;
	out->silencio_aviso_s = p ? atoi(p + 1) : 75;
	bfree(txt);
	out->hay = true;

	dstr_printf(&rel, "resumenes/%s.csv", guardados[i]);
	ruta = obs_module_config_path(rel.array);
	char *csv = ruta ? os_quick_read_utf8_file(ruta) : NULL;
	bfree(ruta);
	dstr_free(&rel);
	if (csv) {
		char *line = strchr(csv, '\n'); /* cabecera fuera */
		while (line && *line) {
			line++;
			int m;
			float h;
			unsigned ms, av;
			if (sscanf(line, "%d,%f,%u,%u", &m, &h, &ms, &av) == 4 && m >= 0 && m < RT_UI_MIN) {
				out->habla[m] = h;
				out->msgs[m] = (unsigned short)(ms > 65535 ? 65535 : ms);
				out->avisos[m] = (unsigned char)(av > 255 ? 255 : av);
				if (m + 1 > out->min_n)
					out->min_n = m + 1;
			}
			line = strchr(line, '\n');
		}
		bfree(csv);
	}
	return true;
}

static bool carpeta_resumenes(char *out, size_t n)
{
	char *dir = obs_module_config_path("resumenes");
	if (!dir)
		return false;
	os_mkdirs(dir);
	char *abs = os_get_abs_path_ptr(dir);
	snprintf(out, n, "%s", abs ? abs : dir);
	bfree(abs);
	bfree(dir);
	return true;
}

static void open_guide(void)
{
	if (rt_ui_open_guide)
		rt_ui_open_guide();
}

static void check_updates(void)
{
	if (rt_ui_check_updates)
		rt_ui_check_updates();
}

static bool data_path(const char *rel, char *out, size_t n)
{
	char *f = obs_module_file(rel);
	char *abs = f ? os_get_abs_path_ptr(f) : NULL;
	bool ok = abs != NULL;
	if (ok)
		snprintf(out, n, "%s", abs);
	bfree(abs);
	bfree(f);
	return ok;
}

/* ---------- salidas de audio para los avisos ---------- */

struct lista_salidas {
	struct rt_ui_salida *out;
	int n, max;
};

static void pon_salida(struct lista_salidas *l, const char *nombre, const char *id)
{
	if (l->n >= l->max)
		return;
	snprintf(l->out[l->n].nombre, sizeof(l->out[l->n].nombre), "%s", nombre);
	snprintf(l->out[l->n].id, sizeof(l->out[l->n].id), "%s", id);
	l->n++;
}

static bool salida_cb(void *data, const char *name, const char *id)
{
	if (id && *id && strcmp(id, "default") != 0)
		pon_salida(data, name ? name : id, id);
	return true;
}

static int salidas(struct rt_ui_salida *out, int max)
{
	struct lista_salidas l = {out, 0, max};
	pon_salida(&l, obs_module_text("Salida.Monitor"), "");
	pon_salida(&l, obs_module_text("Salida.Defecto"), "default");
	obs_enum_audio_monitoring_devices(salida_cb, &l);
	return l.n;
}

static const struct rt_core_api api = {
	RT_UI_ABI,
	text,
	footer,
	ritmotron_ui_estado,
	ritmotron_set_pausa,
	ritmotron_ui_prueba,
	atender,
	probar_pitido,
	anadir_al_micro,
	abrir_ajustes,
	ritmotron_ui_set_resumen_auto,
	resumenes,
	resumen_nombre,
	resumen,
	carpeta_resumenes,
	open_guide,
	check_updates,
	data_path,
	salidas,
	ritmotron_ui_salida,
	ritmotron_ui_set_salida,
};

const struct rt_core_api *rt_core_api_get(void)
{
	return &api;
}

void rt_ui_core_free(void)
{
	for (int i = 0; i < n_guardados; i++)
		bfree(guardados[i]);
	n_guardados = 0;
}
