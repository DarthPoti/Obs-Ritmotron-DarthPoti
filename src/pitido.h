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
/* pone la fuente «Ritmotron · Avisos» en el mezclador (al acabar de cargar OBS) */
void rt_pitido_preparar(void);
/* OBS vacia la coleccion de escenas o se cierra: suelta la fuente */
void rt_pitido_soltar(void);
/* «Que suene igualmente» aunque se cuele en el directo */
void rt_pitido_forzar(bool on);
/* salida propia de los avisos: "" = monitorizacion de OBS, "default" = la del
 * sistema, o un id de obs_enum_audio_monitoring_devices */
bool rt_pitido_salida(const char *id); /* true si ha cambiado */
/* nombre de la salida elegida ("" si es la monitorizacion) y ultimo error al tocar */
void rt_pitido_salida_info(char *nombre, size_t nombre_size, char *error, size_t error_size);
/* monitorizacion de la fuente (enum obs_monitoring_type); 3 = salida propia */
int rt_pitido_monitorizacion(void);
/* sin emitir: si no se sabe si se colaria, lo prueba solo (en otro hilo) */
void rt_pitido_auto_probar(void);
void rt_pitido_auto_probar_luego(void); /* lo mismo, dentro de 4 s */

/* plugin-main.c: ¿emitiendo o grabando? */
bool rt_en_directo(void);
