/* Ritmotron by DarthPoti - prueba con libobs real (Linux, sin interfaz)
 *
 * Pone el filtro en un «micro» falso que reproduce frases de voz (Piper) en
 * una linea de tiempo, manda chat falso por la señal de TotalChatron y
 * comprueba los avisos: silencios, chat sin atender, recordatorio, modo voz,
 * resumen al acabar y que el pitido NUNCA entra en la mezcla de salida.
 *
 * uso: harness modulo.so carpeta_data carpeta_frases modo
 *   modo normal : linea de tiempo completa (≈105 s)
 *   modo fuga   : una captura de «audio del escritorio» oye el dispositivo de
 *                 monitorizacion -> el pitido no debe sonar (necesita
 *                 RT_PULSE_PLUGIN con linux-pulseaudio.so y PulseAudio)
 *   modo duda   : monitorizacion «predeterminada» frente a una captura
 *                 concreta: no suena hasta probar; la prueba lo detecta
 *   modo seguro : monitorizacion a otro dispositivo: suena (prueba OK)
 *   modo tarareo: la carpeta de frases trae tarareos y ruidos (sin palabras):
 *                 con el modelo de voz, el aviso de silencio salta igual
 * Variables: RT_MONITOR (dispositivo de monitorizacion, p. ej. «cascos»),
 *   RT_MODELO (modelo de voz: hablar = palabras y leer mensajes),
 *   RT_MODO_VOZ (ademas, decir el nombre atiende)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <obs.h>
#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/dstr.h>
#include <media-io/audio-io.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include "wav.h"

#define RATE 48000
#define NFRASES 6

static float *frase[NFRASES];
static size_t frase_n[NFRASES];
static double frase_t[NFRASES] = {1.0, 32.0, 38.0, 46.0, 56.0, 62.0}; /* segundos desde el inicio */

static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static double t0 = 0;
static int avisos[3], pitidos = 0, nombrados = 0, no_suena = 0, resumen = 0, prueba_fuga = 0, prueba_ok = 0,
	   leidos = 0, palabras_listo = 0;
static double t_aviso[3][16];
static struct dstr nombres_oidos = {0}, textos = {0};
static double mezcla_e = 0, mezcla_n = 0;

static double ahora(void)
{
	return (double)os_gettime_ns() / 1e9 - t0;
}

static void log_handler(int lvl, const char *fmt, va_list args, void *p)
{
	char buf[8192];
	(void)p;
	vsnprintf(buf, sizeof(buf), fmt, args);
	if (!strstr(buf, "Ritmotron") && !strstr(buf, "pulse"))
		return;
	double t = ahora();
	pthread_mutex_lock(&mtx);
	static const char *tipos[3] = {"AVISO (silencio", "AVISO (chat", "AVISO (recordatorio"};
	for (int i = 0; i < 3; i++)
		if (strstr(buf, tipos[i])) {
			if (avisos[i] < 16)
				t_aviso[i][avisos[i]] = t;
			avisos[i]++;
			dstr_catf(&textos, "%s\n", buf);
		}
	if (strstr(buf, "AVISO (") && strstr(buf, ", pitido)"))
		pitidos++;
	if (strstr(buf, "has nombrado a")) {
		nombrados++;
		const char *a = strstr(buf, "«");
		if (a)
			dstr_catf(&nombres_oidos, "%.*s ", (int)strcspn(a + 2, "\xc2"), a + 2);
	}
	if (strstr(buf, "has leído en voz alta"))
		leidos++;
	if (strstr(buf, "hablar = palabras de verdad"))
		palabras_listo++;
	if (strstr(buf, "pitido no:"))
		no_suena++;
	if (strstr(buf, "RESUMEN DEL DIRECTO guardado"))
		resumen++;
	if (strstr(buf, "PRUEBA DEL PITIDO: se oiría"))
		prueba_fuga++;
	if (strstr(buf, "PRUEBA DEL PITIDO: suena solo"))
		prueba_ok++;
	pthread_mutex_unlock(&mtx);
	(void)lvl;
	printf("[%6.1f] %s\n", t, buf);
	fflush(stdout);
}

/* ---------- micro falso ---------- */

struct mic {
	obs_source_t *src;
	pthread_t th;
	volatile bool stop;
};
static const char *mic_name(void *u)
{
	(void)u;
	return "micro";
}
static void *mic_thread(void *d)
{
	struct mic *m = d;
	float buf[480];
	uint64_t ts = os_gettime_ns();
	unsigned semilla = 1;
	while (!m->stop) {
		double t = ahora();
		for (int i = 0; i < 480; i++) {
			double ti = t + (double)i / RATE;
			semilla = semilla * 1103515245u + 12345u;
			float v = (((semilla >> 16) & 0x7fff) / 32768.0f - 0.5f) * 0.002f; /* ruido de fondo ~ -60 dB */
			for (int f = 0; f < NFRASES; f++) {
				if (!frase[f] || ti < frase_t[f])
					continue;
				size_t k = (size_t)((ti - frase_t[f]) * RATE);
				if (k < frase_n[f])
					v += frase[f][k];
			}
			buf[i] = v;
		}
		struct obs_source_audio a = {0};
		a.data[0] = (uint8_t *)buf;
		a.frames = 480;
		a.speakers = SPEAKERS_MONO;
		a.format = AUDIO_FORMAT_FLOAT;
		a.samples_per_sec = RATE;
		a.timestamp = ts;
		obs_source_output_audio(m->src, &a);
		ts += 10000000;
		os_sleepto_ns(ts);
	}
	return NULL;
}
static void *mic_create(obs_data_t *s, obs_source_t *src)
{
	(void)s;
	struct mic *m = bzalloc(sizeof(*m));
	m->src = src;
	pthread_create(&m->th, NULL, mic_thread, m);
	return m;
}
static void mic_destroy(void *d)
{
	struct mic *m = d;
	m->stop = true;
	pthread_join(m->th, NULL);
	bfree(m);
}
static struct obs_source_info mic_info = {
	.id = "prueba_micro", .type = OBS_SOURCE_TYPE_INPUT, .output_flags = OBS_SOURCE_AUDIO,
	.get_name = mic_name, .create = mic_create, .destroy = mic_destroy,
};

/* la mezcla que se emitiria/grabaria: aqui no debe haber nada (el micro no
 * va a ninguna pista y el pitido es solo de monitorizacion) */
static void mezcla_cb(void *p, size_t mix, struct audio_data *d)
{
	(void)p;
	(void)mix;
	for (int c = 0; c < 2; c++) {
		const float *f = (const float *)d->data[c];
		if (!f)
			continue;
		for (uint32_t i = 0; i < d->frames; i++)
			mezcla_e += (double)f[i] * f[i];
		mezcla_n += d->frames;
	}
}

static void chat(const char *plat, const char *user, const char *text, int kind)
{
	struct calldata cd;
	calldata_init(&cd);
	calldata_set_string(&cd, "platform", plat);
	calldata_set_string(&cd, "channel", "prueba");
	calldata_set_string(&cd, "user", user);
	calldata_set_string(&cd, "user_id", "1");
	calldata_set_string(&cd, "text", text);
	calldata_set_int(&cd, "kind", kind);
	calldata_set_int(&cd, "flags", 0);
	signal_handler_signal(obs_get_signal_handler(), "totalchatron_message", &cd);
	calldata_free(&cd);
	printf("[%6.1f] chat (%s) %s: %s\n", ahora(), plat, user, text);
}

static void espera_hasta(double t)
{
	while (ahora() < t)
		os_sleep_ms(20);
}

static bool pulsar(obs_source_t *filt, const char *boton)
{
	obs_properties_t *props = obs_source_properties(filt);
	obs_property_t *p = obs_properties_get(props, boton);
	bool ok = p && obs_property_button_clicked(p, filt);
	(void)ok;
	obs_properties_destroy(props);
	return p != NULL;
}

static char *estado_pitido(obs_source_t *filt)
{
	obs_properties_t *props = obs_source_properties(filt);
	obs_property_t *p = obs_properties_get(props, "pitido_estado");
	char *s = bstrdup(p ? obs_property_description(p) : "?");
	obs_properties_destroy(props);
	return s;
}

int main(int argc, char **argv)
{
	if (argc < 5) {
		fprintf(stderr, "uso: harness modulo.so carpeta_data carpeta_frases normal|fuga|duda|seguro\n");
		return 2;
	}
	const char *modo = argv[4];
	base_set_log_handler(log_handler, NULL);
	for (int i = 0; i < NFRASES; i++) {
		char ruta[1024];
		int ch = 0;
		snprintf(ruta, sizeof(ruta), "%s/%02d.wav", argv[3], i);
		if (!wav_load(ruta, RATE, &frase[i], &frase_n[i], &ch) || ch != 1) {
			printf("falta la frase %s\n", ruta);
			return 1;
		}
		for (size_t k = 0; k < frase_n[i]; k++)
			frase[i][k] *= 0.7f; /* voz a unos -20 dBFS */
	}
	setenv("RITMOTRON_TOTALCHATRON", "1", 1); /* como si TotalChatron estuviera instalado */
	if (!obs_startup("es-ES", getenv("RT_CONFIG"), NULL)) {
		printf("obs_startup fallo\n");
		return 1;
	}
	struct obs_audio_info ai = {RATE, SPEAKERS_STEREO};
	if (!obs_reset_audio(&ai)) {
		printf("obs_reset_audio fallo\n");
		return 1;
	}
	obs_register_source(&mic_info);
	signal_handler_add(obs_get_signal_handler(), "void totalchatron_message(string platform, string channel, "
						     "string user, string user_id, string text, int kind, int flags)");
	const char *monitor = getenv("RT_MONITOR");
	if (monitor)
		obs_set_audio_monitoring_device(monitor, monitor);

	if (getenv("RT_PULSE_PLUGIN")) {
		obs_module_t *pm = NULL;
		if (obs_open_module(&pm, getenv("RT_PULSE_PLUGIN"), getenv("RT_PULSE_DATA")) == MODULE_SUCCESS)
			obs_init_module(pm);
	}
	obs_module_t *mod = NULL;
	int r = obs_open_module(&mod, argv[1], argv[2]);
	if (r != MODULE_SUCCESS || !obs_init_module(mod)) {
		printf("no se pudo cargar el modulo (%d)\n", r);
		return 1;
	}
	obs_post_load_modules();
	struct audio_convert_info conv = {RATE, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_STEREO};
	audio_output_connect(obs_get_audio(), 0, &conv, mezcla_cb, NULL);

	/* captura de «audio del escritorio» (modos fuga/duda/seguro) */
	obs_source_t *escritorio = NULL;
	if (strcmp(modo, "normal") != 0 && strcmp(modo, "tarareo") != 0) {
		obs_data_t *ds = obs_data_create();
		obs_data_set_string(ds, "device_id", getenv("RT_CAPTURA") ? getenv("RT_CAPTURA") : "cascos.monitor");
		escritorio = obs_source_create("pulse_output_capture", "Audio del escritorio", ds, NULL);
		obs_data_release(ds);
		if (!escritorio) {
			printf("no hay pulse_output_capture (RT_PULSE_PLUGIN)\n");
			return 1;
		}
		obs_source_set_audio_mixers(escritorio, 0); /* que no ensucie la mezcla de la prueba */
		obs_set_output_source(1, escritorio);
		os_sleep_ms(800);
	}

	t0 = (double)os_gettime_ns() / 1e9;
	obs_source_t *mic = obs_source_create("prueba_micro", "Mic/Aux", NULL, NULL);
	obs_source_set_audio_mixers(mic, 0);
	obs_set_output_source(0, mic);
	obs_data_t *fs = obs_data_create();
	obs_data_set_int(fs, "vigilar", 2); /* siempre */
	obs_data_set_int(fs, "silencio_s", 20);
	obs_data_set_int(fs, "repetir_s", 15);
	obs_data_set_int(fs, "chat_espera_s", 12);
	obs_data_set_int(fs, "chat_prio_espera_s", 8);
	obs_data_set_string(fs, "recordatorios", "1 | Bebe agua\n# 2 | apagado");
	obs_data_set_string(fs, "nombres", "Poti, Darth");
	obs_data_set_string(fs, "mis_cuentas", "DarthPoti");
	obs_data_set_bool(fs, "modo_voz", strcmp(modo, "normal") == 0 && getenv("RT_MODELO") && getenv("RT_MODO_VOZ"));
	obs_data_set_string(fs, "modelo", getenv("RT_MODELO") ? getenv("RT_MODELO") : "");
	/* beta 3: salida propia de los avisos */
	if (getenv("RT_SALIDA"))
		obs_data_set_string(fs, "salida_avisos", getenv("RT_SALIDA"));
	obs_source_t *filt = obs_source_create_private("ritmotron_audio_filter", "Ritmotron", fs);
	if (!filt) {
		printf("no se pudo crear el filtro\n");
		return 1;
	}
	obs_source_filter_add(mic, filt);
	int n = 0;
	obs_properties_t *props = obs_source_properties(filt);
	for (obs_property_t *p = obs_properties_first(props); p; obs_property_next(&p))
		n++;
	obs_properties_destroy(props);
	printf("propiedades: %d\n", n);

	bool ok = true;
	bool tarareo = strcmp(modo, "tarareo") == 0;
	if (strcmp(modo, "normal") == 0 || tarareo) {
		espera_hasta(10);
		chat("twitch", "LunaGamer", "buenas a todos!", 0);
		chat("twitch", "Nightbot", "Sigue el canal", 0);
		chat("twitch", "Pepe", "jajajaja", 0);
		espera_hasta(36);
		chat("kick", "ToniFPS", "poti qué sensibilidad usas?", 0);
		espera_hasta(44);
		chat("youtube", "xX_Dark99_Xx", "cómo se llama esta canción?", 0);
		espera_hasta(70);
		chat("twitch", "RaiderX", "RaiderX hace una raid con 12 personas", 1);
		espera_hasta(103);
		/* se acaba el «directo»: resumen */
		obs_data_set_int(fs, "vigilar", 0);
		obs_source_update(filt, fs);
		espera_hasta(105);
		char *ep = estado_pitido(filt);
		printf("estado del pitido: %s\n", ep);
		bfree(ep);

		pthread_mutex_lock(&mtx);
		printf("\navisos: silencio %d, chat %d, recordatorio %d · con pitido %d · nombrados: %s· resumen %d\n",
		       avisos[0], avisos[1], avisos[2], pitidos, nombres_oidos.array ? nombres_oidos.array : "",
		       resumen);
		/* silencio: 20 s tras la frase 0 (acaba ~6 s) y 20 + 15 tras la 5 (acaba ~65 s).
		 * Tarareando no hay palabras: avisa a los 20 s y cada 15 s (20, 35, 50...) */
		bool sil = tarareo ? avisos[0] >= 6 && fabs(t_aviso[0][0] - 20) < 2.5 && fabs(t_aviso[0][2] - 50) < 2.5
				   : avisos[0] == 3 && fabs(t_aviso[0][0] - 26) < 2.5 && fabs(t_aviso[0][1] - 85) < 2.5 &&
					     fabs(t_aviso[0][2] - 100) < 2.5;
		printf("silencios a %.1f, %.1f, %.1f s (%d) -> %s\n", t_aviso[0][0], t_aviso[0][1], t_aviso[0][2], avisos[0],
		       sil ? "OK" : "FALLO");
		bool pal = !getenv("RT_MODELO") || palabras_listo >= 1;
		printf("reconocedor de palabras: %s\n", pal ? "OK" : "FALLO (no arrancó)");
		/* con el modelo, leer en voz alta atiende: la frase 2 lee la pregunta de Toni
		 * (con modo voz puede ganarle decir «toni»: vale cualquiera de los dos) */
		bool lee = tarareo || !getenv("RT_MODELO") || leidos + (getenv("RT_MODO_VOZ") ? nombrados : 0) >= 1;
		printf("mensajes leídos en voz alta: %d -> %s\n", leidos, lee ? "OK" : "FALLO");
		bool cht = avisos[1] >= 3 && fabs(t_aviso[1][0] - 22) < 1.5;
		printf("chat a %.1f, %.1f, %.1f s -> %s\n", t_aviso[1][0], t_aviso[1][1], t_aviso[1][2],
		       cht ? "OK" : "FALLO");
		/* hablar no atiende: la pregunta de Dark tiene que avisar (8 s antes de que se lea) */
		bool dark = textos.array && strstr(textos.array, "xX_Dark99_Xx (youtube, pregunta)");
		bool raid = textos.array && strstr(textos.array, "RaiderX (twitch, evento)");
		printf("aviso de la pregunta de Dark: %s · aviso del raid: %s\n", dark ? "OK" : "FALLO",
		       raid ? "OK" : "FALLO");
		bool rec = avisos[2] == 1 && t_aviso[2][0] > 59.5 && t_aviso[2][0] < 66;
		printf("recordatorio a %.1f s -> %s\n", t_aviso[2][0], rec ? "OK" : "FALLO");
		/* con modo voz, decir «toni»/«dark» atiende (si no lo ha atendido antes la lectura) */
		bool voz = !getenv("RT_MODO_VOZ") || nombrados + leidos >= 1;
		printf("modo voz: %d nombrado(s) -> %s\n", nombrados, voz ? "OK" : "FALLO");
		ok = sil && cht && dark && raid && rec && voz && pal && lee && resumen == 1 && pitidos >= 4;
		pthread_mutex_unlock(&mtx);
	} else {
		/* el filtro avisa de silencio a los 20 s (no hay voz en estos modos) */
		for (int i = 0; i < NFRASES; i++)
			frase_t[i] = 1e9;
		char *ep = estado_pitido(filt);
		printf("estado del pitido al empezar: %s\n", ep);
		bfree(ep);
		espera_hasta(23);
		int sin_probar_no = no_suena, sin_probar_si = pitidos;
		pulsar(filt, "b_probar");
		espera_hasta(26);
		ep = estado_pitido(filt);
		printf("estado del pitido tras probar: %s\n", ep);
		bfree(ep);
		espera_hasta(38); /* repite el aviso de silencio a los 35 s */
		pthread_mutex_lock(&mtx);
		printf("\navisos de silencio %d · con pitido %d · bloqueados %d · prueba: fuga %d, ok %d\n", avisos[0],
		       pitidos, no_suena, prueba_fuga, prueba_ok);
		if (strcmp(modo, "fuga") == 0)
			ok = avisos[0] >= 2 && pitidos == 0 && no_suena >= 2;
		else if (strcmp(modo, "duda") == 0)
			ok = sin_probar_si == 0 && sin_probar_no >= 1 && prueba_fuga == 1 && pitidos == 0;
		else /* seguro */
			ok = pitidos >= 2 && sin_probar_si >= 1 && no_suena == 0;
		pthread_mutex_unlock(&mtx);
	}

	obs_set_output_source(0, NULL);
	obs_set_output_source(1, NULL);
	obs_source_filter_remove(mic, filt);
	obs_source_release(filt);
	obs_source_release(mic);
	obs_source_release(escritorio);
	obs_data_release(fs);
	audio_output_disconnect(obs_get_audio(), 0, mezcla_cb, NULL);
	double rms = mezcla_n ? sqrt(mezcla_e / mezcla_n) : 0;
	printf("mezcla de salida (lo que se emite): RMS %.6f en %.0f muestras -> %s\n", rms, mezcla_n,
	       rms < 1e-5 ? "OK, el pitido no sale" : "FALLO, se oye algo");
	ok = ok && rms < 1e-5 && mezcla_n > 0;
	obs_shutdown();
	printf(ok ? "PRUEBA OK\n" : "PRUEBA FALLIDA\n");
	return ok ? 0 : 1;
}
