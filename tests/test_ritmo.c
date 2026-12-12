/* Ritmotron by DarthPoti - pruebas del nucleo (sin OBS)
 * gcc -O1 -Wall -o test_ritmo tests/test_ritmo.c src/ritmo.c src/texto.c -lm && ./test_ritmo
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/ritmo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int ok = 0, fallos = 0;
#define COMPRUEBA(c, ...)                                     \
	do {                                                  \
		if (c) {                                      \
			ok++;                                 \
		} else {                                      \
			fallos++;                             \
			printf("FALLO línea %d: ", __LINE__); \
			printf(__VA_ARGS__);                  \
			printf("\n");                         \
		}                                             \
	} while (0)

#define BLOQUE 0.02 /* 20 ms, como 1024 muestras a 48 kHz */

static double T = 1000.0; /* reloj de la prueba */
static struct rt_aviso av[64];
static int n_av[RT_AV_TIPOS];
static char ultimo[RT_AV_TIPOS][320];
static double t_ultimo[RT_AV_TIPOS];

static void tick(struct rt_ritmo *r)
{
	int n = rt_tick(r, T, av, 64);
	for (int i = 0; i < n; i++) {
		n_av[av[i].tipo]++;
		snprintf(ultimo[av[i].tipo], sizeof(ultimo[0]), "%s", av[i].texto);
		t_ultimo[av[i].tipo] = T;
	}
}

static void reset_avisos(void)
{
	memset(n_av, 0, sizeof(n_av));
	memset(ultimo, 0, sizeof(ultimo));
	memset(t_ultimo, 0, sizeof(t_ultimo));
}

/* segundos de audio a db (con algo de ruido), con tick cada 0,25 s */
static void audio(struct rt_ritmo *r, double seg, double db)
{
	static unsigned semilla = 7;
	int bloques = (int)(seg / BLOQUE + 0.5);
	for (int i = 0; i < bloques; i++) {
		semilla = semilla * 1103515245u + 12345u;
		double ruido = ((semilla >> 16) % 100) / 100.0 * 3.0 - 1.5;
		T += BLOQUE;
		rt_audio(r, T, db + ruido, BLOQUE);
		if (i % 12 == 0)
			tick(r);
	}
}

/* habla «natural»: palabras de 0,25 s con huecos de 0,12 s y pausas de 0,4 s */
static void habla(struct rt_ritmo *r, double seg)
{
	double fin = T + seg;
	int k = 0;
	while (T < fin) {
		audio(r, 0.25, -22);
		audio(r, (++k % 5) ? 0.12 : 0.4, -60);
	}
}

/* el reconocedor oye una frase (resultado final): palabras cada 0,3 s que acaban ahora */
static int dice(struct rt_ritmo *r, const char *frase)
{
	struct rt_pal p[32];
	int n = 0;
	char copia[512];
	snprintf(copia, sizeof(copia), "%s", frase);
	char *save = NULL;
	for (char *w = strtok_r(copia, " ", &save); w && n < 32; w = strtok_r(NULL, " ", &save)) {
		snprintf(p[n].w, sizeof(p[n].w), "%s", w);
		p[n].conf = 0.9;
		n++;
	}
	for (int i = 0; i < n; i++)
		p[i].t = T - 0.3 * (n - 1 - i);
	return rt_frase(r, T, p, n, false);
}

static void prueba_texto(void)
{
	struct rt_ritmo r;
	rt_init(&r);
	rt_set_nombres(&r, "Poti, Darth");
	rt_set_cuentas(&r, "DarthPoti");
	COMPRUEBA(rt_es_pregunta("cómo se pasa este nivel"), "pregunta sin signo");
	COMPRUEBA(rt_es_pregunta("y eso?"), "pregunta con ?");
	COMPRUEBA(rt_es_pregunta("¿Juegas mañana"), "pregunta con ¿");
	COMPRUEBA(!rt_es_pregunta("que bueno el juego"), "«que» no basta");
	COMPRUEBA(!rt_es_pregunta("hola a todos"), "saludo no es pregunta");
	COMPRUEBA(rt_es_reaccion("JAJAJAJA"), "risa");
	COMPRUEBA(rt_es_reaccion("xddd gg"), "xd gg");
	COMPRUEBA(rt_es_reaccion("😂😂"), "solo emojis");
	COMPRUEBA(!rt_es_reaccion("jaja qué malo eres"), "risa con texto");
	COMPRUEBA(rt_es_mencion(&r, "hola poti!"), "mención por apodo");
	COMPRUEBA(rt_es_mencion(&r, "@DarthPoti mira esto"), "mención por cuenta");
	COMPRUEBA(!rt_es_mencion(&r, "potito"), "palabra entera");
	COMPRUEBA(rt_set_recordatorios(&r, "45 | Bebe agua\n# 10 | apagado\n30 min: Pide el follow\nnada\n0 | x\n") == 2,
		  "recordatorios: %d", r.n_rec);
	COMPRUEBA(r.rec[0].minutos == 45 && strcmp(r.rec[0].texto, "Bebe agua") == 0, "rec 0: %d «%s»",
		  r.rec[0].minutos, r.rec[0].texto);
	COMPRUEBA(r.rec[1].minutos == 30 && strcmp(r.rec[1].texto, "Pide el follow") == 0, "rec 1: %d «%s»",
		  r.rec[1].minutos, r.rec[1].texto);
	rt_free(&r);
}

static void prueba_voz(void)
{
	struct rt_ritmo r;
	rt_init(&r);
	rt_empezar(&r, T);
	audio(&r, 3, -62);
	COMPRUEBA(!r.hablando, "silencio no es voz");
	habla(&r, 2);
	COMPRUEBA(r.hablando || T - r.ultimo_activo < 0.7, "habla detectada");
	audio(&r, 1, -62);
	COMPRUEBA(!r.hablando, "deja de hablar tras la cola");
	/* teclado: golpes de 20 ms a -20 dB, 8 por segundo, 5 s */
	double antes = r.habla_total;
	for (int i = 0; i < 40; i++) {
		audio(&r, 0.02, -20);
		audio(&r, 0.105, -62);
	}
	COMPRUEBA(r.habla_total - antes < 0.2, "teclado no cuenta como voz (%.2f s)", r.habla_total - antes);
	/* ruido de fondo fuerte (ventilador a -42 dB) y voz por encima */
	audio(&r, 20, -42);
	antes = r.habla_total;
	audio(&r, 5, -42);
	COMPRUEBA(r.habla_total - antes < 0.1, "ruido constante no es voz (%.2f s, suelo %.1f)", r.habla_total - antes,
		  r.suelo_db);
	for (int i = 0; i < 10; i++) {
		audio(&r, 0.3, -18);
		audio(&r, 0.1, -42);
	}
	COMPRUEBA(r.habla_total - antes > 2.5, "voz sobre ruido (%.2f s)", r.habla_total - antes);
	/* hablar 3 minutos seguidos no arrastra el suelo hasta la voz */
	audio(&r, 3, -62);
	habla(&r, 180);
	COMPRUEBA(r.suelo_db < -45, "el suelo no sube con la voz (%.1f)", r.suelo_db);
	/* umbral manual */
	r.cfg.umbral_db = -30;
	audio(&r, 2, -62);
	antes = r.habla_total;
	audio(&r, 2, -35);
	COMPRUEBA(r.habla_total - antes < 0.1, "manual: -35 por debajo de -30");
	audio(&r, 3, -25);
	COMPRUEBA(r.habla_total - antes > 1.5, "manual: -25 por encima de -30");
	/* sin reconocedor: un sonido de menos de 1,2 s («mmm», «eh») no es hablar */
	audio(&r, 2, -62);
	antes = r.habla_total;
	audio(&r, 0.8, -25);
	audio(&r, 2, -62);
	COMPRUEBA(r.habla_total - antes < 0.01, "un «mmm» de 0,8 s no cuenta (%.2f s)", r.habla_total - antes);
	rt_free(&r);
}

static void prueba_silencio(void)
{
	struct rt_ritmo r;
	rt_init(&r);
	reset_avisos();
	rt_empezar(&r, T);
	habla(&r, 10);
	double fin_voz = T;
	audio(&r, 80, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 1, "un aviso de silencio (%d)", n_av[RT_AV_SILENCIO]);
	double cuando = t_ultimo[RT_AV_SILENCIO] - fin_voz;
	COMPRUEBA(cuando > 74 && cuando < 77, "aviso a los 75 s (%.1f)", cuando);
	audio(&r, 62, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 2, "repite a los 60 s (%d)", n_av[RT_AV_SILENCIO]);
	COMPRUEBA(strstr(ultimo[RT_AV_SILENCIO], "2 min") != NULL, "texto: %s", ultimo[RT_AV_SILENCIO]);
	habla(&r, 5);
	audio(&r, 60, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 2, "hablar reinicia la cuenta");
	/* pausa: nada */
	rt_pausar(&r, T, true);
	audio(&r, 200, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 2, "en pausa no avisa");
	rt_pausar(&r, T, false);
	audio(&r, 70, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 2, "al volver cuenta de cero");
	audio(&r, 6, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 3, "y avisa a los 75 s");
	habla(&r, 3);
	rt_terminar(&r, T);
	COMPRUEBA(r.silencios_largos == 2, "silencios largos: %d", r.silencios_largos);
	COMPRUEBA(r.top[0].dur > 140 && r.top[0].dur < 145, "el más largo ~142 s (%.1f)", r.top[0].dur);
	rt_free(&r);
}

static bool conoce_todo(void *ctx, const char *w)
{
	(void)ctx;
	return w && *w;
}

static void prueba_chat(void)
{
	struct rt_ritmo r;
	rt_init(&r);
	reset_avisos();
	rt_set_cuentas(&r, "darthpoti");
	rt_set_nombres(&r, "poti");
	rt_empezar(&r, T);
	habla(&r, 5);
	COMPRUEBA(rt_chat(&r, T, "twitch", "LunaGamer", "buenas a todos", false) == RT_P_NORMAL, "normal");
	COMPRUEBA(rt_chat(&r, T, "twitch", "Nightbot", "sigue el canal", false) == -1, "bot");
	COMPRUEBA(rt_chat(&r, T, "twitch", "Pepe", "!discord", false) == -1, "comando");
	COMPRUEBA(rt_chat(&r, T, "twitch", "Pepe", "JAJAJA", false) == -1, "reacción");
	COMPRUEBA(rt_chat(&r, T, "twitch", "DarthPoti", "gracias!", false) == -1, "el propio streamer");
	COMPRUEBA(r.n_msgs == 1, "un pendiente (%zu)", r.n_msgs);
	habla(&r, 3);
	COMPRUEBA(r.n_msgs == 1 && r.at[RT_AT_HABLA] == 0, "hablar ya no lo atiende (%zu)", r.n_msgs);
	COMPRUEBA(dice(&r, "vale luna dice buenas a todos") == 1 && r.n_msgs == 0 && r.at[RT_AT_LEE] == 1,
		  "leerlo en voz alta lo atiende (%zu)", r.n_msgs);

	/* callado: aviso a los 45 s */
	audio(&r, 1, -62);
	rt_chat(&r, T, "kick", "ToniFPS", "vaya partida", false);
	double llega = T;
	audio(&r, 50, -62);
	COMPRUEBA(n_av[RT_AV_CHAT] == 1, "aviso de chat (%d)", n_av[RT_AV_CHAT]);
	COMPRUEBA(t_ultimo[RT_AV_CHAT] - llega > 44.5 && t_ultimo[RT_AV_CHAT] - llega < 46, "a los 45 s (%.1f)",
		  t_ultimo[RT_AV_CHAT] - llega);
	COMPRUEBA(strstr(ultimo[RT_AV_CHAT], "1 mensaje") != NULL, "texto: %s", ultimo[RT_AV_CHAT]);
	audio(&r, 60, -62);
	COMPRUEBA(n_av[RT_AV_CHAT] == 1, "el mismo mensaje no avisa dos veces");

	/* pregunta: 25 s y sale el texto */
	rt_chat(&r, T, "youtube", "Laura Martín", "¿qué sensibilidad usas?", false);
	audio(&r, 26, -62);
	COMPRUEBA(n_av[RT_AV_CHAT] == 2, "aviso de pregunta");
	COMPRUEBA(strstr(ultimo[RT_AV_CHAT], "Laura Martín") && strstr(ultimo[RT_AV_CHAT], "sensibilidad") &&
			  strstr(ultimo[RT_AV_CHAT], "2 sin atender"),
		  "texto: %s", ultimo[RT_AV_CHAT]);
	/* contestar por el chat con @ */
	rt_chat(&r, T, "youtube", "DarthPoti", "@Laura 800 dpi", false);
	COMPRUEBA(r.at[RT_AT_CHAT] == 1, "contestada por el chat");
	/* pregunta: hablar de otra cosa no la atiende */
	rt_chat(&r, T, "twitch", "MarioPro", "cómo has hecho eso", false);
	habla(&r, 8);
	dice(&r, "eso lo he hecho mil veces en esta partida");
	COMPRUEBA(r.n_msgs == 2 && r.at[RT_AT_HABLA] == 0, "hablando de otra cosa siguen pendientes (%zu)", r.n_msgs);
	COMPRUEBA(rt_atender(&r, T, "ToniFPS") == 1 && r.n_msgs == 1, "botón ✓ de una persona");
	COMPRUEBA(dice(&r, "mario pregunta cómo has hecho eso pues") == 1 && r.n_msgs == 0,
		  "leerla la da por contestada (%zu)", r.n_msgs);
	/* sin la opción de leer, leer no atiende */
	r.cfg.leer_atiende = false;
	rt_chat(&r, T, "twitch", "Ana", "qué juego es este", false);
	dice(&r, "ana pregunta qué juego es este");
	COMPRUEBA(r.n_msgs == 1, "opción de leer apagada (%zu)", r.n_msgs);
	rt_atender(&r, T, NULL);
	r.cfg.leer_atiende = true;

	/* modo voz: hay que decir su nombre */
	r.cfg.modo_voz = true;
	rt_chat(&r, T, "twitch", "xX_Dark99_Xx", "poti qué opinas del parche", false);
	rt_chat(&r, T, "twitch", "TonyStark", "vas a jugar ranked?", false);
	COMPRUEBA(r.msgs[0].prio == RT_P_MENCION && r.msgs[1].prio == RT_P_PREGUNTA, "prioridades %d %d",
		  r.msgs[0].prio, r.msgs[1].prio);
	char *ap = rt_apodos_pendientes(&r);
	COMPRUEBA(ap && strstr(ap, "dark") && strstr(ap, "tony"), "apodos pendientes: %s", ap ? ap : "");
	free(ap);
	rt_marcar_nombrables(&r, conoce_todo, NULL);
	habla(&r, 10);
	COMPRUEBA(r.n_msgs == 2, "con voz, hablar no basta");
	COMPRUEBA(rt_voz_palabra(&r, T, "toni") == 1, "«toni» suena como Tony");
	COMPRUEBA(rt_voz_palabra(&r, T, "dark") == 1 && r.n_msgs == 0, "«dark» atiende a xX_Dark99_Xx");
	COMPRUEBA(r.at[RT_AT_VOZ] == 2, "atendidos por voz: %d", r.at[RT_AT_VOZ]);

	/* evento sin atender: caduca a los 5 min y sale en el resumen */
	rt_chat(&r, T, "twitch", "RaiderX", "RaiderX hace raid con 25 personas", true);
	audio(&r, 301, -62);
	COMPRUEBA(r.n_msgs == 0 && r.prio_sin == 1, "caducado (%zu, %d)", r.n_msgs, r.prio_sin);
	rt_terminar(&r, T);
	char *txt = rt_resumen_txt(&r, false);
	COMPRUEBA(strstr(txt, "RaiderX (twitch): RaiderX hace raid") != NULL, "resumen con el raid:\n%s", txt);
	COMPRUEBA(strstr(txt, "Atendidos: 7") != NULL && strstr(txt, "voz alta 2") != NULL, "resumen atendidos:\n%s", txt);
	printf("\n--- resumen de ejemplo ---\n%s--------------------------\n\n", txt);
	free(txt);
	char *csv = rt_resumen_csv(&r);
	int lineas = 0;
	for (char *c = csv; *c; c++)
		lineas += *c == '\n';
	COMPRUEBA(lineas == r.min_n + 1 && r.min_n >= 7, "csv: %d líneas, %d minutos", lineas, r.min_n);
	free(csv);
	rt_free(&r);
}

/* hablar de verdad: con el reconocedor, solo cuentan las palabras */
static void prueba_palabras(void)
{
	struct rt_ritmo r;
	rt_init(&r);
	reset_avisos();
	rt_palabras_listo(&r, true);
	COMPRUEBA(rt_es_relleno("eh") && rt_es_relleno("mmmm") && rt_es_relleno("w") && rt_es_relleno("[unk]") &&
			  !rt_es_relleno("y") && !rt_es_relleno("hola"),
		  "relleno");
	rt_empezar(&r, T);
	/* tararear 80 s (sonido de voz sin palabras): cuenta como silencio */
	habla(&r, 80);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 1, "tararear no es hablar: aviso (%d)", n_av[RT_AV_SILENCIO]);
	/* «eh... mmm... eh» o letras sueltas tampoco */
	dice(&r, "eh mmm eh");
	dice(&r, "w w w w w");
	dice(&r, "eh eh eh");
	COMPRUEBA(!r.hablando && r.habla_total < 0.01, "relleno no es hablar (%.2f)", r.habla_total);
	/* tres palabras de verdad sí, y mientras sigas hablando sigue contando */
	habla(&r, 1);
	dice(&r, "vale estoy aquí");
	COMPRUEBA(r.hablando, "tres palabras = hablando");
	habla(&r, 3);
	dice(&r, "perdonad estaba mirando el mapa");
	habla(&r, 2);
	double sil = T;
	audio(&r, 70, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 1, "hablar reinicia la cuenta (%d)", n_av[RT_AV_SILENCIO]);
	audio(&r, 7, -62);
	COMPRUEBA(n_av[RT_AV_SILENCIO] == 2, "y vuelve a avisar a los 75 s (%d, %.1f)", n_av[RT_AV_SILENCIO],
		  t_ultimo[RT_AV_SILENCIO] - sil);
	/* frase corta ya acabada (el reconocedor va con retraso): tambien vale */
	audio(&r, 1, -62);
	dice(&r, "uso ochocientos de sensibilidad");
	COMPRUEBA(T - r.silencio_desde < 0.01 && !r.hablando, "frase con retraso reinicia el silencio (%.1f)",
		  T - r.silencio_desde);
	/* despues de hablar, 20 s tarareando: deja de contar a los 6 s sin palabras */
	habla(&r, 1);
	dice(&r, "venga vamos allá");
	double confirmada = T;
	habla(&r, 20);
	COMPRUEBA(!r.hablando && r.silencio_desde - confirmada < 0.5, "tararear tras hablar no cuenta (%.1f)",
		  r.silencio_desde - confirmada);
	/* resultado parcial (frase larga aun sin acabar) */
	struct rt_pal p[4] = {{"hoy", 0, 1}, {"vamos", 0, 1}, {"a", 0, 1}, {"jugar", 0, 1}};
	audio(&r, 3, -62);
	rt_frase(&r, T, p, 4, true);
	COMPRUEBA(T - r.silencio_desde < 0.01, "parcial con 4 palabras vale");
	/* sin reconocedor vuelve a bastar el sonido */
	rt_palabras_listo(&r, false);
	audio(&r, 5, -62);
	double antes = r.habla_total;
	habla(&r, 5);
	COMPRUEBA(r.habla_total - antes > 2.5, "sin reconocedor basta el sonido (%.2f)", r.habla_total - antes);
	rt_free(&r);
}

static void prueba_recordatorios(void)
{
	struct rt_ritmo r;
	rt_init(&r);
	reset_avisos();
	r.cfg.avisar_silencio = false;
	rt_set_recordatorios(&r, "2 | Bebe agua\n5 | Pide el follow");
	rt_empezar(&r, T);
	audio(&r, 119, -62);
	COMPRUEBA(n_av[RT_AV_RECORDATORIO] == 0, "aún no");
	audio(&r, 2, -62);
	COMPRUEBA(n_av[RT_AV_RECORDATORIO] == 1 && strcmp(ultimo[RT_AV_RECORDATORIO], "Bebe agua") == 0, "agua a los 2 min");
	/* a los 4 min estas hablando: espera a la pausa */
	audio(&r, 110, -62);
	habla(&r, 15);
	COMPRUEBA(n_av[RT_AV_RECORDATORIO] == 1, "no corta mientras hablas (%d)", n_av[RT_AV_RECORDATORIO]);
	audio(&r, 2, -62);
	COMPRUEBA(n_av[RT_AV_RECORDATORIO] == 2, "en la pausa sí (%d)", n_av[RT_AV_RECORDATORIO]);
	audio(&r, 60, -62);
	COMPRUEBA(n_av[RT_AV_RECORDATORIO] == 3 && strcmp(ultimo[RT_AV_RECORDATORIO], "Pide el follow") == 0,
		  "follow a los 5 min (%d, %s)", n_av[RT_AV_RECORDATORIO], ultimo[RT_AV_RECORDATORIO]);
	/* hablando sin parar: como mucho espera 30 s */
	audio(&r, 50, -62);
	habla(&r, 40);
	COMPRUEBA(n_av[RT_AV_RECORDATORIO] == 4, "tras 30 s hablando, suena igual (%d)", n_av[RT_AV_RECORDATORIO]);
	rt_free(&r);
}

static void prueba_ingles(void)
{
	struct rt_ritmo r;
	rt_init(&r);
	r.cfg.ingles = true;
	reset_avisos();
	rt_empezar(&r, T);
	habla(&r, 5);
	audio(&r, 80, -62);
	COMPRUEBA(strstr(ultimo[RT_AV_SILENCIO], "quiet") != NULL, "silencio en inglés: %s", ultimo[RT_AV_SILENCIO]);
	rt_chat(&r, T, "twitch", "ana", "how are you?", false);
	audio(&r, 40, -62);
	COMPRUEBA(strstr(ultimo[RT_AV_CHAT], "question") != NULL, "chat en inglés: %s", ultimo[RT_AV_CHAT]);
	rt_chat(&r, T, "twitch", "bob", "jaja", false);
	rt_terminar(&r, T);
	char *es = rt_resumen_txt(&r, false), *en = rt_resumen_txt(&r, true);
	COMPRUEBA(strstr(es, "1 reacción rápida que no cuenta") != NULL, "singular en español:\n%s", es);
	COMPRUEBA(strstr(en, "1 quick reaction not") != NULL && strstr(en, "1 message ") != NULL,
		  "singular en inglés:\n%s", en);
	free(es);
	free(en);
	rt_free(&r);
}

int main(void)
{
	prueba_texto();
	prueba_voz();
	prueba_silencio();
	prueba_chat();
	prueba_palabras();
	prueba_recordatorios();
	prueba_ingles();
	printf("%d de %d pruebas OK\n", ok, ok + fallos);
	return fallos ? 1 : 0;
}
