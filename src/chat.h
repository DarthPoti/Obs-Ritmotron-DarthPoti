/* Ritmotron by DarthPoti - mensajes de chat comunes a todas las redes
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	RC_TWITCH = 0,
	RC_KICK,
	RC_YOUTUBE,
	RC_TIKTOK,
	RC_PLATFORM_COUNT
} rc_platform_t;

typedef enum {
	RC_EV_CHAT = 0,    /* mensaje normal */
	RC_EV_NOTICE,      /* sub, resub, regalo de subs, raid, host... (texto de aviso) */
	RC_EV_PAID,        /* bits, Super Chat, regalo de TikTok, kicks: lleva cantidad */
	RC_EV_DELETE_MSG,  /* moderacion: borrar el mensaje con id = target_id */
	RC_EV_DELETE_USER, /* moderacion: borrar todo de user_id = target_id */
	RC_EV_CLEAR,       /* moderacion: vaciar el chat */
	RC_EV_STATUS,      /* estado de la conexion (texto en status) */
} rc_event_t;

/* Insignias/rol (se combinan) */
enum {
	RC_F_OWNER = 1 << 0,
	RC_F_MOD = 1 << 1,
	RC_F_VIP = 1 << 2,
	RC_F_SUB = 1 << 3, /* sub en Twitch/Kick, miembro en YouTube, suscriptor en TikTok */
	RC_F_FIRST = 1 << 4, /* primer mensaje en el canal (Twitch) */
	RC_F_VERIFIED = 1 << 5,
	RC_F_HIGHLIGHT = 1 << 6, /* destacado desde el panel (no viene de la red) */
	RC_F_TEST = 1 << 7,      /* mensaje de prueba del panel */
};

typedef enum {
	RC_ST_CONNECTING = 0,
	RC_ST_CONNECTED,
	RC_ST_WAITING_LIVE, /* el canal no esta en directo (YouTube/TikTok) */
	RC_ST_ERROR,
	RC_ST_STOPPED,
} rc_status_t;

/* Emote dentro del texto: bytes [start, start+len) del texto UTF-8 */
typedef struct {
	size_t start, len;
	char *url;
} rc_emote_t;

typedef struct {
	rc_platform_t platform;
	rc_event_t kind;
	const char *channel;  /* canal configurado (sin #/@) */
	char *id;             /* id del mensaje en la plataforma */
	char *user;           /* nombre visible */
	char *user_id;
	char *color;          /* #RRGGBB o NULL */
	char *text;           /* UTF-8 */
	uint32_t flags;       /* RC_F_* */
	int sub_months;
	double amount;        /* bits, monedas, importe... */
	char *amount_text;    /* "5,00 €", "100 bits", "Rosa x5" */
	char *target_id;      /* moderacion */
	rc_emote_t *emotes;
	size_t num_emotes;
	rc_status_t status;   /* solo en RC_EV_STATUS */
	char *status_text;
} rc_msg_t;

const char *rc_platform_name(rc_platform_t p);
void rc_msg_free(rc_msg_t *m); /* libera los campos (no la estructura) */
void rc_msg_add_emote(rc_msg_t *m, size_t start, size_t len, const char *url);

/* Recibe cada mensaje desde el hilo del conector: copiar lo que haga falta,
 * no llamar a OBS desde aqui con candados propios cogidos. */
typedef void (*rc_msg_cb)(void *data, const rc_msg_t *msg);

typedef struct rc_conn rc_conn_t;

/* Arranca un conector en su propio hilo. channel: nombre del canal
 * (Twitch/Kick: usuario; YouTube: @handle, URL o id de video; TikTok: @usuario). */
rc_conn_t *rc_conn_start(rc_platform_t p, const char *channel, rc_msg_cb cb, void *data);
/* Para el conector. No espera al hilo (se libera solo al terminar). */
void rc_conn_stop(rc_conn_t *c);

#ifdef __cplusplus
}
#endif
