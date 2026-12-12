/*
 * Ritmotron by DarthPoti - modo voz: oye cuando dices el nombre de alguien
 * del chat (Vosk small, sin internet)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * libvosk se carga SOLO si hace falta (asi Ritmotron pesa poco en memoria si
 * no lo usas). Hay dos reconocedores sobre el mismo modelo:
 *  - nombres (modo voz): conoce los apodos de la gente con mensajes pendientes
 *    y ademas 3000 palabras normales del espanol: asi, para dar a alguien por
 *    nombrado, el modelo tiene que preferir su nombre frente a las palabras
 *    corrientes (el «contraste» que se midio en WelcomeTron).
 *  - libre (beta 2): todas las palabras del modelo. Sirve para saber si hablas
 *    de verdad (un tarareo, un «mmm» o un ruido no dan palabras) y si lees en
 *    voz alta los mensajes del chat. Con sonidos que no son habla el
 *    reconocedor puede gastar mucha CPU: si pasa del 40 % de un nucleo, se
 *    salta el audio un rato (nunca cuelga OBS: va en su propio hilo).
 */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dladdr */
#endif
#include <obs-module.h>
#include <media-io/audio-resampler.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/dstr.h>
#include <stdlib.h>
#include <string.h>
#include "voz.h"
#include "texto.h"
#include "atomico.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define REC_RATE 16000
#define COLA (REC_RATE * 4)
#define TROZO 1600 /* 100 ms */

/* ---------- libvosk cargada a mano ---------- */

typedef struct VoskModel VoskModel;
typedef struct VoskRecognizer VoskRecognizer;
static struct {
	bool intentado, ok;
	char error[256];
	void (*set_log_level)(int);
	VoskModel *(*model_new)(const char *);
	void (*model_free)(VoskModel *);
	int (*model_find_word)(VoskModel *, const char *);
	VoskRecognizer *(*rec_new_grm)(VoskModel *, float, const char *);
	VoskRecognizer *(*rec_new)(VoskModel *, float);
	const char *(*rec_partial)(VoskRecognizer *);
	void (*rec_set_words)(VoskRecognizer *, int);
	int (*rec_accept_s)(VoskRecognizer *, const short *, int);
	const char *(*rec_result)(VoskRecognizer *);
	const char *(*rec_final)(VoskRecognizer *);
	void (*rec_free)(VoskRecognizer *);
} V;
static pthread_mutex_t carga_mtx = PTHREAD_MUTEX_INITIALIZER;

#ifdef _WIN32
#define LIB_VOSK L"libvosk.dll"
#elif defined(__APPLE__)
#define LIB_VOSK "libvosk.dylib"
#else
#define LIB_VOSK "libvosk.so"
#endif

static bool cargar_libvosk(void)
{
	pthread_mutex_lock(&carga_mtx);
	if (V.intentado) {
		pthread_mutex_unlock(&carga_mtx);
		return V.ok;
	}
	V.intentado = true;
	void *h = NULL;
#ifdef _WIN32
	/* junto a ritmotron.dll; sus DLL de MinGW se buscan en esa carpeta */
	wchar_t ruta[MAX_PATH] = {0};
	HMODULE yo = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			   (LPCWSTR)(void *)cargar_libvosk, &yo);
	DWORD n = GetModuleFileNameW(yo, ruta, MAX_PATH);
	while (n && ruta[n - 1] != L'\\' && ruta[n - 1] != L'/')
		n--;
	if (n + wcslen(LIB_VOSK) + 1 < MAX_PATH) {
		wcscpy(ruta + n, LIB_VOSK);
		h = (void *)LoadLibraryExW(ruta, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	}
#define SIM(nombre) ((void *)GetProcAddress((HMODULE)h, nombre))
#else
	Dl_info info;
	char ruta[4096] = LIB_VOSK;
	if (dladdr((void *)cargar_libvosk, &info) && info.dli_fname) {
		snprintf(ruta, sizeof(ruta), "%s", info.dli_fname);
		char *barra = strrchr(ruta, '/');
		if (barra)
			snprintf(barra + 1, sizeof(ruta) - (size_t)(barra + 1 - ruta), "%s", LIB_VOSK);
	}
	h = dlopen(ruta, RTLD_NOW | RTLD_LOCAL);
#define SIM(nombre) dlsym(h, nombre)
#endif
	if (!h) {
		snprintf(V.error, sizeof(V.error), "no se encuentra %s junto al plugin", "libvosk");
		pthread_mutex_unlock(&carga_mtx);
		return false;
	}
	*(void **)&V.set_log_level = SIM("vosk_set_log_level");
	*(void **)&V.model_new = SIM("vosk_model_new");
	*(void **)&V.model_free = SIM("vosk_model_free");
	*(void **)&V.model_find_word = SIM("vosk_model_find_word");
	*(void **)&V.rec_new_grm = SIM("vosk_recognizer_new_grm");
	*(void **)&V.rec_new = SIM("vosk_recognizer_new");
	*(void **)&V.rec_partial = SIM("vosk_recognizer_partial_result");
	*(void **)&V.rec_set_words = SIM("vosk_recognizer_set_words");
	*(void **)&V.rec_accept_s = SIM("vosk_recognizer_accept_waveform_s");
	*(void **)&V.rec_result = SIM("vosk_recognizer_result");
	*(void **)&V.rec_final = SIM("vosk_recognizer_final_result");
	*(void **)&V.rec_free = SIM("vosk_recognizer_free");
#undef SIM
	V.ok = V.set_log_level && V.model_new && V.model_free && V.model_find_word && V.rec_new_grm && V.rec_new &&
	       V.rec_partial &&
	       V.rec_set_words && V.rec_accept_s && V.rec_result && V.rec_final && V.rec_free;
	if (!V.ok)
		snprintf(V.error, sizeof(V.error), "libvosk no tiene las funciones esperadas");
	else
		V.set_log_level(-1);
	/* la biblioteca se queda cargada hasta cerrar OBS (como el modulo) */
	pthread_mutex_unlock(&carga_mtx);
	return V.ok;
}

/* ---------- reconocedor ---------- */

struct rt_voz {
	char *modelo_dir;
	rt_voz_apodos_fn apodos;
	rt_voz_oido_fn oido;
	rt_voz_marcar_fn marcar;
	rt_voz_frase_fn frase;
	void *ctx;
	volatile long quiero_nombres, quiero_libre;
	volatile long libre_listo;

	pthread_t th;
	bool th_ok;
	volatile bool stop;
	os_event_t *ev;

	/* audio (lo llena el hilo de audio de OBS) */
	pthread_mutex_t q_mtx;
	int16_t *cola;
	size_t q_ini, q_n;
	audio_resampler_t *rs;
	uint32_t rs_rate;
	double q_t_ult; /* cuando llego la ultima muestra de la cola */

	/* solo el hilo de voz */
	VoskModel *modelo;
	VoskRecognizer *rec; /* nombres */
	VoskRecognizer *libre;
	uint64_t libre_n;   /* muestras dadas al libre */
	double libre_t0;    /* momento de su muestra 0 */
	double parcial_t;   /* ultima vez que se pidio el parcial */
	char parcial[512];
	uint64_t cpu_ns, cpu_audio; /* CPU del libre en la ventana y audio de la ventana (muestras) */
	double salta_hasta; /* va sobrado de CPU: no se le da audio hasta aqui */
	bool aviso_cpu;
	unsigned version;
	double ultima;
	char *vocab;

	pthread_mutex_t est_mtx; /* estado, cargando, huerfano */
	char estado[256];
	bool cargando; /* dentro de vosk_model_new (no se puede cortar) */
	bool huerfano; /* el filtro ya no esta: el hilo se libera solo al acabar */
	pthread_mutex_t cb_mtx; /* llamadas al filtro: nunca despues de parar */
};

static void pon_estado(struct rt_voz *v, const char *txt)
{
	pthread_mutex_lock(&v->est_mtx);
	snprintf(v->estado, sizeof(v->estado), "%s", txt);
	pthread_mutex_unlock(&v->est_mtx);
}

void rt_voz_estado(struct rt_voz *v, char *out, size_t n)
{
	if (!v) {
		snprintf(out, n, "%s", "");
		return;
	}
	pthread_mutex_lock(&v->est_mtx);
	snprintf(out, n, "%s", v->estado);
	pthread_mutex_unlock(&v->est_mtx);
}

static double ahora(void)
{
	return (double)os_gettime_ns() / 1e9;
}

static bool conoce(void *modelo, const char *w)
{
	return modelo && w && *w && V.model_find_word((VoskModel *)modelo, w) >= 0;
}

/* fon: ",clave,clave," de sonido de los apodos. Las palabras normales que
 * suenan igual que un apodo («tony» si el apodo es «toni») se quitan: si no,
 * el reconocedor reparte la confianza entre las dos y ninguna llega al minimo */
static void anade(struct dstr *g, struct dstr *vistos, VoskModel *m, const char *lista, const char *fon)
{
	const char *p = lista ? lista : "";
	while (*p) {
		size_t n = strcspn(p, ",\n\r ");
		if (n && n < 60) {
			char w[64], low[128];
			snprintf(w, sizeof(w), "%.*s", (int)n, p);
			rt_minusculas(w, low, sizeof(low));
			char key[132];
			snprintf(key, sizeof(key), ",%s,", low);
			bool igual = false;
			if (fon) {
				char f[64], fk[70];
				rt_fonetica(low, f, sizeof(f));
				snprintf(fk, sizeof(fk), ",%s,", f);
				igual = f[0] && strstr(fon, fk) != NULL;
			}
			if (!igual && !strchr(low, '"') && !strchr(low, '\\') && !strstr(vistos->array, key) &&
			    V.model_find_word(m, low) >= 0) {
				dstr_catf(g, "%s\"%s\"", g->len > 1 ? ", " : "", low);
				dstr_catf(vistos, "%s,", low);
			}
		}
		p += n;
		while (*p == ',' || *p == '\n' || *p == '\r' || *p == ' ')
			p++;
	}
}

static void rehacer(struct rt_voz *v)
{
	unsigned version = 0;
	char *ap = NULL;
	pthread_mutex_lock(&v->cb_mtx);
	if (!v->stop)
		ap = v->apodos(v->ctx, &version, false);
	pthread_mutex_unlock(&v->cb_mtx);
	v->version = version;
	v->ultima = ahora();
	struct dstr g = {0}, vistos = {0};
	dstr_copy(&g, "[");
	dstr_copy(&vistos, ",");
	struct dstr fon = {0};
	dstr_copy(&fon, ",");
	for (const char *p = ap ? ap : ""; *p;) {
		size_t n = strcspn(p, ",");
		char w[64], f[64];
		snprintf(w, sizeof(w), "%.*s", (int)(n < 63 ? n : 63), p);
		rt_fonetica(w, f, sizeof(f));
		if (f[0])
			dstr_catf(&fon, "%s,", f);
		p += n;
		if (*p == ',')
			p++;
	}
	anade(&g, &vistos, v->modelo, ap, NULL);
	anade(&g, &vistos, v->modelo, v->vocab, fon.array);
	dstr_free(&fon);
	dstr_cat(&g, ", \"[unk]\"]");
	if (v->rec)
		V.rec_free(v->rec);
	v->rec = V.rec_new_grm(v->modelo, (float)REC_RATE, g.array);
	if (v->rec)
		V.rec_set_words(v->rec, 1);
	/* a quien se puede nombrar (su apodo existe en el modelo) */
	pthread_mutex_lock(&v->cb_mtx);
	if (!v->stop)
		v->marcar(v->ctx, conoce, v->modelo);
	pthread_mutex_unlock(&v->cb_mtx);
	if (getenv("RITMOTRON_DEBUG") && ap && *ap) {
		struct dstr si = {0}, no = {0};
		for (const char *p = ap; *p;) {
			size_t n = strcspn(p, ",");
			char w[64];
			snprintf(w, sizeof(w), "%.*s", (int)(n < 63 ? n : 63), p);
			dstr_catf(conoce(v->modelo, w) ? &si : &no, "%s ", w);
			p += n;
			if (*p == ',')
				p++;
		}
		blog(LOG_INFO, "[Ritmotron] voz: apodos que conoce el modelo: %s· que no: %s", si.array ? si.array : "-",
		     no.array ? no.array : "-");
		dstr_free(&si);
		dstr_free(&no);
	}
	free(ap);
	dstr_free(&g);
	dstr_free(&vistos);
}

/* {"result":[{"conf","start","end","word"}...],"text":"..."} */
static void resultado(struct rt_voz *v, const char *json)
{
	obs_data_t *d = obs_data_create_from_json(json);
	if (!d)
		return;
	const char *txt = obs_data_get_string(d, "text");
	if (txt && *txt && getenv("RITMOTRON_DEBUG"))
		blog(LOG_INFO, "[Ritmotron] oído: %s", txt);
	obs_data_array_t *res = obs_data_get_array(d, "result");
	size_t n = res ? obs_data_array_count(res) : 0;
	for (size_t i = 0; i < n; i++) {
		obs_data_t *it = obs_data_array_item(res, i);
		const char *w = obs_data_get_string(it, "word");
		double conf = obs_data_get_double(it, "conf");
		if (getenv("RITMOTRON_DEBUG"))
			blog(LOG_INFO, "[Ritmotron] palabra: %s (%.2f)", w, conf);
		if (w && *w && strcmp(w, "[unk]") != 0 && conf >= 0.6)
		{
			pthread_mutex_lock(&v->cb_mtx);
			if (!v->stop)
				v->oido(v->ctx, w, conf);
			pthread_mutex_unlock(&v->cb_mtx);
		}
		obs_data_release(it);
	}
	obs_data_array_release(res);
	obs_data_release(d);
}

static void manda_frase(struct rt_voz *v, const struct rt_voz_pal *p, int n, bool parcial)
{
	if (n <= 0)
		return;
	pthread_mutex_lock(&v->cb_mtx);
	if (!v->stop && v->frase)
		v->frase(v->ctx, p, n, parcial);
	pthread_mutex_unlock(&v->cb_mtx);
}

#define FRASE_MAX 48

/* resultado final del reconocedor libre: palabras con tiempos */
static void resultado_libre(struct rt_voz *v, const char *json)
{
	obs_data_t *d = obs_data_create_from_json(json);
	if (!d)
		return;
	const char *txt = obs_data_get_string(d, "text");
	if (txt && *txt && getenv("RITMOTRON_DEBUG"))
		blog(LOG_INFO, "[Ritmotron] oído (libre): %s", txt);
	obs_data_array_t *res = obs_data_get_array(d, "result");
	size_t n = res ? obs_data_array_count(res) : 0;
	struct rt_voz_pal p[FRASE_MAX];
	int k = 0;
	for (size_t i = 0; i < n; i++) {
		obs_data_t *it = obs_data_array_item(res, i);
		const char *w = obs_data_get_string(it, "word");
		if (w && *w) {
			snprintf(p[k].w, sizeof(p[k].w), "%s", w);
			p[k].conf = obs_data_get_double(it, "conf");
			p[k].t = v->libre_t0 + obs_data_get_double(it, "end");
			if (++k == FRASE_MAX) {
				manda_frase(v, p, k, false);
				k = 0;
			}
		}
		obs_data_release(it);
	}
	manda_frase(v, p, k, false);
	obs_data_array_release(res);
	obs_data_release(d);
	v->parcial[0] = 0;
}

/* frase sin acabar: {"partial":"hola a todos"} */
static void parcial_libre(struct rt_voz *v, double t)
{
	obs_data_t *d = obs_data_create_from_json(V.rec_partial(v->libre));
	if (!d)
		return;
	const char *txt = obs_data_get_string(d, "partial");
	if (txt && *txt && strcmp(txt, v->parcial) != 0) {
		snprintf(v->parcial, sizeof(v->parcial), "%s", txt);
		struct rt_voz_pal p[FRASE_MAX];
		int k = 0;
		for (const char *c = txt; *c && k < FRASE_MAX;) {
			size_t l = strcspn(c, " ");
			if (l) {
				snprintf(p[k].w, sizeof(p[k].w), "%.*s", (int)(l < 31 ? l : 31), c);
				p[k].conf = 1.0;
				p[k].t = t;
				k++;
			}
			c += l;
			while (*c == ' ')
				c++;
		}
		manda_frase(v, p, k, true);
	}
	obs_data_release(d);
}

/* crea o quita los reconocedores segun lo que se quiera ahora */
static void ajusta_reconocedores(struct rt_voz *v)
{
	bool libre = rt_atomico_leer(&v->quiero_libre) != 0;
	bool nombres = rt_atomico_leer(&v->quiero_nombres) != 0;
	if (libre && !v->libre) {
		v->libre = V.rec_new(v->modelo, (float)REC_RATE);
		if (v->libre)
			V.rec_set_words(v->libre, 1);
		v->libre_n = 0;
		v->parcial[0] = 0;
		blog(LOG_INFO, "[Ritmotron] reconocedor de palabras %s", v->libre ? "listo" : "NO disponible");
	} else if (!libre && v->libre) {
		V.rec_free(v->libre);
		v->libre = NULL;
	}
	(void)rt_atomico_poner(&v->libre_listo, v->libre ? 1 : 0);
	if (nombres && !v->rec) {
		rehacer(v);
	} else if (!nombres && v->rec) {
		V.rec_free(v->rec);
		v->rec = NULL;
	}
}

static void liberar(struct rt_voz *v)
{
	if (v->libre)
		V.rec_free(v->libre);
	if (v->rec)
		V.rec_free(v->rec);
	if (v->modelo)
		V.model_free(v->modelo);
	bfree(v->vocab);
	if (v->rs)
		audio_resampler_destroy(v->rs);
	os_event_destroy(v->ev);
	pthread_mutex_destroy(&v->q_mtx);
	pthread_mutex_destroy(&v->est_mtx);
	pthread_mutex_destroy(&v->cb_mtx);
	bfree(v->cola);
	bfree(v->modelo_dir);
	bfree(v);
}

static void *voz_hilo(void *d)
{
	struct rt_voz *v = d;
	os_set_thread_name("ritmotron-voz");
	if (!cargar_libvosk()) {
		char e[300];
		snprintf(e, sizeof(e), "Modo voz no disponible: %s", V.error);
		pon_estado(v, e);
		blog(LOG_WARNING, "[Ritmotron] %s", e);
		goto fin;
	}
	pon_estado(v, "Cargando el modelo de voz...");
	pthread_mutex_lock(&v->est_mtx);
	v->cargando = true;
	pthread_mutex_unlock(&v->est_mtx);
	v->modelo = V.model_new(v->modelo_dir);
	pthread_mutex_lock(&v->est_mtx);
	v->cargando = false;
	pthread_mutex_unlock(&v->est_mtx);
	if (v->stop)
		goto fin;
	if (!v->modelo) {
		pon_estado(v, "Modo voz: no se pudo cargar el modelo de voz");
		blog(LOG_ERROR, "[Ritmotron] no se pudo cargar el modelo de voz en '%s'", v->modelo_dir);
		goto fin;
	}
	char *vf = obs_module_file("vocabulario-es.txt");
	v->vocab = vf ? os_quick_read_utf8_file(vf) : NULL;
	bfree(vf);
	blog(LOG_INFO, "[Ritmotron] modelo de voz listo (%s)", v->modelo_dir);
	pon_estado(v, "Modelo de voz listo");
	ajusta_reconocedores(v);
	int16_t trozo[TROZO];
	while (!v->stop) {
		os_event_timedwait(v->ev, 100);
		if (v->stop)
			break;
		ajusta_reconocedores(v);
		bool final = false;
		for (;;) {
			pthread_mutex_lock(&v->q_mtx);
			size_t k = v->q_n < TROZO ? v->q_n : TROZO;
			for (size_t i = 0; i < k; i++)
				trozo[i] = v->cola[(v->q_ini + i) % COLA];
			v->q_ini = (v->q_ini + k) % COLA;
			v->q_n -= k;
			/* momento de la ultima muestra de este trozo */
			double t_fin = v->q_t_ult - (double)v->q_n / REC_RATE;
			pthread_mutex_unlock(&v->q_mtx);
			if (!k || v->stop)
				break;
			if (v->rec && V.rec_accept_s(v->rec, trozo, (int)k) == 1) {
				resultado(v, V.rec_result(v->rec));
				final = true;
			}
			if (v->libre && t_fin >= v->salta_hasta) {
				v->libre_n += k;
				v->libre_t0 = t_fin - (double)v->libre_n / REC_RATE;
				uint64_t c0 = os_gettime_ns();
				int r = V.rec_accept_s(v->libre, trozo, (int)k);
				v->cpu_ns += os_gettime_ns() - c0;
				v->cpu_audio += k;
				if (r == 1)
					resultado_libre(v, V.rec_result(v->libre));
				else if (t_fin - v->parcial_t >= 0.3) {
					v->parcial_t = t_fin;
					parcial_libre(v, t_fin);
				}
				/* ventana de 5 s: si gasta mas del 40 % de un nucleo, descansa 15 s */
				if (v->cpu_audio >= REC_RATE * 5) {
					double uso = (double)v->cpu_ns / 1e9 / ((double)v->cpu_audio / REC_RATE);
					if (uso > 0.4) {
						v->salta_hasta = t_fin + 15.0;
						resultado_libre(v, V.rec_final(v->libre));
						if (!v->aviso_cpu)
							blog(LOG_INFO,
							     "[Ritmotron] el reconocedor de palabras va cargado (%.0f %% de CPU con "
							     "sonidos que no son habla): descansa 15 s",
							     uso * 100.0);
						v->aviso_cpu = true;
					}
					v->cpu_ns = 0;
					v->cpu_audio = 0;
				}
			}
		}
		/* gente nueva con mensajes: se rehace en una pausa, como mucho cada 2 s */
		if (!v->rec)
			continue;
		unsigned ver = 0;
		pthread_mutex_lock(&v->cb_mtx);
		if (!v->stop)
			free(v->apodos(v->ctx, &ver, true));
		pthread_mutex_unlock(&v->cb_mtx);
		if (v->stop)
			break;
		pthread_mutex_lock(&v->q_mtx);
		bool vacia = v->q_n == 0;
		pthread_mutex_unlock(&v->q_mtx);
		if (ver != v->version && ahora() - v->ultima >= 2.0 && (final || vacia)) {
			if (!final)
				resultado(v, V.rec_final(v->rec));
			rehacer(v);
		}
	}
	(void)rt_atomico_poner(&v->libre_listo, 0);
	if (v->libre)
		V.rec_free(v->libre);
	v->libre = NULL;
	if (v->rec)
		V.rec_free(v->rec);
	v->rec = NULL;
	if (v->modelo)
		V.model_free(v->modelo);
	v->modelo = NULL;
	bfree(v->vocab);
	v->vocab = NULL;
fin:
	pthread_mutex_lock(&v->est_mtx);
	bool huerfano = v->huerfano;
	pthread_mutex_unlock(&v->est_mtx);
	if (huerfano)
		liberar(v);
	return NULL;
}

void rt_voz_config(struct rt_voz *v, bool nombres, bool libre)
{
	if (!v)
		return;
	(void)rt_atomico_poner(&v->quiero_nombres, nombres ? 1 : 0);
	(void)rt_atomico_poner(&v->quiero_libre, libre ? 1 : 0);
	os_event_signal(v->ev);
}

bool rt_voz_libre_listo(struct rt_voz *v)
{
	return v && rt_atomico_leer(&v->libre_listo) != 0;
}

struct rt_voz *rt_voz_crear(const char *modelo_dir, rt_voz_apodos_fn apodos, rt_voz_oido_fn oido,
			    rt_voz_marcar_fn marcar, rt_voz_frase_fn frase, void *ctx)
{
	struct rt_voz *v = bzalloc(sizeof(*v));
	v->modelo_dir = bstrdup(modelo_dir ? modelo_dir : "");
	v->apodos = apodos;
	v->oido = oido;
	v->marcar = marcar;
	v->frase = frase;
	v->ctx = ctx;
	v->cola = bzalloc(sizeof(int16_t) * COLA);
	pthread_mutex_init(&v->q_mtx, NULL);
	pthread_mutex_init(&v->est_mtx, NULL);
	pthread_mutex_init(&v->cb_mtx, NULL);
	os_event_init(&v->ev, OS_EVENT_TYPE_AUTO);
	snprintf(v->estado, sizeof(v->estado), "%s", "Modo voz: arrancando...");
	v->th_ok = pthread_create(&v->th, NULL, voz_hilo, v) == 0;
	return v;
}

void rt_voz_destruir(struct rt_voz *v)
{
	if (!v)
		return;
	/* desde aqui el hilo ya no llama al filtro */
	pthread_mutex_lock(&v->cb_mtx);
	v->stop = true;
	pthread_mutex_unlock(&v->cb_mtx);
	os_event_signal(v->ev);
	if (!v->th_ok) {
		liberar(v);
		return;
	}
	/* cargando el modelo (1-2 s, no se puede cortar): no se espera, para no
	 * bloquear OBS; el hilo se libera solo cuando acabe */
	pthread_mutex_lock(&v->est_mtx);
	bool cargando = v->cargando;
	if (cargando)
		v->huerfano = true;
	pthread_mutex_unlock(&v->est_mtx);
	if (cargando) {
		pthread_detach(v->th);
		return;
	}
	pthread_join(v->th, NULL);
	liberar(v);
}

void rt_voz_audio(struct rt_voz *v, const float *mono, uint32_t frames, uint32_t rate)
{
	if (!v || !frames)
		return;
	if (!v->rs || v->rs_rate != rate) {
		if (v->rs)
			audio_resampler_destroy(v->rs);
		struct resample_info src = {rate, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_MONO};
		struct resample_info dst = {REC_RATE, AUDIO_FORMAT_16BIT, SPEAKERS_MONO};
		v->rs = audio_resampler_create(&dst, &src);
		v->rs_rate = rate;
		if (!v->rs)
			return;
	}
	uint8_t *out[MAX_AV_PLANES] = {0};
	uint32_t n = 0;
	uint64_t ts = 0;
	const uint8_t *in[MAX_AV_PLANES] = {(const uint8_t *)mono};
	if (!audio_resampler_resample(v->rs, out, &n, &ts, in, frames))
		return;
	const int16_t *s = (const int16_t *)out[0];
	pthread_mutex_lock(&v->q_mtx);
	if (v->q_n + n > COLA)
		v->q_n = 0; /* va con retraso: se tira lo viejo */
	for (uint32_t i = 0; i < n; i++) {
		v->cola[(v->q_ini + v->q_n) % COLA] = s[i];
		v->q_n++;
	}
	v->q_t_ult = ahora();
	pthread_mutex_unlock(&v->q_mtx);
	os_event_signal(v->ev);
}
