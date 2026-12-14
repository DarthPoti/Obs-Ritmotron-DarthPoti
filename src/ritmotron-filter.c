/*
 * Ritmotron by DarthPoti - filtro de audio que vigila el ritmo de tu directo
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Se pone en la fuente del microfono. No cambia el audio: solo mide si
 * hablas. Junto con el chat (TotalChatron o conexion propia a Twitch, Kick y
 * YouTube) te avisa EN PRIVADO cuando llevas rato callado, cuando hay
 * mensajes sin atender y cuando toca un recordatorio. Nada de esto sale en
 * el directo: el pitido va solo a tus cascos (monitorizacion) y el aviso
 * visual sale en el panel acoplable «Ritmotron» (y en la señal
 * «ritmotron_aviso»). Al acabar el directo guarda un resumen.
 */
#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/dstr.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "ritmotron.h"
#include "ritmo.h"
#include "pitido.h"
#include "voz.h"
#include "chat.h"
#include "texto.h"
#include "ui-api.h"

#define T_(s) obs_module_text(s)

enum { VIGILAR_DIRECTO = 0, VIGILAR_DIRECTO_GRABANDO = 1, VIGILAR_SIEMPRE = 2 };

#define RECORDATORIOS_DEFECTO "45 | Bebe agua\n60 | Estira y descansa la vista\n# 30 | Recuerda el !discord"

struct ritmotron {
	obs_source_t *source;

	pthread_mutex_t mtx; /* protege todo lo de abajo hasta «fin mtx» */
	struct rt_ritmo r;
	int vigilar;
	bool pitido;
	bool pausa_mute;
	bool pausa_manual;
	char *escenas_pausa; /* ",pausa,volvemos enseguida," normalizado */
	bool usar_totalchatron;
	char chat_estado[RC_PLATFORM_COUNT][160];
	char ultimo_aviso[400];
	char ultimo_resumen[512];
	bool prueba_manual; /* «Empezar prueba» del boton */
	bool resumen_auto;
	bool pitido_forzar;
	/* fin mtx */

	/* conexiones propias de chat */
	rc_conn_t *conn[RC_PLATFORM_COUNT];
	char conn_canal[RC_PLATFORM_COUNT][128];

	/* voz */
	struct rt_voz *voz;
	char *voz_modelo;
	pthread_mutex_t voz_mtx; /* protege el puntero voz frente al hilo de audio */

	/* hilo de vigilancia */
	pthread_t th;
	bool th_ok;
	volatile bool stop;
	os_event_t *ev;

	/* audio (solo hilo de audio) */
	float *mono;
	size_t mono_cap;
};

static double now_s(void)
{
	return (double)os_gettime_ns() / 1e9;
}

/* ---------- estado global (eventos de OBS) ---------- */

static volatile long g_emitiendo = 0, g_grabando = 0;
static pthread_mutex_t g_mtx = PTHREAD_MUTEX_INITIALIZER;
static char g_escena[256] = "";

/* ultimo aviso y resumen, para el panel (protegidos por g_mtx) */
static uint32_t g_aviso_seq = 0, g_resumen_seq = 0;
static int g_aviso_tipo = 0, g_aviso_nivel = 0;
static double g_aviso_t = 0;
static char g_aviso[400] = "";

static pthread_mutex_t vivos_mtx = PTHREAD_MUTEX_INITIALIZER;
static struct ritmotron *vivos[16];

static void vivos_add(struct ritmotron *rt, bool add)
{
	pthread_mutex_lock(&vivos_mtx);
	for (int i = 0; i < 16; i++) {
		if (add && !vivos[i]) {
			vivos[i] = rt;
			break;
		}
		if (!add && vivos[i] == rt)
			vivos[i] = NULL;
	}
	pthread_mutex_unlock(&vivos_mtx);
}

void ritmotron_estado_obs(bool emitiendo, bool grabando)
{
	__atomic_store_n(&g_emitiendo, emitiendo ? 1 : 0, __ATOMIC_SEQ_CST);
	__atomic_store_n(&g_grabando, grabando ? 1 : 0, __ATOMIC_SEQ_CST);
	pthread_mutex_lock(&vivos_mtx);
	for (int i = 0; i < 16; i++)
		if (vivos[i])
			os_event_signal(vivos[i]->ev);
	pthread_mutex_unlock(&vivos_mtx);
}

void ritmotron_escena(const char *nombre)
{
	pthread_mutex_lock(&g_mtx);
	rt_normaliza(nombre ? nombre : "", g_escena, sizeof(g_escena));
	pthread_mutex_unlock(&g_mtx);
}

bool rt_en_directo(void)
{
	return __atomic_load_n(&g_emitiendo, __ATOMIC_SEQ_CST) || __atomic_load_n(&g_grabando, __ATOMIC_SEQ_CST);
}

/* ---------- chat ---------- */

static void apunta_chat(struct ritmotron *rt, const char *plat, const char *user, const char *texto, bool evento)
{
	pthread_mutex_lock(&rt->mtx);
	int prio = rt_chat(&rt->r, now_s(), plat, user, texto, evento);
	pthread_mutex_unlock(&rt->mtx);
	if (prio >= RT_P_PREGUNTA || getenv("RITMOTRON_DEBUG"))
		blog(LOG_INFO, "[Ritmotron] chat (%s) %s: «%s» -> %s", plat, user, texto ? texto : "",
		     prio < 0 ? "no cuenta" : prio == RT_P_EVENTO ? "evento" : prio == RT_P_MENCION ? "te nombra"
						     : prio == RT_P_PREGUNTA ? "pregunta" : "normal");
}

void ritmotron_mensaje_totalchatron(const char *plat, const char *user, const char *texto, int kind)
{
	pthread_mutex_lock(&vivos_mtx);
	for (int i = 0; i < 16; i++) {
		struct ritmotron *rt = vivos[i];
		if (!rt)
			continue;
		pthread_mutex_lock(&rt->mtx);
		bool usar = rt->usar_totalchatron;
		pthread_mutex_unlock(&rt->mtx);
		if (usar)
			apunta_chat(rt, plat, user, texto, kind == 1);
	}
	pthread_mutex_unlock(&vivos_mtx);
}

static const char *plat_id(rc_platform_t p)
{
	switch (p) {
	case RC_TWITCH:
		return "twitch";
	case RC_KICK:
		return "kick";
	case RC_YOUTUBE:
		return "youtube";
	default:
		return "otra";
	}
}

static void on_conn(void *data, const rc_msg_t *m)
{
	struct ritmotron *rt = data;
	if (m->kind == RC_EV_STATUS) {
		pthread_mutex_lock(&rt->mtx);
		if (m->platform < RC_PLATFORM_COUNT)
			snprintf(rt->chat_estado[m->platform], sizeof(rt->chat_estado[0]), "%s",
				 m->status_text ? m->status_text : "");
		pthread_mutex_unlock(&rt->mtx);
		return;
	}
	if (m->kind == RC_EV_CHAT) {
		apunta_chat(rt, plat_id(m->platform), m->user, m->text, false);
	} else if (m->kind == RC_EV_NOTICE || m->kind == RC_EV_PAID) {
		struct dstr t = {0};
		dstr_printf(&t, "%s%s%s", m->amount_text ? m->amount_text : "",
			    m->amount_text && m->text && *m->text ? " · " : "", m->text ? m->text : "");
		apunta_chat(rt, plat_id(m->platform), m->user ? m->user : "?", t.array ? t.array : "", true);
		dstr_free(&t);
	}
}

static void actualiza_conexiones(struct ritmotron *rt, obs_data_t *s)
{
	static const char *claves[RC_PLATFORM_COUNT] = {"canal_twitch", "canal_kick", "canal_youtube", NULL};
	pthread_mutex_lock(&rt->mtx);
	bool tc = rt->usar_totalchatron && ritmotron_totalchatron_presente();
	pthread_mutex_unlock(&rt->mtx);
	for (int p = 0; p < RC_PLATFORM_COUNT; p++) {
		char quiero[128] = "";
		if (claves[p] && !tc) {
			const char *v = obs_data_get_string(s, claves[p]);
			if (p == RC_YOUTUBE) {
				snprintf(quiero, sizeof(quiero), "%s", v ? v : "");
				/* sin espacios alrededor */
				size_t a = 0, b = strlen(quiero);
				while (quiero[a] == ' ')
					a++;
				while (b > a && quiero[b - 1] == ' ')
					b--;
				memmove(quiero, quiero + a, b - a);
				quiero[b - a] = 0;
			} else if (!rt_canal_limpio(v, quiero, sizeof(quiero))) {
				quiero[0] = 0;
			}
		}
		if (strcmp(quiero, rt->conn_canal[p]) == 0)
			continue;
		if (rt->conn[p]) {
			rc_conn_stop(rt->conn[p]);
			rt->conn[p] = NULL;
		}
		snprintf(rt->conn_canal[p], sizeof(rt->conn_canal[p]), "%s", quiero);
		pthread_mutex_lock(&rt->mtx);
		rt->chat_estado[p][0] = 0;
		pthread_mutex_unlock(&rt->mtx);
		if (quiero[0])
			rt->conn[p] = rc_conn_start((rc_platform_t)p, quiero, on_conn, rt);
	}
}

/* ---------- voz ---------- */

static char *voz_apodos(void *ctx, unsigned *version, bool solo_version)
{
	struct ritmotron *rt = ctx;
	pthread_mutex_lock(&rt->mtx);
	*version = rt->r.version_apodos;
	char *l = solo_version ? NULL : rt_apodos_pendientes(&rt->r);
	pthread_mutex_unlock(&rt->mtx);
	return l;
}

static void voz_oido(void *ctx, const char *palabra, double conf)
{
	struct ritmotron *rt = ctx;
	pthread_mutex_lock(&rt->mtx);
	int n = rt_voz_palabra(&rt->r, now_s(), palabra);
	pthread_mutex_unlock(&rt->mtx);
	if (n)
		blog(LOG_INFO, "[Ritmotron] has nombrado a «%s» (confianza %.2f): %d mensaje(s) atendido(s)", palabra,
		     conf, n);
}

static void voz_marcar(void *ctx, bool (*conoce)(void *, const char *), void *modelo)
{
	struct ritmotron *rt = ctx;
	pthread_mutex_lock(&rt->mtx);
	rt_marcar_nombrables(&rt->r, conoce, modelo);
	pthread_mutex_unlock(&rt->mtx);
}

static void voz_frase(void *ctx, const struct rt_voz_pal *p, int n, bool parcial)
{
	struct ritmotron *rt = ctx;
	struct rt_pal q[48];
	if (n > 48)
		n = 48;
	for (int i = 0; i < n; i++) {
		snprintf(q[i].w, sizeof(q[i].w), "%s", p[i].w);
		q[i].conf = p[i].conf;
		q[i].t = p[i].t;
	}
	pthread_mutex_lock(&rt->mtx);
	bool antes = rt->r.hablando;
	double conf_antes = rt->r.confirmada;
	int hechos = rt_frase(&rt->r, now_s(), q, n, parcial);
	bool confirma = rt->r.confirmada > conf_antes && !antes;
	pthread_mutex_unlock(&rt->mtx);
	if (hechos)
		blog(LOG_INFO, "[Ritmotron] has leído en voz alta %d mensaje(s) del chat: atendido(s)", hechos);
	if (confirma && getenv("RITMOTRON_DEBUG"))
		blog(LOG_INFO, "[Ritmotron] palabras de verdad: hablas");
}

static void actualiza_voz(struct ritmotron *rt, bool nombres, bool libre, const char *modelo)
{
	bool quiero = nombres || libre;
	bool cambia = !rt->voz_modelo || strcmp(rt->voz_modelo, modelo ? modelo : "") != 0;
	struct rt_voz *vieja = NULL;
	pthread_mutex_lock(&rt->voz_mtx);
	if (rt->voz && (!quiero || cambia)) {
		vieja = rt->voz;
		rt->voz = NULL;
	}
	pthread_mutex_unlock(&rt->voz_mtx);
	rt_voz_destruir(vieja);
	bfree(rt->voz_modelo);
	rt->voz_modelo = bstrdup(modelo ? modelo : "");
	if (quiero) {
		pthread_mutex_lock(&rt->voz_mtx);
		bool hay = rt->voz != NULL;
		pthread_mutex_unlock(&rt->voz_mtx);
		if (!hay) {
			struct rt_voz *v = rt_voz_crear(modelo, voz_apodos, voz_oido, voz_marcar, voz_frase, rt);
			pthread_mutex_lock(&rt->voz_mtx);
			rt->voz = v;
			pthread_mutex_unlock(&rt->voz_mtx);
		}
		pthread_mutex_lock(&rt->voz_mtx);
		rt_voz_config(rt->voz, nombres, libre);
		pthread_mutex_unlock(&rt->voz_mtx);
	}
}

/* ---------- avisos y resumen ---------- */

static const char *TIPO_ID[RT_AV_TIPOS] = {"silencio", "chat", "recordatorio"};

static void emite_aviso(struct ritmotron *rt, const struct rt_aviso *a, bool pitido)
{
	bool sono = pitido && rt_pitido_sonar(a->tipo);
	blog(LOG_INFO, "[Ritmotron] AVISO (%s%s): %s", TIPO_ID[a->tipo], sono ? ", pitido" : "", a->texto);
	pthread_mutex_lock(&rt->mtx);
	snprintf(rt->ultimo_aviso, sizeof(rt->ultimo_aviso), "%s", a->texto);
	pthread_mutex_unlock(&rt->mtx);
	pthread_mutex_lock(&g_mtx);
	g_aviso_seq++;
	g_aviso_tipo = a->tipo;
	g_aviso_nivel = a->nivel;
	g_aviso_t = now_s();
	snprintf(g_aviso, sizeof(g_aviso), "%s", a->texto);
	pthread_mutex_unlock(&g_mtx);
	struct calldata cd;
	calldata_init(&cd);
	calldata_set_string(&cd, "tipo", TIPO_ID[a->tipo]);
	calldata_set_string(&cd, "texto", a->texto);
	calldata_set_int(&cd, "nivel", a->nivel);
	calldata_set_bool(&cd, "pitido", sono);
	signal_handler_signal(obs_get_signal_handler(), "ritmotron_aviso", &cd);
	calldata_free(&cd);
}

static void guarda_resumen(struct ritmotron *rt, char *txt_es, char *txt_en, char *csv)
{
	char nombre[64];
	time_t t = time(NULL);
	struct tm tmv;
#ifdef _WIN32
	localtime_s(&tmv, &t);
#else
	localtime_r(&t, &tmv);
#endif
	strftime(nombre, sizeof(nombre), "resumenes/%Y-%m-%d_%H-%M", &tmv);
	char *base = obs_module_config_path(nombre);
	char *dir = obs_module_config_path("resumenes");
	if (dir)
		os_mkdirs(dir);
	struct dstr ruta = {0};
	bool ok = false;
	if (base) {
		dstr_printf(&ruta, "%s.txt", base);
		struct dstr todo = {0};
		dstr_printf(&todo, "%s\n\n%s", txt_es, txt_en);
		ok = os_quick_write_utf8_file(ruta.array, todo.array, todo.len, false);
		dstr_free(&todo);
		struct dstr rc = {0};
		dstr_printf(&rc, "%s.csv", base);
		os_quick_write_utf8_file(rc.array, csv, strlen(csv), false);
		dstr_free(&rc);
	}
	blog(LOG_INFO, "[Ritmotron] RESUMEN DEL DIRECTO%s%s\n%s", ok ? " guardado en " : "", ok ? ruta.array : "",
	     txt_es);
	pthread_mutex_lock(&rt->mtx);
	snprintf(rt->ultimo_resumen, sizeof(rt->ultimo_resumen), "%s", ok ? ruta.array : "");
	pthread_mutex_unlock(&rt->mtx);
	pthread_mutex_lock(&g_mtx);
	g_resumen_seq++;
	pthread_mutex_unlock(&g_mtx);
	struct calldata cd;
	calldata_init(&cd);
	calldata_set_string(&cd, "ruta", ok ? ruta.array : "");
	calldata_set_string(&cd, "texto", txt_es);
	signal_handler_signal(obs_get_signal_handler(), "ritmotron_resumen", &cd);
	calldata_free(&cd);
	dstr_free(&ruta);
	bfree(base);
	bfree(dir);
}

static bool escena_en_pausa(struct ritmotron *rt)
{
	char esc[256];
	pthread_mutex_lock(&g_mtx);
	snprintf(esc, sizeof(esc), "%s", g_escena);
	pthread_mutex_unlock(&g_mtx);
	if (!esc[0] || !rt->escenas_pausa)
		return false;
	char key[260];
	snprintf(key, sizeof(key), ",%s,", esc);
	return strstr(rt->escenas_pausa, key) != NULL;
}

/* RITMOTRON_DEMO=1 (solo para las capturas de la guia): prueba en marcha y
 * unos mensajes de ejemplo en el chat */
static void demo(struct ritmotron *rt)
{
	static const char *m[][4] = {
		{"twitch", "LunaGamer", "¿qué sensibilidad usas en el ratón?", "how do you set your mouse sensitivity?"},
		{"kick", "ElTioPaco", "poti sube el volumen del juego porfa", "poti turn the game volume up please"},
		{"youtube", "Marta R.", "primera vez por aquí, me encanta el canal", "first time here, love the channel"},
		{"twitch", "xX_Dark99_Xx", "esa jugada ha sido brutal", "that play was insane"},
	};
	const char *loc = obs_get_locale();
	int en = loc && strncmp(loc, "es", 2) == 0 ? 2 : 3;
	pthread_mutex_lock(&rt->mtx);
	rt->prueba_manual = true;
	rt_set_nombres(&rt->r, "poti, darth");
	pthread_mutex_unlock(&rt->mtx);
	os_sleep_ms(400);
	for (int i = 0; i < 4; i++) {
		pthread_mutex_lock(&rt->mtx);
		rt_chat(&rt->r, now_s() - 40 + i * 6, m[i][0], m[i][1], m[i][en], false);
		pthread_mutex_unlock(&rt->mtx);
	}
}

static void *vigia_hilo(void *d)
{
	struct ritmotron *rt = d;
	os_set_thread_name("ritmotron-vigia");
	struct rt_aviso av[8];
	bool demo_hecha = !getenv("RITMOTRON_DEMO");
	while (!rt->stop) {
		os_event_timedwait(rt->ev, 250);
		if (rt->stop)
			break;
		double t = now_s();
		obs_source_t *padre = obs_filter_get_parent(rt->source);
		bool mute = padre && obs_source_muted(padre);
		bool emit = __atomic_load_n(&g_emitiendo, __ATOMIC_SEQ_CST) != 0;
		bool grab = __atomic_load_n(&g_grabando, __ATOMIC_SEQ_CST) != 0;

		pthread_mutex_lock(&rt->voz_mtx);
		bool libre = rt_voz_libre_listo(rt->voz);
		pthread_mutex_unlock(&rt->voz_mtx);

		char *txt_es = NULL, *txt_en = NULL, *csv = NULL;
		pthread_mutex_lock(&rt->mtx);
		if (libre != rt->r.palabras_listo)
			blog(LOG_INFO, "[Ritmotron] %s", libre ? "hablar = palabras de verdad (reconocedor listo)"
							       : "hablar = sonido en el micro (sin reconocedor de palabras)");
		rt_palabras_listo(&rt->r, libre);
		bool quiero = rt->prueba_manual || rt->vigilar == VIGILAR_SIEMPRE || emit ||
			      (rt->vigilar == VIGILAR_DIRECTO_GRABANDO && grab);
		if (quiero && !rt->r.vigilando) {
			rt_empezar(&rt->r, t);
			blog(LOG_INFO, "[Ritmotron] vigilando el ritmo (%s)",
			     rt->prueba_manual ? "prueba" : emit ? "en directo" : grab ? "grabando" : "siempre");
		} else if (!quiero && rt->r.vigilando) {
			rt_terminar(&rt->r, t);
			txt_es = rt_resumen_txt(&rt->r, false);
			txt_en = rt_resumen_txt(&rt->r, true);
			csv = rt_resumen_csv(&rt->r);
		}
		bool pausa = rt->pausa_manual || (rt->pausa_mute && mute) || escena_en_pausa(rt);
		if (pausa != rt->r.pausado)
			blog(LOG_INFO, "[Ritmotron] avisos de silencio %s", pausa ? "en pausa" : "activos otra vez");
		rt_pausar(&rt->r, t, pausa);
		int n = rt_tick(&rt->r, t, av, 8);
		bool pitido = rt->pitido;
		pthread_mutex_unlock(&rt->mtx);

		if (!demo_hecha && rt->r.vigilando) {
			demo_hecha = true;
			demo(rt);
		}
		if (demo_hecha && getenv("RITMOTRON_DEMO_FIN") && rt->prueba_manual && rt->r.vigilando &&
		    t - rt->r.t_inicio > atof(getenv("RITMOTRON_DEMO_FIN"))) {
			pthread_mutex_lock(&rt->mtx);
			rt->prueba_manual = false; /* demo: acaba la prueba y sale el resumen */
			pthread_mutex_unlock(&rt->mtx);
			os_event_signal(rt->ev);
		}
		if (demo_hecha && getenv("RITMOTRON_DEMO_PAUSA") && !rt->pausa_manual && rt->r.vigilando &&
		    t - rt->r.t_inicio > atof(getenv("RITMOTRON_DEMO_PAUSA"))) {
			pthread_mutex_lock(&rt->mtx);
			rt->pausa_manual = true; /* demo: captura del panel en pausa */
			pthread_mutex_unlock(&rt->mtx);
		}
		if (!demo_hecha && rt->stop == false && !rt->r.vigilando) {
			pthread_mutex_lock(&rt->mtx);
			rt->prueba_manual = true;
			pthread_mutex_unlock(&rt->mtx);
		}
		/* fuera del candado: OBS, señales y archivos */
		for (int i = 0; i < n; i++)
			emite_aviso(rt, &av[i], pitido);
		if (txt_es) {
			guarda_resumen(rt, txt_es, txt_en, csv);
			free(txt_es);
			free(txt_en);
			free(csv);
		}
	}
	return NULL;
}

/* ---------- filtro ---------- */

static const char *rt_get_name(void *unused)
{
	(void)unused;
	return T_("Ritmotron");
}

static struct obs_audio_data *rt_filter_audio(void *data, struct obs_audio_data *audio)
{
	struct ritmotron *rt = data;
	uint32_t frames = audio->frames;
	size_t ch = audio_output_get_channels(obs_get_audio());
	uint32_t rate = audio_output_get_sample_rate(obs_get_audio());
	if (!frames || !ch || !rate)
		return audio;
	if (rt->mono_cap < frames) {
		rt->mono = brealloc(rt->mono, frames * sizeof(float));
		rt->mono_cap = frames;
	}
	double e = 0;
	for (uint32_t i = 0; i < frames; i++) {
		float m = 0.0f;
		for (size_t c = 0; c < ch; c++) {
			const float *p = (const float *)audio->data[c];
			if (p)
				m += p[i];
		}
		m /= (float)ch;
		rt->mono[i] = m;
		e += (double)m * m;
	}
	double rms = sqrt(e / frames);
	double db = rms > 1e-10 ? 20.0 * log10(rms) : -200.0;
	pthread_mutex_lock(&rt->mtx);
	rt_audio(&rt->r, now_s(), db, (double)frames / rate);
	pthread_mutex_unlock(&rt->mtx);
	pthread_mutex_lock(&rt->voz_mtx);
	if (rt->voz)
		rt_voz_audio(rt->voz, rt->mono, frames, rate);
	pthread_mutex_unlock(&rt->voz_mtx);
	return audio;
}

static void rt_update(void *data, obs_data_t *s)
{
	struct ritmotron *rt = data;
	struct rt_cfg c;
	rt_cfg_defecto(&c);
	c.avisar_silencio = obs_data_get_bool(s, "avisar_silencio");
	c.silencio_s = (double)obs_data_get_int(s, "silencio_s");
	c.repetir_s = (double)obs_data_get_int(s, "repetir_s");
	c.umbral_db = obs_data_get_bool(s, "umbral_auto") ? 0.0 : (double)obs_data_get_int(s, "umbral_db");
	c.avisar_chat = obs_data_get_bool(s, "avisar_chat");
	c.chat_espera_s = (double)obs_data_get_int(s, "chat_espera_s");
	c.chat_prio_espera_s = (double)obs_data_get_int(s, "chat_prio_espera_s");
	bool modo_voz = obs_data_get_bool(s, "modo_voz");
	c.modo_voz = modo_voz;
	c.habla_palabras = obs_data_get_bool(s, "habla_palabras");
	c.leer_atiende = obs_data_get_bool(s, "leer_atiende");
	const char *loc = obs_get_locale();
	c.ingles = !(loc && strncmp(loc, "es", 2) == 0);

	/* tus cuentas: los canales que pones (el de YouTube si es un @nombre) */
	struct dstr cuentas = {0};
	const char *ct = obs_data_get_string(s, "canal_twitch");
	const char *ck = obs_data_get_string(s, "canal_kick");
	const char *cy = obs_data_get_string(s, "canal_youtube");
	char limpio[128];
	if (rt_canal_limpio(ct, limpio, sizeof(limpio)))
		dstr_catf(&cuentas, "%s,", limpio);
	if (rt_canal_limpio(ck, limpio, sizeof(limpio)))
		dstr_catf(&cuentas, "%s,", limpio);
	if (cy && cy[0] == '@')
		dstr_catf(&cuentas, "%s,", cy + 1);
	dstr_catf(&cuentas, "%s", obs_data_get_string(s, "mis_cuentas"));

	char esc_norm[1024];
	struct dstr esc = {0};
	dstr_copy(&esc, ",");
	const char *p = obs_data_get_string(s, "escenas_pausa");
	while (p && *p) {
		size_t n = strcspn(p, ",;\n");
		char trozo[256];
		snprintf(trozo, sizeof(trozo), "%.*s", (int)(n < 255 ? n : 255), p);
		rt_normaliza(trozo, esc_norm, sizeof(esc_norm));
		if (esc_norm[0])
			dstr_catf(&esc, "%s,", esc_norm);
		p += n;
		while (*p == ',' || *p == ';' || *p == '\n')
			p++;
	}

	pthread_mutex_lock(&rt->mtx);
	rt->r.cfg = c;
	rt_set_nombres(&rt->r, obs_data_get_string(s, "nombres"));
	rt_set_cuentas(&rt->r, cuentas.array ? cuentas.array : "");
	rt_set_ignorar(&rt->r, obs_data_get_string(s, "ignorar"));
	rt_set_recordatorios(&rt->r, obs_data_get_string(s, "recordatorios"));
	rt->vigilar = (int)obs_data_get_int(s, "vigilar");
	rt->pitido = obs_data_get_bool(s, "pitido");
	rt->pausa_mute = obs_data_get_bool(s, "pausa_mute");
	rt->usar_totalchatron = obs_data_get_bool(s, "totalchatron");
	rt->resumen_auto = obs_data_get_bool(s, "resumen_auto");
	rt->pitido_forzar = obs_data_get_bool(s, "pitido_siempre");
	bfree(rt->escenas_pausa);
	rt->escenas_pausa = bstrdup(esc.array);
	pthread_mutex_unlock(&rt->mtx);
	dstr_free(&cuentas);
	dstr_free(&esc);

	rt_pitido_volumen((float)obs_data_get_int(s, "volumen") / 100.0f);
	rt_pitido_forzar(obs_data_get_bool(s, "pitido_siempre"));
	rt_pitido_salida(obs_data_get_string(s, "salida_avisos"));
	actualiza_conexiones(rt, s);
	actualiza_voz(rt, modo_voz, c.habla_palabras || c.leer_atiende, obs_data_get_string(s, "modelo"));
	os_event_signal(rt->ev);
}

static void rt_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "vigilar", VIGILAR_DIRECTO);
	obs_data_set_default_bool(s, "avisar_silencio", true);
	obs_data_set_default_int(s, "silencio_s", 75);
	obs_data_set_default_int(s, "repetir_s", 60);
	obs_data_set_default_bool(s, "umbral_auto", true);
	obs_data_set_default_int(s, "umbral_db", -45);
	obs_data_set_default_bool(s, "pitido", true);
	obs_data_set_default_int(s, "volumen", 70);
	obs_data_set_default_bool(s, "pitido_siempre", false);
	obs_data_set_default_string(s, "salida_avisos", ""); /* "" = monitorizacion de OBS */
	obs_data_set_default_bool(s, "pausa_mute", true);
	obs_data_set_default_string(s, "escenas_pausa", "");
	obs_data_set_default_bool(s, "avisar_chat", true);
	obs_data_set_default_int(s, "chat_espera_s", 45);
	obs_data_set_default_int(s, "chat_prio_espera_s", 25);
	obs_data_set_default_bool(s, "totalchatron", true);
	obs_data_set_default_bool(s, "resumen_auto", true);
	/* el texto de serie va en el idioma de OBS («\n» en el .ini = salto de linea) */
	struct dstr rec = {0};
	dstr_copy(&rec, T_("Recordatorios.Defecto"));
	dstr_replace(&rec, "\\n", "\n");
	obs_data_set_default_string(s, "recordatorios", rec.len ? rec.array : RECORDATORIOS_DEFECTO);
	dstr_free(&rec);
	obs_data_set_default_bool(s, "modo_voz", false);
	obs_data_set_default_bool(s, "habla_palabras", true);
	obs_data_set_default_bool(s, "leer_atiende", true);
	char *model = obs_module_file("modelo-es");
	obs_data_set_default_string(s, "modelo", model ? model : "");
	bfree(model);
}

/* lista de salidas: la monitorizacion de OBS, la del sistema y cada dispositivo */
static bool salida_cb(void *data, const char *name, const char *id)
{
	obs_property_t *p = data;
	if (id && *id && strcmp(id, "default") != 0)
		obs_property_list_add_string(p, name ? name : id, id);
	return true;
}

static void llena_salidas(obs_property_t *p)
{
	obs_property_list_add_string(p, T_("Salida.Monitor"), "");
	obs_property_list_add_string(p, T_("Salida.Defecto"), "default");
	obs_enum_audio_monitoring_devices(salida_cb, p);
}

static void pon_estado_pitido(obs_properties_t *props)
{
	obs_property_t *e = obs_properties_get(props, "pitido_estado");
	if (!e)
		return;
	char f[256];
	int st = rt_pitido_comprobar(f, sizeof(f));
	struct dstr t = {0};
	dstr_printf(&t, st == RT_PITIDO_FUGA ? T_("Pitido.Fuga") : st == RT_PITIDO_DUDA ? T_("Pitido.Duda")
										: T_("Pitido.Ok"),
		    f);
	obs_property_set_description(e, t.array);
	obs_property_text_set_info_type(e, st == RT_PITIDO_FUGA   ? OBS_TEXT_INFO_ERROR
					   : st == RT_PITIDO_DUDA ? OBS_TEXT_INFO_WARNING
								  : OBS_TEXT_INFO_NORMAL);
	dstr_free(&t);
}

static bool salida_cambia(obs_properties_t *props, obs_property_t *p, obs_data_t *settings)
{
	(void)p;
	/* OBS tambien llama aqui al abrir los ajustes: solo se prueba si cambia */
	bool cambia = rt_pitido_salida(obs_data_get_string(settings, "salida_avisos"));
	pon_estado_pitido(props);
	if (cambia && !rt_en_directo())
		rt_pitido_auto_probar_luego();
	return cambia;
}

static bool b_probar(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)props;
	(void)p;
	(void)data;
	rt_pitido_probar_en_hilo();
	return false;
}

static bool b_prueba(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)props;
	(void)p;
	struct ritmotron *rt = data;
	pthread_mutex_lock(&rt->mtx);
	rt->prueba_manual = !rt->prueba_manual;
	pthread_mutex_unlock(&rt->mtx);
	os_event_signal(rt->ev);
	return false;
}

static bool b_atendido(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)props;
	(void)p;
	struct ritmotron *rt = data;
	pthread_mutex_lock(&rt->mtx);
	int n = rt_atender(&rt->r, now_s(), NULL);
	pthread_mutex_unlock(&rt->mtx);
	blog(LOG_INFO, "[Ritmotron] botón Atendido: %d mensaje(s)", n);
	return false;
}

static bool b_pausa(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)props;
	(void)p;
	struct ritmotron *rt = data;
	pthread_mutex_lock(&rt->mtx);
	rt->pausa_manual = !rt->pausa_manual;
	pthread_mutex_unlock(&rt->mtx);
	os_event_signal(rt->ev);
	return false;
}

static obs_properties_t *rt_properties(void *data)
{
	struct ritmotron *rt = data;
	obs_properties_t *props = obs_properties_create();
	ritmotron_add_info(props, T_("Info"));

	/* estado */
	if (rt) {
		struct dstr t = {0};
		pthread_mutex_lock(&rt->mtx);
		double sil = rt->r.vigilando && !rt->r.hablando ? now_s() - rt->r.silencio_desde : 0;
		dstr_printf(&t, T_("Estado"), rt->r.vigilando ? T_("Si") : T_("No"), rt->r.pausado ? T_("EnPausa") : "",
			    (int)sil, (int)rt->r.n_msgs, rt->r.avisos[0] + rt->r.avisos[1] + rt->r.avisos[2],
			    rt->r.nivel_db, rt->r.umbral_actual);
		if (rt->ultimo_aviso[0])
			dstr_catf(&t, "<br>%s %s", T_("UltimoAviso"), rt->ultimo_aviso);
		if (rt->ultimo_resumen[0])
			dstr_catf(&t, "<br>%s %s", T_("UltimoResumen"), rt->ultimo_resumen);
		pthread_mutex_unlock(&rt->mtx);
		obs_properties_add_text(props, "estado", t.array, OBS_TEXT_INFO);
		dstr_free(&t);
	}
	obs_properties_add_button(props, "b_prueba", T_("Prueba"), b_prueba);
	obs_properties_add_button(props, "b_pausa", T_("Pausa"), b_pausa);
	obs_properties_add_button(props, "b_atendido", T_("Atendido"), b_atendido);

	/* cuando */
	obs_properties_t *g = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(g, "vigilar", T_("Vigilar"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Vigilar.Directo"), VIGILAR_DIRECTO);
	obs_property_list_add_int(p, T_("Vigilar.DirectoGrabando"), VIGILAR_DIRECTO_GRABANDO);
	obs_property_list_add_int(p, T_("Vigilar.Siempre"), VIGILAR_SIEMPRE);
	p = obs_properties_add_bool(g, "pausa_mute", T_("PausaMute"));
	p = obs_properties_add_text(g, "escenas_pausa", T_("EscenasPausa"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("EscenasPausa.Ayuda"));
	obs_properties_add_group(props, "g_cuando", T_("Grupo.Cuando"), OBS_GROUP_NORMAL, g);

	/* silencio */
	g = obs_properties_create();
	obs_properties_add_bool(g, "avisar_silencio", T_("AvisarSilencio"));
	p = obs_properties_add_int_slider(g, "silencio_s", T_("SilencioS"), 15, 600, 5);
	obs_property_int_set_suffix(p, " s");
	obs_property_set_long_description(p, T_("SilencioS.Ayuda"));
	p = obs_properties_add_int_slider(g, "repetir_s", T_("RepetirS"), 15, 600, 5);
	obs_property_int_set_suffix(p, " s");
	p = obs_properties_add_bool(g, "umbral_auto", T_("UmbralAuto"));
	obs_property_set_long_description(p, T_("UmbralAuto.Ayuda"));
	p = obs_properties_add_int_slider(g, "umbral_db", T_("UmbralDb"), -70, -10, 1);
	obs_property_int_set_suffix(p, " dB");
	obs_properties_add_group(props, "g_silencio", T_("Grupo.Silencio"), OBS_GROUP_NORMAL, g);

	/* como avisa */
	g = obs_properties_create();
	p = obs_properties_add_bool(g, "pitido", T_("Pitido"));
	obs_property_set_long_description(p, T_("Pitido.Ayuda"));
	p = obs_properties_add_int_slider(g, "volumen", T_("Volumen"), 0, 100, 5);
	obs_property_int_set_suffix(p, " %");
	{
		char f[256];
		int st = rt_pitido_comprobar(f, sizeof(f));
		struct dstr t = {0};
		dstr_printf(&t, st == RT_PITIDO_FUGA ? T_("Pitido.Fuga") : st == RT_PITIDO_DUDA ? T_("Pitido.Duda")
											: T_("Pitido.Ok"),
			    f);
		obs_property_t *e = obs_properties_add_text(g, "pitido_estado", t.array, OBS_TEXT_INFO);
		if (st != RT_PITIDO_OK)
			obs_property_text_set_info_type(e, st == RT_PITIDO_FUGA ? OBS_TEXT_INFO_ERROR
										 : OBS_TEXT_INFO_WARNING);
		dstr_free(&t);
	}
	p = obs_properties_add_list(g, "salida_avisos", T_("Salida"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_set_long_description(p, T_("Salida.Ayuda"));
	llena_salidas(p);
	obs_property_set_modified_callback(p, salida_cambia);
	obs_properties_add_button(g, "b_probar", T_("ProbarPitido"), b_probar);
	p = obs_properties_add_bool(g, "pitido_siempre", T_("PitidoSiempre"));
	obs_property_set_long_description(p, T_("PitidoSiempre.Ayuda"));
	obs_properties_add_text(g, "pitido_cascos", T_("Pitido.Cascos"), OBS_TEXT_INFO);
	obs_properties_add_bool(g, "resumen_auto", T_("ResumenAuto"));
	obs_properties_add_group(props, "g_avisos", T_("Grupo.Avisos"), OBS_GROUP_NORMAL, g);

	/* chat */
	g = obs_properties_create();
	obs_properties_add_bool(g, "avisar_chat", T_("AvisarChat"));
	p = obs_properties_add_bool(g, "totalchatron", T_("TotalChatron"));
	obs_property_set_long_description(p, T_("TotalChatron.Ayuda"));
	p = obs_properties_add_text(g, "canal_twitch", T_("CanalTwitch"), OBS_TEXT_DEFAULT);
	p = obs_properties_add_text(g, "canal_kick", T_("CanalKick"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("CanalKick.Ayuda"));
	p = obs_properties_add_text(g, "canal_youtube", T_("CanalYoutube"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("CanalYoutube.Ayuda"));
	if (rt) {
		struct dstr t = {0};
		pthread_mutex_lock(&rt->mtx);
		bool tc = rt->usar_totalchatron && ritmotron_totalchatron_presente();
		if (tc)
			dstr_copy(&t, T_("Chat.ConTotalChatron"));
		for (int i = 0; i < RC_PLATFORM_COUNT && !tc; i++)
			if (rt->conn_canal[i][0])
				dstr_catf(&t, "%s%s %s: %s", t.len ? "<br>" : "", rc_platform_name((rc_platform_t)i),
					  rt->conn_canal[i], rt->chat_estado[i][0] ? rt->chat_estado[i] : "...");
		pthread_mutex_unlock(&rt->mtx);
		if (t.len)
			obs_properties_add_text(g, "chat_estado", t.array, OBS_TEXT_INFO);
		dstr_free(&t);
	}
	p = obs_properties_add_text(g, "nombres", T_("Nombres"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("Nombres.Ayuda"));
	p = obs_properties_add_text(g, "mis_cuentas", T_("MisCuentas"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("MisCuentas.Ayuda"));
	p = obs_properties_add_int_slider(g, "chat_espera_s", T_("ChatEspera"), 10, 300, 5);
	obs_property_int_set_suffix(p, " s");
	p = obs_properties_add_int_slider(g, "chat_prio_espera_s", T_("ChatPrioEspera"), 10, 300, 5);
	obs_property_int_set_suffix(p, " s");
	obs_property_set_long_description(p, T_("ChatPrioEspera.Ayuda"));
	p = obs_properties_add_text(g, "ignorar", T_("Ignorar"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("Ignorar.Ayuda"));
	obs_properties_add_group(props, "g_chat", T_("Grupo.Chat"), OBS_GROUP_NORMAL, g);

	/* voz */
	g = obs_properties_create();
	p = obs_properties_add_bool(g, "habla_palabras", T_("HablaPalabras"));
	obs_property_set_long_description(p, T_("HablaPalabras.Ayuda"));
	p = obs_properties_add_bool(g, "leer_atiende", T_("LeerAtiende"));
	obs_property_set_long_description(p, T_("LeerAtiende.Ayuda"));
	p = obs_properties_add_bool(g, "modo_voz", T_("ModoVoz"));
	obs_property_set_long_description(p, T_("ModoVoz.Ayuda"));
	if (rt) {
		char st[256];
		pthread_mutex_lock(&rt->voz_mtx);
		rt_voz_estado(rt->voz, st, sizeof(st));
		pthread_mutex_unlock(&rt->voz_mtx);
		if (st[0])
			obs_properties_add_text(g, "voz_estado", st, OBS_TEXT_INFO);
	}
	obs_properties_add_path(g, "modelo", T_("Modelo"), OBS_PATH_DIRECTORY, NULL, NULL);
	obs_properties_add_group(props, "g_voz", T_("Grupo.Voz"), OBS_GROUP_NORMAL, g);

	/* recordatorios */
	g = obs_properties_create();
	p = obs_properties_add_text(g, "recordatorios", T_("Recordatorios"), OBS_TEXT_MULTILINE);
	obs_property_set_long_description(p, T_("Recordatorios.Ayuda"));
	obs_properties_add_group(props, "g_rec", T_("Grupo.Recordatorios"), OBS_GROUP_NORMAL, g);
	return props;
}

static void *rt_create(obs_data_t *settings, obs_source_t *source)
{
	struct ritmotron *rt = bzalloc(sizeof(*rt));
	rt->source = source;
	pthread_mutex_init(&rt->mtx, NULL);
	pthread_mutex_init(&rt->voz_mtx, NULL);
	os_event_init(&rt->ev, OS_EVENT_TYPE_AUTO);
	rt_init(&rt->r);
	rt_update(rt, settings);
	rt->th_ok = pthread_create(&rt->th, NULL, vigia_hilo, rt) == 0;
	vivos_add(rt, true);
	return rt;
}

static void rt_destroy(void *data)
{
	struct ritmotron *rt = data;
	vivos_add(rt, false);
	rt->stop = true;
	os_event_signal(rt->ev);
	if (rt->th_ok)
		pthread_join(rt->th, NULL);
	for (int p = 0; p < RC_PLATFORM_COUNT; p++)
		rc_conn_stop(rt->conn[p]); /* no espera: tras esto ya no llama a on_conn */
	actualiza_voz(rt, false, false, "");
	pthread_mutex_lock(&rt->mtx);
	char *txt = NULL, *txt_en = NULL, *csv = NULL;
	if (rt->r.vigilando) {
		/* se quita el filtro o se cierra OBS en mitad de un directo */
		rt_terminar(&rt->r, now_s());
		txt = rt_resumen_txt(&rt->r, false);
		txt_en = rt_resumen_txt(&rt->r, true);
		csv = rt_resumen_csv(&rt->r);
	}
	pthread_mutex_unlock(&rt->mtx);
	if (txt) {
		guarda_resumen(rt, txt, txt_en, csv);
		free(txt);
		free(txt_en);
		free(csv);
	}
	rt_free(&rt->r);
	os_event_destroy(rt->ev);
	pthread_mutex_destroy(&rt->mtx);
	pthread_mutex_destroy(&rt->voz_mtx);
	bfree(rt->escenas_pausa);
	bfree(rt->voz_modelo);
	bfree(rt->mono);
	bfree(rt);
}

struct obs_source_info ritmotron_filter_info = {
	.id = "ritmotron_audio_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_AUDIO,
	.get_name = rt_get_name,
	.create = rt_create,
	.destroy = rt_destroy,
	.update = rt_update,
	.get_defaults = rt_defaults,
	.get_properties = rt_properties,
	.filter_audio = rt_filter_audio,
};

/* ---------- panel ---------- */

/* primer filtro vivo, con vivos_mtx cogido */
static struct ritmotron *primero(void)
{
	for (int i = 0; i < 16; i++)
		if (vivos[i])
			return vivos[i];
	return NULL;
}

static int cmp_pend(const void *a, const void *b)
{
	const struct rt_ui_pend *x = a, *y = b;
	bool px = x->prio != RT_P_NORMAL, py = y->prio != RT_P_NORMAL;
	if (px != py)
		return px ? -1 : 1;
	return y->espera_s - x->espera_s;
}

void ritmotron_ui_estado(struct rt_ui_estado *e)
{
	memset(e, 0, sizeof(*e));
	e->rec_falta_s = -1;
	double t = now_s();
	pthread_mutex_lock(&g_mtx);
	e->aviso_seq = g_aviso_seq;
	e->resumen_seq = g_resumen_seq;
	e->aviso_tipo = g_aviso_tipo;
	e->aviso_nivel = g_aviso_nivel;
	e->aviso_hace_s = g_aviso_seq ? (int)(t - g_aviso_t) : -1;
	snprintf(e->aviso, sizeof(e->aviso), "%s", g_aviso);
	pthread_mutex_unlock(&g_mtx);

	char f[256];
	e->pitido_estado = rt_pitido_comprobar(f, sizeof(f));
	snprintf(e->pitido_info, sizeof(e->pitido_info), "%s", f);
	e->pitido_monitor = rt_pitido_monitorizacion();
	rt_pitido_salida_info(e->salida_nombre, sizeof(e->salida_nombre), e->salida_error, sizeof(e->salida_error));
	snprintf(e->fuente_avisos, sizeof(e->fuente_avisos), "%s", obs_module_text("Fuente.Avisos"));

	pthread_mutex_lock(&vivos_mtx);
	for (int i = 0; i < 16; i++)
		if (vivos[i])
			e->filtros++;
	struct ritmotron *rt = primero();
	if (!rt) {
		pthread_mutex_unlock(&vivos_mtx);
		return;
	}
	obs_source_t *padre = obs_filter_get_parent(rt->source);
	if (padre) {
		snprintf(e->fuente, sizeof(e->fuente), "%s", obs_source_get_name(padre));
		e->micro_silenciado = obs_source_muted(padre);
	}
	pthread_mutex_lock(&rt->voz_mtx);
	if (rt->voz)
		rt_voz_estado(rt->voz, e->voz, sizeof(e->voz));
	pthread_mutex_unlock(&rt->voz_mtx);

	pthread_mutex_lock(&rt->mtx);
	const struct rt_ritmo *r = &rt->r;
	e->sonando = r->sonando;
	e->palabras = r->cfg.habla_palabras;
	e->palabras_listo = r->palabras_listo;
	e->leer_atiende = r->cfg.leer_atiende;
	e->pitido_forzar = rt->pitido_forzar;
	e->vigilando = r->vigilando;
	e->prueba = rt->prueba_manual;
	e->pausado = r->pausado;
	e->pausa_manual = rt->pausa_manual;
	e->escena_pausa = escena_en_pausa(rt);
	e->hablando = r->hablando;
	e->vigilar = rt->vigilar;
	e->avisar_silencio = r->cfg.avisar_silencio;
	e->avisar_chat = r->cfg.avisar_chat;
	e->pitido = rt->pitido;
	e->modo_voz = r->cfg.modo_voz;
	e->resumen_auto = rt->resumen_auto;
	e->silencio_max = (int)r->cfg.silencio_s;
	e->silencio_s = r->vigilando && !r->hablando && !r->pausado ? (int)(t - r->silencio_desde) : 0;
	if (e->silencio_s < 0)
		e->silencio_s = 0;
	e->nivel_db = (float)r->nivel_db;
	e->umbral_db = (float)r->umbral_actual;
	if (r->vigilando) {
		double dur = t - r->t_inicio;
		e->duracion_s = (int)dur;
		e->habla_pct = dur > 1 ? (int)(100.0 * r->habla_total / dur + 0.5) : 0;
		for (int i = 0; i < r->n_rec; i++) {
			const struct rt_recordatorio *rc = &r->rec[i];
			int falta = (int)((double)(rc->veces + 1) * rc->minutos * 60.0 - dur);
			if (falta < 0)
				falta = 0;
			if (e->rec_falta_s < 0 || falta < e->rec_falta_s) {
				e->rec_falta_s = falta;
				snprintf(e->rec_texto, sizeof(e->rec_texto), "%s", rc->texto);
			}
		}
	}
	for (int i = 0; i < 3; i++)
		e->avisos[i] = r->avisos[i];
	/* pendientes: todos a un bufer, se ordenan y se quedan los primeros */
	struct rt_ui_pend tmp[64];
	int nt = 0;
	for (size_t i = 0; i < r->n_msgs; i++) {
		const struct rt_msg *m = &r->msgs[i];
		if (m->atendido != RT_AT_NO)
			continue;
		e->pend_total++;
		if (m->prio != RT_P_NORMAL)
			e->pend_prio++;
		if (nt < 64) {
			struct rt_ui_pend *p = &tmp[nt++];
			snprintf(p->plat, sizeof(p->plat), "%s", m->plat);
			snprintf(p->user, sizeof(p->user), "%s", m->user);
			snprintf(p->texto, sizeof(p->texto), "%s", m->texto);
			p->prio = m->prio;
			p->espera_s = (int)(t - m->t);
			p->avisado = m->avisado;
		}
	}
	qsort(tmp, (size_t)nt, sizeof(tmp[0]), cmp_pend);
	e->n_pend = nt < RT_UI_PEND ? nt : RT_UI_PEND;
	memcpy(e->pend, tmp, sizeof(tmp[0]) * (size_t)e->n_pend);

	bool tc = rt->usar_totalchatron && ritmotron_totalchatron_presente();
	if (tc) {
		snprintf(e->chat, sizeof(e->chat), "TotalChatron");
	} else {
		struct dstr c = {0};
		for (int i = 0; i < RC_PLATFORM_COUNT; i++)
			if (rt->conn_canal[i][0])
				dstr_catf(&c, "%s%s %s: %s", c.len ? " · " : "", rc_platform_name((rc_platform_t)i),
					  rt->conn_canal[i], rt->chat_estado[i][0] ? rt->chat_estado[i] : "...");
		snprintf(e->chat, sizeof(e->chat), "%s", c.array ? c.array : "");
		dstr_free(&c);
	}
	pthread_mutex_unlock(&rt->mtx);
	pthread_mutex_unlock(&vivos_mtx);
}

static void para_todos(void (*f)(struct ritmotron *, void *), void *d)
{
	pthread_mutex_lock(&vivos_mtx);
	for (int i = 0; i < 16; i++)
		if (vivos[i])
			f(vivos[i], d);
	pthread_mutex_unlock(&vivos_mtx);
}

static void f_pausa(struct ritmotron *rt, void *d)
{
	pthread_mutex_lock(&rt->mtx);
	rt->pausa_manual = *(bool *)d;
	pthread_mutex_unlock(&rt->mtx);
	os_event_signal(rt->ev);
}

void ritmotron_ui_pausa(bool on)
{
	para_todos(f_pausa, &on);
	blog(LOG_INFO, "[Ritmotron] pausa manual %s", on ? "puesta" : "quitada");
}

bool ritmotron_ui_pausado(void)
{
	bool p = false;
	pthread_mutex_lock(&vivos_mtx);
	struct ritmotron *rt = primero();
	if (rt) {
		pthread_mutex_lock(&rt->mtx);
		p = rt->pausa_manual;
		pthread_mutex_unlock(&rt->mtx);
	}
	pthread_mutex_unlock(&vivos_mtx);
	return p;
}

static void f_prueba(struct ritmotron *rt, void *d)
{
	pthread_mutex_lock(&rt->mtx);
	rt->prueba_manual = *(bool *)d;
	pthread_mutex_unlock(&rt->mtx);
	os_event_signal(rt->ev);
}

void ritmotron_ui_prueba(bool on)
{
	para_todos(f_prueba, &on);
	if (on)
		rt_pitido_auto_probar_luego(); /* sin emitir: comprueba el pitido si hace falta */
}

struct atender_d {
	const char *user;
	int n;
};

static void f_atender(struct ritmotron *rt, void *d)
{
	struct atender_d *a = d;
	pthread_mutex_lock(&rt->mtx);
	a->n += rt_atender(&rt->r, now_s(), a->user);
	pthread_mutex_unlock(&rt->mtx);
}

int ritmotron_ui_atender(const char *user)
{
	struct atender_d a = {user && *user ? user : NULL, 0};
	para_todos(f_atender, &a);
	blog(LOG_INFO, "[Ritmotron] Atendido%s%s: %d mensaje(s)", a.user ? " " : "", a.user ? a.user : "", a.n);
	return a.n;
}

bool ritmotron_ui_resumen_actual(struct rt_ui_resumen *out)
{
	const char *loc = obs_get_locale();
	bool en = !(loc && strncmp(loc, "es", 2) == 0);
	bool hay = false;
	pthread_mutex_lock(&vivos_mtx);
	struct ritmotron *rt = primero();
	if (rt) {
		pthread_mutex_lock(&rt->mtx);
		const struct rt_ritmo *r = &rt->r;
		if (r->vigilando || r->min_n > 0) {
			hay = true;
			out->hay = true;
			out->en_curso = r->vigilando;
			out->silencio_aviso_s = (int)r->cfg.silencio_s;
			out->min_n = r->min_n < RT_UI_MIN ? r->min_n : RT_UI_MIN;
			for (int m = 0; m < out->min_n; m++) {
				out->habla[m] = r->min_habla[m];
				out->msgs[m] = r->min_msgs[m];
				out->avisos[m] = r->min_avisos[m];
			}
			char *txt = rt_resumen_txt(r, en);
			snprintf(out->texto, sizeof(out->texto), "%s", txt ? txt : "");
			free(txt);
		}
		pthread_mutex_unlock(&rt->mtx);
	}
	pthread_mutex_unlock(&vivos_mtx);
	return hay;
}

static void f_resumen_auto(struct ritmotron *rt, void *d)
{
	bool on = *(bool *)d;
	pthread_mutex_lock(&rt->mtx);
	rt->resumen_auto = on;
	pthread_mutex_unlock(&rt->mtx);
	obs_data_t *s = obs_source_get_settings(rt->source);
	obs_data_set_bool(s, "resumen_auto", on);
	obs_data_release(s);
}

void ritmotron_ui_set_resumen_auto(bool on)
{
	para_todos(f_resumen_auto, &on);
}

static void f_salida(struct ritmotron *rt, void *d)
{
	obs_data_t *s = obs_source_get_settings(rt->source);
	obs_data_set_string(s, "salida_avisos", (const char *)d);
	obs_data_release(s);
}

void ritmotron_ui_set_salida(const char *id)
{
	if (!id)
		id = "";
	para_todos(f_salida, (void *)id);
	if (rt_pitido_salida(id) && !rt_en_directo())
		rt_pitido_auto_probar_luego();
}

const char *ritmotron_ui_salida(void)
{
	static char id[256];
	id[0] = 0;
	pthread_mutex_lock(&vivos_mtx);
	struct ritmotron *rt = primero();
	if (rt) {
		obs_data_t *s = obs_source_get_settings(rt->source);
		snprintf(id, sizeof(id), "%s", obs_data_get_string(s, "salida_avisos"));
		obs_data_release(s);
	}
	pthread_mutex_unlock(&vivos_mtx);
	return id;
}

obs_source_t *ritmotron_ui_fuente(void)
{
	obs_source_t *src = NULL;
	pthread_mutex_lock(&vivos_mtx);
	struct ritmotron *rt = primero();
	if (rt)
		src = obs_source_get_ref(obs_filter_get_parent(rt->source));
	pthread_mutex_unlock(&vivos_mtx);
	return src;
}
