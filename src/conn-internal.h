/* Ritmotron by DarthPoti - piezas internas de los conectores
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "chat.h"
#include "ws.h"
#include <util/threading.h>
#include "atomico.h"

struct rc_conn {
	rc_platform_t platform;
	char *channel;
	rc_msg_cb cb;
	void *data;
	volatile long stop;
	volatile long refs;
	pthread_mutex_t mtx; /* protege cb y ws */
	rc_ws_t *ws;         /* conexion viva (para cortarla al parar) */
};

/* Entrega un mensaje (nada si ya se paro). */
void rc_conn_emit(rc_conn_t *c, rc_msg_t *m);
void rc_conn_status(rc_conn_t *c, rc_status_t st, const char *text);
/* Duerme ms (en trozos). false si hay que parar. */
bool rc_conn_sleep(rc_conn_t *c, int ms);
static inline bool rc_conn_stopping(rc_conn_t *c)
{
	return rt_atomico_leer(&c->stop) != 0;
}
void rc_conn_set_ws(rc_conn_t *c, rc_ws_t *ws);

/* Bucles de cada red: vuelven cuando hay que parar */
void rc_run_twitch(rc_conn_t *c);
void rc_run_kick(rc_conn_t *c);
void rc_run_youtube(rc_conn_t *c);

/* Utilidades */
char *rc_strndup(const char *s, size_t n);
/* Busca "needle" en hay y devuelve el texto entre comillas que sigue a
 * prefix tras needle (p.ej. "\"videoId\":\""). bfree. */
char *rc_extract_between(const char *hay, const char *prefix, char end);
