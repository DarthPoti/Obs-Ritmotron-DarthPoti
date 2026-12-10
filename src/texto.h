/* Ritmotron by DarthPoti - utilidades de texto (C puro, sin OBS)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define RT_PAL 32 /* largo maximo de una palabra/apodo */

/* minusculas, sin tildes, solo letras/numeros y espacios simples (UTF-8) */
void rt_normaliza(const char *in, char *out, size_t out_size);
/* clave de sonido en espanol: «tony» = «toni», «vicky» = «viqui» */
void rt_fonetica(const char *in, char *out, size_t out_size);
/* minusculas conservando tildes y enes (UTF-8): asi las conoce el modelo */
void rt_minusculas(const char *in, char *out, size_t out_size);
/* apodos que salen solos del nombre: «xX_Dark99_Xx» -> dark,
 * «LunaGamer» -> luna, «ElPepe_TV» -> pepe. Devuelve cuantos. */
size_t rt_apodos_auto(const char *nombre, char out[][RT_PAL], size_t max);
/* limpia un canal de Twitch/Kick (minusculas, sin #, @ ni URL); false si no vale */
bool rt_canal_limpio(const char *in, char *out, size_t out_size);
