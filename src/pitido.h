/* Ritmotron by DarthPoti - pitido solo en tus cascos (monitorizacion de OBS)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <obs-module.h>
#include <stdbool.h>
#include <stddef.h>

enum { RT_SONIDO_SILENCIO = 0, RT_SONIDO_CHAT = 1, RT_SONIDO_RECORDATORIO = 2, RT_SONIDO_SONDA = 9 };

enum rt_pitido_estado {
	RT_PITIDO_OK = 0,   /* suena solo en tus cascos */
	RT_PITIDO_DUDA = 1, /* no se puede saber sin probar (dispositivo «predeterminado» frente a uno concreto) */
	RT_PITIDO_FUGA = 2, /* se oiria en el directo: no suena */
};

extern struct obs_source_info ritmotron_pitido_info;

void rt_pitido_iniciar(void);
void rt_pitido_liberar(void);
void rt_pitido_volumen(float v); /* 0..1 */
/* suena si no hay fuga; false si no ha sonado */
bool rt_pitido_sonar(int tipo);
/* comprobacion fija (sin sonido). fuente: nombre de la captura que lo oiria */
int rt_pitido_comprobar(char *fuente, size_t fuente_size);
/* prueba con sonido (bloquea ~1 s: llamar fuera del hilo de la interfaz).
 * Emitiendo o grabando no prueba: solo suena el aviso de chat. */
int rt_pitido_probar(char *fuente, size_t fuente_size);
/* lanza la prueba en otro hilo; el resultado sale en el registro y en rt_pitido_comprobar */
void rt_pitido_probar_en_hilo(void);
/* cambio de dispositivo: hay que volver a probar */
void rt_pitido_olvidar_prueba(void);

/* plugin-main.c: ¿emitiendo o grabando? */
bool rt_en_directo(void);
