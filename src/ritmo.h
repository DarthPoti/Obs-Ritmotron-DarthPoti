/* Ritmotron by DarthPoti - nucleo: voz/silencio del micro, chat sin atender,
 * recordatorios y resumen del directo (C puro, sin OBS: se prueba con
 * tests/test_ritmo.c). Todos los tiempos van en segundos y los pone quien
 * llama, asi las pruebas pueden simular horas en milisegundos.
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "texto.h"

#define RT_APODOS 4
#define RT_REC_MAX 16
#define RT_MIN_MAX (24 * 60) /* estadistica por minuto: hasta 24 h */
#define RT_SIN_LISTA 12      /* mensajes importantes sin atender que salen en el resumen */
#define RT_SUELO_HUECOS 60  /* 6 s de ruido de fondo en trozos de 0,1 s */
#define RT_TOP 3             /* silencios mas largos del resumen */

enum rt_tipo { RT_AV_SILENCIO = 0, RT_AV_CHAT = 1, RT_AV_RECORDATORIO = 2, RT_AV_TIPOS };

enum rt_prio {
	RT_P_NORMAL = 0,
	RT_P_PREGUNTA = 1, /* lleva «?» o empieza como una pregunta */
	RT_P_MENCION = 2,  /* te nombra (@canal o como te llaman) */
	RT_P_EVENTO = 3,   /* sub, raid, bits, Super Chat...: toca dar las gracias */
};

enum rt_atiende {
	RT_AT_NO = 0,
	RT_AT_HABLA,  /* has hablado lo bastante despues de que llegara */
	RT_AT_VOZ,    /* has dicho su nombre (modo voz) */
	RT_AT_BOTON,  /* «Atendido» en el panel */
	RT_AT_CHAT,   /* le has contestado por el chat (@nombre) */
	RT_AT_LEE,    /* has leido el mensaje en voz alta */
	RT_AT_CADUCA, /* nadie le contesto: cuenta como sin atender */
};

struct rt_cfg {
	bool avisar_silencio;
	double silencio_s;  /* callado tanto tiempo = aviso (de serie 75; recomendado 60-90) */
	double repetir_s;   /* si sigues callado, otro aviso cada tanto */
	double umbral_db;   /* 0 = automatico (sigue el ruido de fondo del micro) */
	bool avisar_chat;
	double chat_espera_s;      /* mensaje normal sin atender tanto tiempo = aviso */
	double chat_prio_espera_s; /* pregunta, mencion o evento */
	double habla_atiende_s;      /* > 0: hablar esto tras un mensaje normal lo da por atendido (de serie 0: no) */
	double habla_atiende_prio_s; /* lo mismo para preguntas/menciones/eventos (de serie 0: no) */
	bool habla_palabras; /* solo cuenta como hablar si se oyen palabras (reconocedor de voz), no tarareos ni ruidos */
	int palabras_min;    /* palabras seguidas que hacen falta (de serie 3) */
	bool leer_atiende;   /* leer el mensaje en voz alta lo da por atendido */
	bool modo_voz; /* con voz, preguntas/menciones/eventos se atienden diciendo su nombre (si el modelo lo conoce) */
	double caduca_s;   /* a partir de aqui, sin atender y fuera de la lista */
	double pausa_chat_s; /* minimo entre dos avisos de chat */
	double espera_recordatorio_s; /* si estas hablando, el recordatorio espera a una pausa (maximo) */
	bool ingles; /* textos de los avisos en ingles (idioma de OBS) */
};

void rt_cfg_defecto(struct rt_cfg *c);

struct rt_msg {
	char plat[12];
	char user[64];
	char texto[200];
	double t;
	int prio;
	int atendido; /* enum rt_atiende */
	double habla; /* voz tuya desde que llego */
	bool avisado;
	bool nombrable; /* el modelo de voz conoce alguno de sus apodos */
	char apodo[RT_APODOS][RT_PAL]; /* normalizados (sin tildes) */
	char fon[RT_APODOS][RT_PAL];   /* clave de sonido */
	int n_apodos;
};

struct rt_recordatorio {
	int minutos;
	char texto[160];
	int veces;
	double esperando; /* > 0: tocaba, esperando una pausa desde ese momento */
};

struct rt_aviso {
	int tipo;  /* enum rt_tipo */
	int nivel; /* 1 = primero, 2+ = repeticion */
	char texto[320];
};

#define RT_OIDAS 96 /* palabras oidas recientes (para saber si lees un mensaje) */

/* una palabra que ha oido el reconocedor */
struct rt_pal {
	char w[RT_PAL]; /* tal cual (minusculas, con tildes) */
	double t;       /* cuando acabo de decirla (mismo reloj que el resto) */
	double conf;    /* 0..1 (en resultados parciales, 1) */
};

struct rt_oida {
	char fon[RT_PAL];
	double t;
};

struct rt_tramo {
	double inicio; /* segundos desde que empezo la vigilancia */
	double dur;
};

struct rt_ritmo {
	struct rt_cfg cfg;

	/* detector de voz */
	double suelo_db;   /* ruido de fondo estimado */
	bool suelo_ok;
	double suelo_hist[RT_SUELO_HUECOS];
	int suelo_n, suelo_pos;
	double trozo_e, trozo_t;
	double acc;        /* integrador de bloques con voz */
	bool hablando;
	double ultimo_activo;
	double ultima_voz; /* fin del ultimo tramo de voz */
	bool sonando;      /* el micro tiene sonido de voz (nivel), sea habla o no */
	double inicio_sonido;
	bool palabras_listo;  /* el reconocedor esta funcionando (si no, basta con el nivel) */
	double confirmada;    /* ultima vez que se oyeron palabras de verdad */
	struct rt_pal ult[8]; /* ultimas palabras de verdad (resultados finales) */
	int n_ult;
	struct rt_oida oidas[RT_OIDAS];
	int n_oidas, pos_oidas;
	double inicio_tramo;
	double nivel_db;   /* ultimo nivel medido (panel) */
	double umbral_actual;

	/* vigilancia */
	bool vigilando;
	bool pausado;
	double t_inicio, t_fin;
	double silencio_desde;
	int silencio_avisos;
	double ultimo_aviso_silencio;
	double ultimo_aviso_chat;

	/* chat */
	struct rt_msg *msgs;
	size_t n_msgs, cap_msgs;
	char *nombres;  /* ",poti,darth," normalizados: como te llaman (menciones) */
	char *cuentas;  /* ",darthpoti," tus cuentas: tus mensajes no cuentan y tambien son mencion */
	char *ignorar;  /* ",nightbot,...," bots y cuentas ignoradas */
	unsigned version_apodos; /* sube cuando cambia la lista de apodos pendientes */

	/* recordatorios */
	struct rt_recordatorio rec[RT_REC_MAX];
	int n_rec;

	/* resumen */
	double habla_total;
	int silencios_largos;
	struct rt_tramo top[RT_TOP];
	int msgs_total, reacciones, prio_total;
	int at[RT_AT_CADUCA + 1];
	int prio_sin;
	char sin_lista[RT_SIN_LISTA][300];
	int n_sin_lista;
	int avisos[RT_AV_TIPOS];
	float min_habla[RT_MIN_MAX];
	unsigned short min_msgs[RT_MIN_MAX];
	unsigned char min_avisos[RT_MIN_MAX];
	int min_n;
};

void rt_init(struct rt_ritmo *r);
void rt_free(struct rt_ritmo *r);
/* «poti, darth»: como te llama la gente (para saber cuando te mencionan) */
void rt_set_nombres(struct rt_ritmo *r, const char *lista);
/* tus cuentas/canales: tus mensajes no cuentan (y si nombras a alguien con @,
 * se da por contestado); nombrarlas tambien es mencion */
void rt_set_cuentas(struct rt_ritmo *r, const char *lista);
/* cuentas que no cuentan (se suman a los bots de serie), separadas por comas */
void rt_set_ignorar(struct rt_ritmo *r, const char *lista);
/* una linea por recordatorio: «45 | Bebe agua» (minutos | texto). Las lineas
 * que empiezan por # se saltan. Devuelve cuantos quedan. */
int rt_set_recordatorios(struct rt_ritmo *r, const char *texto);

/* empieza/acaba un directo (o una prueba): pone a cero la estadistica */
void rt_empezar(struct rt_ritmo *r, double t);
void rt_terminar(struct rt_ritmo *r, double t);
/* pausa (atajo, escena de descanso, micro silenciado): no avisa de silencios */
void rt_pausar(struct rt_ritmo *r, double t, bool pausa);

/* nivel del micro: un bloque de dur segundos que acaba en t, con su nivel RMS en dBFS */
void rt_audio(struct rt_ritmo *r, double t, double db, double dur);

/* Mensaje del chat. es_evento: sub/raid/bits... Devuelve la prioridad con la
 * que se apunta o -1 si no cuenta (bot, comando, tu propio mensaje...). */
int rt_chat(struct rt_ritmo *r, double t, const char *plat, const char *user, const char *texto, bool es_evento);
/* el reconocedor esta (o no) funcionando: sin el, hablar = sonido en el micro */
void rt_palabras_listo(struct rt_ritmo *r, bool listo);
/* palabras oidas por el reconocedor libre (parcial: frase aun sin acabar, se
 * repite entera cada vez). Confirma que hablas si hay palabras_min palabras
 * de verdad seguidas y, con leer_atiende, atiende los mensajes que lees.
 * Devuelve cuantos mensajes se dan por atendidos. */
int rt_frase(struct rt_ritmo *r, double t, const struct rt_pal *p, int n, bool parcial);
/* palabra de relleno o suelta que no cuenta como hablar (eh, mmm, una letra) */
bool rt_es_relleno(const char *w);
/* has dicho esta palabra (modo voz): atiende los mensajes de quien suene asi.
 * Devuelve cuantos mensajes se dan por atendidos. */
int rt_voz_palabra(struct rt_ritmo *r, double t, const char *palabra);
/* modo voz: marca los mensajes de gente cuyo apodo conoce el reconocedor
 * (solo a esos se les exige que digas su nombre) */
void rt_marcar_nombrables(struct rt_ritmo *r, bool (*conoce)(void *ctx, const char *w), void *ctx);
/* boton «Atendido»: todos (user NULL) o los de una persona */
int rt_atender(struct rt_ritmo *r, double t, const char *user);
/* apodos de la gente con mensajes pendientes (en minusculas con tildes, para el
 * reconocedor), separados por comas. Liberar con free(). */
char *rt_apodos_pendientes(const struct rt_ritmo *r);

/* Comprueba silencios, chat y recordatorios. Devuelve cuantos avisos hay en out. */
int rt_tick(struct rt_ritmo *r, double t, struct rt_aviso *out, int max);

/* resumen del directo (texto para leer y CSV por minuto). Liberar con free(). */
char *rt_resumen_txt(const struct rt_ritmo *r, bool ingles);
char *rt_resumen_csv(const struct rt_ritmo *r);

/* piezas sueltas, publicas para las pruebas */
bool rt_es_pregunta(const char *texto);
bool rt_es_reaccion(const char *texto);
bool rt_es_mencion(const struct rt_ritmo *r, const char *texto);
