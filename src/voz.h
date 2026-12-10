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

struct rt_voz *rt_voz_crear(const char *modelo_dir, rt_voz_apodos_fn apodos, rt_voz_oido_fn oido,
			    rt_voz_marcar_fn marcar, void *ctx);
void rt_voz_destruir(struct rt_voz *v);
/* audio del micro (hilo de audio de OBS) */
void rt_voz_audio(struct rt_voz *v, const float *mono, uint32_t frames, uint32_t rate);
void rt_voz_estado(struct rt_voz *v, char *out, size_t n);
