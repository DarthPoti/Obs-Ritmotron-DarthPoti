/* Ritmotron by DarthPoti - modo voz (dices el nombre = atendido)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct rt_voz;
/* apodos pendientes (malloc, separados por comas) y su version; con
 * solo_version no hace falta devolver la lista (puede devolver NULL) */
typedef char *(*rt_voz_apodos_fn)(void *ctx, unsigned *version, bool solo_version);
/* palabra oida (desde el hilo de voz) */
typedef void (*rt_voz_oido_fn)(void *ctx, const char *palabra, double conf);
/* tras rehacer la gramatica: marca a quien se puede nombrar */
typedef void (*rt_voz_marcar_fn)(void *ctx, bool (*conoce)(void *modelo, const char *w), void *modelo);
/* reconocedor libre (todas las palabras del modelo): frase oida. Cada palabra
 * con su texto, confianza y momento (reloj de os_gettime_ns en segundos).
 * parcial: frase aun sin acabar (sin tiempos ni confianza). */
struct rt_voz_pal {
	char w[32];
	double conf;
	double t;
};
typedef void (*rt_voz_frase_fn)(void *ctx, const struct rt_voz_pal *p, int n, bool parcial);

/* nombres: reconocedor de apodos (modo voz). libre: reconocedor de todas las
 * palabras (saber si hablas de verdad y si lees los mensajes). Comparten el
 * modelo (se carga una vez). */
struct rt_voz *rt_voz_crear(const char *modelo_dir, rt_voz_apodos_fn apodos, rt_voz_oido_fn oido,
			    rt_voz_marcar_fn marcar, rt_voz_frase_fn frase, void *ctx);
void rt_voz_config(struct rt_voz *v, bool nombres, bool libre);
/* el reconocedor libre esta funcionando */
bool rt_voz_libre_listo(struct rt_voz *v);
void rt_voz_destruir(struct rt_voz *v);
/* audio del micro (hilo de audio de OBS) */
void rt_voz_audio(struct rt_voz *v, const float *mono, uint32_t frames, uint32_t rate);
void rt_voz_estado(struct rt_voz *v, char *out, size_t n);
