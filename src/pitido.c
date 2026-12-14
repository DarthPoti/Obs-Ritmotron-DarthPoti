/*
 * Ritmotron by DarthPoti - pitido solo en tus cascos
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Una fuente de audio propia, «Ritmotron · Avisos», que sale en el
 * Mezclador de audio de OBS como cualquier otra (beta 2: en la beta 1 era
 * privada y no se veia). De serie va en «Solo monitorizar»: OBS la manda al
 * dispositivo de monitorización (Ajustes › Audio › Avanzado) y la quita de la
 * mezcla que se emite o se graba. Lo que cambies en el mezclador (volumen,
 * silencio, monitorización) se guarda en fuente-avisos.json y se recupera al
 * abrir OBS. Para que OBS procese su audio tiene que estar en un canal de
 * salida (se busca uno libre empezando por el 63).
 *
 * Ojo, comprobado en la fase 0: si una fuente de «Audio del escritorio»
 * captura ese mismo dispositivo, el pitido entraria en el directo por ella
 * (en Windows y Linux; en Mac la captura de ScreenCaptureKit no oye a OBS).
 * Por eso, antes de sonar:
 *  1) comprobacion fija: dispositivo de monitorizacion = dispositivo de alguna
 *     captura de audio de salida activa y sin silenciar -> no suena;
 *  2) prueba con sonido (boton «Probar pitido», solo sin emitir ni grabar):
 *     un tono suave de 1 kHz y se escucha si aparece en esas capturas.
 */
#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/dstr.h>
#include <math.h>
#include <string.h>
#include "pitido.h"
#include "salida.h"
#include "atomico.h"

#define RATE 48000
#define BLOQUE 480 /* 10 ms */
#define MAX_MUESTRAS (RATE * 2)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *IDS_CAPTURA_SALIDA[] = {"wasapi_output_capture", "pulse_output_capture", "coreaudio_output_capture",
					   "alsa_output_capture", NULL};

static struct {
	pthread_mutex_t mtx;
	bool iniciado;
	obs_source_t *fuente;
	int canal;
	/* sonido en curso */
	float *muestras;
	size_t n, pos;
	float volumen;
	float vol_sonido; /* volumen del sonido en curso (la prueba va siempre igual) */
	/* prueba de fuga */
	bool probando;
	double sonda_e[16], sonda_tot[16];
	obs_source_t *sonda_src[16];
	int sonda_n;
	int prueba; /* -1 sin probar, RT_PITIDO_OK o RT_PITIDO_FUGA */
	char prueba_firma[1024]; /* dispositivos con los que se probo */
	char fuga_texto[256];
	bool forzar;  /* «Que suene igualmente» aunque se cuele */
	/* salida elegida (beta 3): "" = monitorizacion de OBS */
	char salida[256];
	char salida_nombre[160];
	char salida_error[160];
	/* hilo que toca por la salida elegida */
	pthread_t s_th;
	bool s_th_ok;
	volatile bool s_stop;
	os_event_t *s_ev;
	float *s_muestras; /* pendiente de tocar (lo suelta el hilo) */
	size_t s_n;
	float s_vol;
	char s_id[256];
	volatile long tocando;
	volatile long soltada; /* OBS esta vaciando la coleccion o cerrando: no se crea otra */
	bool cargado; /* fuente-avisos.json leido */
	int mon_guardado; /* -1 = nunca cambiado */
	float vol_guardado;
	bool mute_guardado;
} P = {.canal = -1, .volumen = 0.5f, .prueba = -1, .mon_guardado = -1, .vol_guardado = 1.0f};

struct pit_src {
	obs_source_t *src;
	pthread_t th;
	bool th_ok;
	volatile bool stop;
	os_event_t *ev;
};

static const char *pit_name(void *u)
{
	(void)u;
	return obs_module_text("Fuente.Avisos");
}

static void *pit_thread(void *d)
{
	struct pit_src *s = d;
	float buf[BLOQUE];
	os_set_thread_name("ritmotron-pitido");
	while (!s->stop) {
		os_event_timedwait(s->ev, 200);
		uint64_t ts = os_gettime_ns();
		for (;;) {
			if (s->stop)
				break;
			pthread_mutex_lock(&P.mtx);
			size_t quedan = P.muestras && P.pos < P.n ? P.n - P.pos : 0;
			size_t k = quedan < BLOQUE ? quedan : BLOQUE;
			for (size_t i = 0; i < BLOQUE; i++)
				buf[i] = i < k ? P.muestras[P.pos + i] * P.vol_sonido : 0.0f;
			P.pos += k;
			pthread_mutex_unlock(&P.mtx);
			if (!k)
				break;
			struct obs_source_audio a = {0};
			a.data[0] = (const uint8_t *)buf;
			a.frames = BLOQUE;
			a.speakers = SPEAKERS_MONO;
			a.format = AUDIO_FORMAT_FLOAT;
			a.samples_per_sec = RATE;
			a.timestamp = ts;
			obs_source_output_audio(s->src, &a);
			ts += 10000000ULL;
			os_sleepto_ns(ts);
		}
	}
	return NULL;
}

static void *pit_create(obs_data_t *settings, obs_source_t *source)
{
	(void)settings;
	struct pit_src *s = bzalloc(sizeof(*s));
	s->src = source;
	os_event_init(&s->ev, OS_EVENT_TYPE_AUTO);
	s->th_ok = pthread_create(&s->th, NULL, pit_thread, s) == 0;
	return s;
}

static void pit_destroy(void *d)
{
	struct pit_src *s = d;
	s->stop = true;
	os_event_signal(s->ev);
	if (s->th_ok)
		pthread_join(s->th, NULL);
	os_event_destroy(s->ev);
	bfree(s);
}

struct obs_source_info ritmotron_pitido_info = {
	.id = "ritmotron_pitido",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_AUDIO | OBS_SOURCE_CAP_DISABLED,
	.get_name = pit_name,
	.create = pit_create,
	.destroy = pit_destroy,
};

void rt_pitido_iniciar(void)
{
	if (!P.iniciado) {
		pthread_mutex_init(&P.mtx, NULL);
		P.iniciado = true;
	}
}

/* ---------- lo que el usuario cambia en el mezclador ---------- */

static void guarda_json(void)
{
	char *p = obs_module_config_path("fuente-avisos.json");
	if (!p)
		return;
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	obs_data_t *d = obs_data_create();
	obs_data_set_int(d, "monitorizacion", P.mon_guardado);
	obs_data_set_double(d, "volumen", P.vol_guardado);
	obs_data_set_bool(d, "silenciada", P.mute_guardado);
	obs_data_set_int(d, "prueba", P.prueba);
	obs_data_set_string(d, "prueba_firma", P.prueba_firma);
	obs_data_set_string(d, "fuga", P.fuga_texto);
	obs_data_save_json_safe(d, p, "tmp", "bak");
	obs_data_release(d);
	bfree(p);
}

static void carga_json(void)
{
	if (P.cargado)
		return;
	P.cargado = true;
	char *p = obs_module_config_path("fuente-avisos.json");
	obs_data_t *d = p ? obs_data_create_from_json_file_safe(p, "bak") : NULL;
	bfree(p);
	if (!d)
		return;
	obs_data_set_default_int(d, "monitorizacion", -1);
	obs_data_set_default_double(d, "volumen", 1.0);
	obs_data_set_default_int(d, "prueba", -1);
	P.mon_guardado = (int)obs_data_get_int(d, "monitorizacion");
	P.vol_guardado = (float)obs_data_get_double(d, "volumen");
	P.mute_guardado = obs_data_get_bool(d, "silenciada");
	P.prueba = (int)obs_data_get_int(d, "prueba");
	snprintf(P.prueba_firma, sizeof(P.prueba_firma), "%s", obs_data_get_string(d, "prueba_firma"));
	snprintf(P.fuga_texto, sizeof(P.fuga_texto), "%s", obs_data_get_string(d, "fuga"));
	obs_data_release(d);
}

static void al_cambiar(void *data, calldata_t *cd)
{
	(void)data;
	obs_source_t *src = calldata_ptr(cd, "source");
	if (!src || src != P.fuente)
		return;
	P.mon_guardado = (int)obs_source_get_monitoring_type(src);
	P.vol_guardado = obs_source_get_volume(src);
	P.mute_guardado = obs_source_muted(src);
	guarda_json();
}

static void conecta(obs_source_t *src, bool on)
{
	signal_handler_t *sh = obs_source_get_signal_handler(src);
	const char *sig[] = {"audio_monitoring", "volume", "mute"};
	for (int i = 0; i < 3; i++) {
		if (on)
			signal_handler_connect(sh, sig[i], al_cambiar, NULL);
		else
			signal_handler_disconnect(sh, sig[i], al_cambiar, NULL);
	}
}

static void suelta_fuente(void)
{
	if (!P.fuente)
		return;
	if (P.canal >= 0) {
		obs_source_t *c = obs_get_output_source(P.canal);
		if (c == P.fuente)
			obs_set_output_source(P.canal, NULL);
		obs_source_release(c);
		P.canal = -1;
	}
	conecta(P.fuente, false);
	obs_source_release(P.fuente);
	P.fuente = NULL;
}

static bool busca_mia(void *data, obs_source_t *src)
{
	obs_source_t **out = data;
	if (strcmp(obs_source_get_id(src), "ritmotron_pitido") == 0 && !obs_source_removed(src)) {
		*out = obs_source_get_ref(src);
		return false;
	}
	return true;
}

/* crea (o recupera) la fuente y la pone en un canal libre (se puede llamar
 * varias veces; desde cualquier hilo) */
static pthread_mutex_t fuente_mtx = PTHREAD_MUTEX_INITIALIZER;
static bool asegura_fuente_dentro(void);

/* dos hilos a la vez (una prueba y un aviso) no deben crear dos fuentes */
static bool asegura_fuente(void)
{
	pthread_mutex_lock(&fuente_mtx);
	bool ok = asegura_fuente_dentro();
	pthread_mutex_unlock(&fuente_mtx);
	return ok;
}

static bool asegura_fuente_dentro(void)
{
	carga_json();
	if (rt_atomico_leer(&P.soltada))
		return false;
	/* OBS quita todas las fuentes al cambiar de coleccion de escenas o al salir */
	if (P.fuente && obs_source_removed(P.fuente))
		suelta_fuente();
	if (P.fuente && P.canal >= 0) {
		obs_source_t *c = obs_get_output_source(P.canal);
		bool sigue = c == P.fuente;
		obs_source_release(c);
		if (sigue)
			return true;
		P.canal = -1;
	}
	if (!P.fuente) {
		obs_source_t *s = NULL;
		obs_enum_sources(busca_mia, &s); /* la guardo OBS en la coleccion de escenas */
		bool nueva = s == NULL;
		if (nueva)
			s = obs_source_create("ritmotron_pitido", obs_module_text("Fuente.Avisos"), NULL, NULL);
		if (!s)
			return false;
		P.fuente = s;
		if (nueva) {
			enum obs_monitoring_type mt = P.mon_guardado >= 0 ? (enum obs_monitoring_type)P.mon_guardado
									 : OBS_MONITORING_TYPE_MONITOR_ONLY;
			obs_source_set_monitoring_type(s, mt);
			obs_source_set_volume(s, P.vol_guardado);
			obs_source_set_muted(s, P.mute_guardado);
		}
		conecta(s, true);
	}
	for (int ch = MAX_CHANNELS - 1; ch >= 8; ch--) {
		obs_source_t *c = obs_get_output_source(ch);
		bool libre = c == NULL;
		obs_source_release(c);
		if (libre) {
			obs_set_output_source(ch, P.fuente);
			P.canal = ch;
			blog(LOG_INFO, "[Ritmotron] fuente «%s» en el mezclador (canal %d, %s)", obs_source_get_name(P.fuente),
			     ch,
			     obs_source_get_monitoring_type(P.fuente) == OBS_MONITORING_TYPE_MONITOR_ONLY
				     ? "solo monitorizar"
			     : obs_source_get_monitoring_type(P.fuente) == OBS_MONITORING_TYPE_MONITOR_AND_OUTPUT
				     ? "monitorizar y emitir"
				     : "sin monitorizar");
			return true;
		}
	}
	blog(LOG_WARNING, "[Ritmotron] no hay canal de salida libre para la fuente de avisos");
	return false;
}

void rt_pitido_preparar(void)
{
	if (!P.iniciado)
		return;
	(void)rt_atomico_poner(&P.soltada, 0);
	asegura_fuente();
}

/* OBS va a vaciar la coleccion de escenas (cambio de coleccion o salir): se
 * suelta la fuente para que la quite con las demas */
void rt_pitido_soltar(void)
{
	if (!P.iniciado)
		return;
	(void)rt_atomico_poner(&P.soltada, 1);
	for (int i = 0; i < 40 && P.probando; i++)
		os_sleep_ms(50);
	suelta_fuente();
}

void rt_pitido_forzar(bool on)
{
	P.forzar = on;
}

struct nombre_salida {
	const char *id;
	char *nombre;
	size_t size;
};

static bool nombre_cb(void *data, const char *name, const char *id)
{
	struct nombre_salida *b = data;
	if (id && strcmp(id, b->id) == 0) {
		snprintf(b->nombre, b->size, "%s", name ? name : id);
		return false;
	}
	return true;
}

bool rt_pitido_salida(const char *id)
{
	if (!id)
		id = "";
	pthread_mutex_lock(&P.mtx);
	bool igual = strcmp(P.salida, id) == 0;
	pthread_mutex_unlock(&P.mtx);
	if (igual && (P.salida_nombre[0] || !id[0]))
		return false;
	char nombre[160] = "";
	if (id[0]) {
		struct nombre_salida b = {id, nombre, sizeof(nombre)};
		if (strcmp(id, "default") != 0)
			obs_enum_audio_monitoring_devices(nombre_cb, &b);
		if (!nombre[0])
			snprintf(nombre, sizeof(nombre), "%s", strcmp(id, "default") == 0 ? obs_module_text("Salida.Defecto") : id);
	}
	pthread_mutex_lock(&P.mtx);
	snprintf(P.salida, sizeof(P.salida), "%s", id);
	snprintf(P.salida_nombre, sizeof(P.salida_nombre), "%s", nombre);
	P.salida_error[0] = 0;
	pthread_mutex_unlock(&P.mtx);
	if (!igual) {
		if (id[0])
			blog(LOG_INFO, "[Ritmotron] los avisos suenan por la salida «%s»", nombre);
		else
			blog(LOG_INFO, "[Ritmotron] los avisos suenan por la monitorización de OBS");
	}
	return !igual;
}

void rt_pitido_salida_info(char *nombre, size_t nombre_size, char *error, size_t error_size)
{
	pthread_mutex_lock(&P.mtx);
	if (nombre && nombre_size)
		snprintf(nombre, nombre_size, "%s", P.salida_nombre);
	if (error && error_size)
		snprintf(error, error_size, "%s", P.salida_error);
	pthread_mutex_unlock(&P.mtx);
}

int rt_pitido_monitorizacion(void)
{
	if (P.salida[0])
		return 3; /* salida propia: no depende de la monitorizacion */
	if (!P.fuente)
		return P.mon_guardado >= 0 ? P.mon_guardado : OBS_MONITORING_TYPE_MONITOR_ONLY;
	return (int)obs_source_get_monitoring_type(P.fuente);
}

void rt_pitido_liberar(void)
{
	if (!P.iniciado)
		return;
	/* una prueba en marcha usa la fuente: se espera (dura ~1 s) */
	for (int i = 0; i < 40 && P.probando; i++)
		os_sleep_ms(50);
	suelta_fuente();
	if (P.s_th_ok) {
		P.s_stop = true;
		os_event_signal(P.s_ev);
		pthread_join(P.s_th, NULL); /* como mucho lo que dura un aviso */
		os_event_destroy(P.s_ev);
		P.s_th_ok = false;
	}
	pthread_mutex_lock(&P.mtx);
	bfree(P.s_muestras);
	P.s_muestras = NULL;
	bfree(P.muestras);
	P.muestras = NULL;
	P.n = P.pos = 0;
	pthread_mutex_unlock(&P.mtx);
}

/* ---------- sonidos ---------- */

static size_t tono(float *out, size_t at, double f1, double f2, double seg, double amp)
{
	size_t n = (size_t)(seg * RATE);
	double fase = 0;
	for (size_t i = 0; i < n && at + i < MAX_MUESTRAS; i++) {
		double x = (double)i / (double)n;
		double env = x < 0.08 ? x / 0.08 : (x > 0.7 ? (1.0 - x) / 0.3 : 1.0); /* sin chasquidos */
		double f = f1 + (f2 - f1) * x;
		fase += 2.0 * M_PI * f / RATE;
		out[at + i] = (float)(amp * env * (sin(fase) + 0.25 * sin(2.0 * fase)));
	}
	return at + n;
}

static size_t hueco(size_t at, double seg)
{
	return at + (size_t)(seg * RATE);
}

static size_t sonido(int tipo, float *m)
{
	size_t at = 0;
	switch (tipo) {
	case RT_SONIDO_SILENCIO: /* dos notas que bajan: «eh, eh» */
		at = tono(m, at, 740, 700, 0.14, 0.6);
		at = hueco(at, 0.07);
		at = tono(m, at, 587, 560, 0.18, 0.6);
		break;
	case RT_SONIDO_CHAT: /* «ding» que sube */
		at = tono(m, at, 880, 880, 0.10, 0.5);
		at = tono(m, at, 1318, 1318, 0.22, 0.5);
		break;
	case RT_SONIDO_RECORDATORIO: /* tres toques cortos */
		for (int i = 0; i < 3; i++) {
			at = tono(m, at, 988, 988, 0.07, 0.5);
			at = hueco(at, 0.06);
		}
		break;
	case RT_SONIDO_SONDA: /* 1 kHz suave y estable para la prueba de fuga */
		at = tono(m, at, 1000, 1000, 0.6, 0.12);
		break;
	default:
		break;
	}
	return at < MAX_MUESTRAS ? at : MAX_MUESTRAS;
}

static void *salida_hilo(void *d)
{
	(void)d;
	os_set_thread_name("ritmotron-salida");
	while (!P.s_stop) {
		os_event_timedwait(P.s_ev, 500);
		pthread_mutex_lock(&P.mtx);
		float *m = P.s_muestras;
		size_t n = P.s_n;
		float vol = P.s_vol;
		char id[256];
		snprintf(id, sizeof(id), "%s", P.s_id);
		P.s_muestras = NULL;
		pthread_mutex_unlock(&P.mtx);
		if (!m)
			continue;
		(void)rt_atomico_poner(&P.tocando, 1);
		char err[160] = "";
		bool ok = rt_salida_tocar(id, m, n, RATE, vol, err, sizeof(err));
		(void)rt_atomico_poner(&P.tocando, 0);
		pthread_mutex_lock(&P.mtx);
		snprintf(P.salida_error, sizeof(P.salida_error), "%s", ok ? "" : err);
		pthread_mutex_unlock(&P.mtx);
		if (!ok)
			blog(LOG_WARNING, "[Ritmotron] el aviso no ha sonado por «%s»: %s", id, err);
		bfree(m);
	}
	return NULL;
}

/* toca por la salida elegida (en su hilo: abrir un dispositivo puede tardar) */
static void suena_salida(float *m, size_t n, float vol)
{
	if (!P.s_th_ok) {
		os_event_init(&P.s_ev, OS_EVENT_TYPE_AUTO);
		P.s_stop = false;
		P.s_th_ok = pthread_create(&P.s_th, NULL, salida_hilo, NULL) == 0;
		if (!P.s_th_ok) {
			os_event_destroy(P.s_ev);
			bfree(m);
			return;
		}
	}
	/* el volumen y el silencio de la fuente del mezclador tambien valen aqui */
	if (P.fuente) {
		vol *= obs_source_get_volume(P.fuente);
		if (obs_source_muted(P.fuente))
			vol = 0.0f;
	}
	pthread_mutex_lock(&P.mtx);
	bfree(P.s_muestras); /* si habia otro esperando, gana el nuevo */
	P.s_muestras = m;
	P.s_n = n;
	P.s_vol = vol;
	snprintf(P.s_id, sizeof(P.s_id), "%s", P.salida);
	pthread_mutex_unlock(&P.mtx);
	os_event_signal(P.s_ev);
}

static void suena(int tipo)
{
	float *m = bzalloc(sizeof(float) * MAX_MUESTRAS);
	size_t n = sonido(tipo, m);
	if (P.salida[0]) {
		suena_salida(m, n, tipo == RT_SONIDO_SONDA ? 0.5f : P.volumen);
		return;
	}
	pthread_mutex_lock(&P.mtx);
	bfree(P.muestras);
	P.muestras = m;
	P.n = n;
	P.pos = 0;
	P.vol_sonido = tipo == RT_SONIDO_SONDA ? 0.5f : P.volumen;
	pthread_mutex_unlock(&P.mtx);
	struct pit_src *s = P.fuente ? obs_obj_get_data(P.fuente) : NULL;
	if (s)
		os_event_signal(s->ev);
}

/* ---------- comprobacion de fuga ---------- */

static bool es_captura_salida(const char *id)
{
	for (int i = 0; id && IDS_CAPTURA_SALIDA[i]; i++)
		if (strcmp(id, IDS_CAPTURA_SALIDA[i]) == 0)
			return true;
	return false;
}

struct busca {
	const char *mon_id;
	int estado;
	char texto[256];
	struct dstr firma;
};

static bool mismo_dispositivo(const char *mon, const char *cap, int *estado)
{
	const char *m = mon && *mon ? mon : "default";
	const char *c = cap && *cap ? cap : "default";
	if (strcmp(m, c) == 0) {
		*estado = RT_PITIDO_FUGA;
		return true;
	}
	/* PulseAudio/PipeWire: la captura de una salida es «<salida>.monitor» */
	size_t lm = strlen(m);
	if (strncmp(c, m, lm) == 0 && strcmp(c + lm, ".monitor") == 0) {
		*estado = RT_PITIDO_FUGA;
		return true;
	}
	/* uno es «predeterminado» y el otro uno concreto: puede ser el mismo */
	if (strcmp(m, "default") == 0 || strcmp(c, "default") == 0) {
		if (*estado < RT_PITIDO_DUDA)
			*estado = RT_PITIDO_DUDA;
	}
	return false;
}

static bool busca_cb(void *data, obs_source_t *src)
{
	struct busca *b = data;
	if (!es_captura_salida(obs_source_get_id(src)))
		return true;
	if (!obs_source_active(src) || obs_source_muted(src) || obs_source_get_volume(src) < 0.0001f)
		return true;
	obs_data_t *s = obs_source_get_settings(src);
	const char *dev = s ? obs_data_get_string(s, "device_id") : "default";
	dstr_catf(&b->firma, "|%s", dev && *dev ? dev : "default");
	int antes = b->estado;
	bool igual = mismo_dispositivo(b->mon_id, dev, &b->estado);
	if (igual || b->estado != antes)
		snprintf(b->texto, sizeof(b->texto), "%s", obs_source_get_name(src));
	obs_data_release(s);
	(void)igual;
	return true;
}

static int comprobar(char *fuente, size_t fuente_size, struct dstr *firma)
{
	const char *mon_name = NULL, *mon_id = NULL;
	obs_get_audio_monitoring_device(&mon_name, &mon_id);
	if (P.salida[0])
		mon_id = P.salida; /* suena por la salida elegida, no por la monitorizacion */
	struct busca b = {.mon_id = mon_id, .estado = RT_PITIDO_OK};
	dstr_copy(&b.firma, mon_id && *mon_id ? mon_id : "default");
	obs_enum_sources(busca_cb, &b);
	/* lo que dijo la prueba con sonido vale mientras no cambien los dispositivos */
	bool misma = P.prueba >= 0 && strcmp(P.prueba_firma, b.firma.array) == 0;
	if (b.estado == RT_PITIDO_DUDA && misma)
		b.estado = P.prueba;
	if (b.estado == RT_PITIDO_OK && misma && P.prueba == RT_PITIDO_FUGA)
		b.estado = RT_PITIDO_FUGA;
	if (misma && P.prueba == RT_PITIDO_FUGA && !b.texto[0])
		snprintf(b.texto, sizeof(b.texto), "%s", P.fuga_texto);
	if (fuente && fuente_size)
		snprintf(fuente, fuente_size, "%s", b.texto);
	if (firma)
		dstr_copy(firma, b.firma.array);
	dstr_free(&b.firma);
	return b.estado;
}

int rt_pitido_comprobar(char *fuente, size_t fuente_size)
{
	return comprobar(fuente, fuente_size, NULL);
}

void rt_pitido_olvidar_prueba(void)
{
	P.prueba = -1;
	P.fuga_texto[0] = 0;
}

static void *probar_hilo(void *d);

void rt_pitido_volumen(float v)
{
	P.volumen = v < 0 ? 0 : v > 1 ? 1 : v;
}

bool rt_pitido_sonar(int tipo)
{
	if (!P.iniciado || P.probando)
		return false;
	carga_json();
	char f[256];
	int st = rt_pitido_comprobar(f, sizeof(f));
	if (st == RT_PITIDO_DUDA && !rt_en_directo()) {
		/* sin emitir ni grabar se puede probar ahora mismo (tono suave de 0,6 s
		 * en tus cascos) y saber si se colaria */
		blog(LOG_INFO, "[Ritmotron] pitido sin comprobar: se prueba ahora (sin emitir)");
		st = rt_pitido_probar(f, sizeof(f));
	}
	if (st != RT_PITIDO_OK && P.forzar) {
		blog(LOG_WARNING, "[Ritmotron] pitido: suena igualmente (elegido en los ajustes) aunque %s «%s»",
		     st == RT_PITIDO_FUGA ? "se colaría en el directo por" : "no se sabe si lo captaría", f);
		st = RT_PITIDO_OK;
	}
	if (st == RT_PITIDO_FUGA) {
		blog(LOG_WARNING, "[Ritmotron] pitido no: se oiría en el directo por «%s» (aviso solo en el panel)", f);
		return false;
	}
	if (st == RT_PITIDO_DUDA) {
		/* «nunca sale en el directo»: sin probar, no se arriesga */
		blog(LOG_WARNING, "[Ritmotron] pitido no: falta pulsar «Probar pitido» sin emitir para saber si «%s» "
				  "lo captaría (aviso solo en el panel)", f);
		return false;
	}
	if (!asegura_fuente())
		return false;
	if (obs_source_muted(P.fuente) ||
	    (!P.salida[0] && obs_source_get_monitoring_type(P.fuente) == OBS_MONITORING_TYPE_NONE))
		blog(LOG_WARNING, "[Ritmotron] la fuente «%s» está %s: el pitido no se oirá",
		     obs_source_get_name(P.fuente), obs_source_muted(P.fuente) ? "silenciada en el mezclador"
										 : "sin monitorización");
	suena(tipo);
	return true;
}

/* sin emitir y sin saber si se colaria: prueba sola (al abrir OBS o al
 * empezar una prueba); el resultado se guarda y vale mientras no cambien los
 * dispositivos */
void rt_pitido_auto_probar(void)
{
	if (!P.iniciado || P.probando || rt_en_directo())
		return;
	carga_json();
	if (rt_pitido_comprobar(NULL, 0) == RT_PITIDO_DUDA)
		rt_pitido_probar_en_hilo();
}

static void *auto_hilo(void *d)
{
	(void)d;
	os_set_thread_name("ritmotron-auto-pitido");
	os_sleep_ms(4000); /* que OBS acabe de abrir los dispositivos */
	rt_pitido_auto_probar();
	return NULL;
}

void rt_pitido_auto_probar_luego(void)
{
	pthread_t th;
	if (pthread_create(&th, NULL, auto_hilo, NULL) == 0)
		pthread_detach(th);
}

/* ---------- prueba con sonido ---------- */

/* energia en 1 kHz (Goertzel) frente a la energia total */
static void sonda_cb(void *param, obs_source_t *source, const struct audio_data *audio, bool muted)
{
	(void)muted;
	int i = (int)(intptr_t)param;
	if (i < 0 || i >= 16 || !audio->data[0])
		return;
	uint32_t sr = audio_output_get_sample_rate(obs_get_audio());
	const float *x = (const float *)audio->data[0];
	double w = 2.0 * M_PI * 1000.0 / sr, c = 2.0 * cos(w), s1 = 0, s2 = 0, tot = 0;
	for (uint32_t k = 0; k < audio->frames; k++) {
		double s0 = x[k] + c * s1 - s2;
		s2 = s1;
		s1 = s0;
		tot += (double)x[k] * x[k];
	}
	double pot = s1 * s1 + s2 * s2 - c * s1 * s2;
	(void)source;
	pthread_mutex_lock(&P.mtx);
	P.sonda_e[i] += pot / ((double)audio->frames * audio->frames / 4.0);
	P.sonda_tot[i] += tot / audio->frames * 2.0;
	pthread_mutex_unlock(&P.mtx);
}

static bool sonda_enum(void *data, obs_source_t *src)
{
	(void)data;
	if (P.sonda_n >= 16 || !es_captura_salida(obs_source_get_id(src)) || !obs_source_active(src))
		return true;
	P.sonda_src[P.sonda_n] = obs_source_get_ref(src);
	if (P.sonda_src[P.sonda_n]) {
		obs_source_add_audio_capture_callback(src, sonda_cb, (void *)(intptr_t)P.sonda_n);
		P.sonda_n++;
	}
	return true;
}

static int probar_dentro(char *texto, size_t texto_size);
static pthread_mutex_t prueba_mtx = PTHREAD_MUTEX_INITIALIZER;

/* una sola prueba a la vez (abrir los ajustes, el panel y el arranque pueden pedirla juntos) */
int rt_pitido_probar(char *texto, size_t texto_size)
{
	if (!P.iniciado)
		return RT_PITIDO_DUDA;
	pthread_mutex_lock(&prueba_mtx);
	bool ocupado = P.probando;
	P.probando = true;
	pthread_mutex_unlock(&prueba_mtx);
	if (ocupado) {
		/* la que ya va dira el resultado */
		for (int i = 0; i < 40 && P.probando; i++)
			os_sleep_ms(50);
		return rt_pitido_comprobar(texto, texto_size);
	}
	int st = probar_dentro(texto, texto_size);
	pthread_mutex_lock(&prueba_mtx);
	P.probando = false;
	pthread_mutex_unlock(&prueba_mtx);
	return st;
}

static int probar_dentro(char *texto, size_t texto_size)
{
	if (rt_en_directo()) {
		/* emitiendo o grabando no se prueba: solo suena si ya se sabe que es seguro */
		int st = rt_pitido_comprobar(texto, texto_size);
		if (st == RT_PITIDO_OK && asegura_fuente())
			suena(RT_SONIDO_CHAT);
		return st;
	}
	char f[256];
	struct dstr firma = {0};
	int antes = comprobar(f, sizeof(f), &firma);
	if (antes == RT_PITIDO_FUGA && P.prueba != RT_PITIDO_FUGA) {
		/* fuga clara sin necesidad de sonar */
		dstr_free(&firma);
		if (texto && texto_size)
			snprintf(texto, texto_size, "%s", f);
		return RT_PITIDO_FUGA;
	}
	if (!asegura_fuente()) {
		dstr_free(&firma);
		return RT_PITIDO_DUDA;
	}
	P.sonda_n = 0;
	memset(P.sonda_e, 0, sizeof(P.sonda_e));
	memset(P.sonda_tot, 0, sizeof(P.sonda_tot));
	obs_enum_sources(sonda_enum, NULL);
	suena(RT_SONIDO_SONDA);
	/* 0,6 s de tono + retraso del monitor y de la captura (abrir otra salida tarda algo mas) */
	os_sleep_ms(P.salida[0] ? 1600 : 1100);
	int estado = RT_PITIDO_OK;
	char quien[256] = "";
	for (int i = 0; i < P.sonda_n; i++) {
		obs_source_remove_audio_capture_callback(P.sonda_src[i], sonda_cb, (void *)(intptr_t)i);
		pthread_mutex_lock(&P.mtx);
		double e = P.sonda_e[i], tot = P.sonda_tot[i];
		pthread_mutex_unlock(&P.mtx);
		/* el tono de prueba sale a unos -24 dBFS: si llega con algo de energia y
		 * es buena parte de lo que se oye por esa captura, es nuestro */
		bool oido = e > 1e-6 && e > 0.1 * tot;
		blog(LOG_INFO, "[Ritmotron] prueba del pitido en «%s»: 1 kHz %.2g, total %.2g -> %s",
		     obs_source_get_name(P.sonda_src[i]), e, tot, oido ? "SE OYE" : "no se oye");
		if (oido) {
			estado = RT_PITIDO_FUGA;
			snprintf(quien, sizeof(quien), "%s", obs_source_get_name(P.sonda_src[i]));
		}
		obs_source_release(P.sonda_src[i]);
	}
	P.sonda_n = 0;
	P.prueba = estado;
	snprintf(P.prueba_firma, sizeof(P.prueba_firma), "%s", firma.array ? firma.array : "");
	dstr_free(&firma);
	snprintf(P.fuga_texto, sizeof(P.fuga_texto), "%s", quien);
	guarda_json();
	if (texto && texto_size)
		snprintf(texto, texto_size, "%s", quien);
	return estado;
}

static void *probar_hilo(void *d)
{
	(void)d;
	os_set_thread_name("ritmotron-prueba-pitido");
	char f[256];
	int st = rt_pitido_probar(f, sizeof(f));
	if (st == RT_PITIDO_FUGA)
		blog(LOG_WARNING, "[Ritmotron] PRUEBA DEL PITIDO: se oiría en el directo por «%s». Elige tus cascos en "
				  "Ajustes › Audio › Avanzado › Dispositivo de monitorización (distinto del audio del "
				  "escritorio) o usa solo el panel.", f);
	else
		blog(LOG_INFO, "[Ritmotron] PRUEBA DEL PITIDO: suena solo en tus cascos");
	return NULL;
}

void rt_pitido_probar_en_hilo(void)
{
	pthread_t th;
	if (pthread_create(&th, NULL, probar_hilo, NULL) == 0)
		pthread_detach(th);
}
