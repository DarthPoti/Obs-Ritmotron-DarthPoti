/* Ritmotron by DarthPoti - chat de Kick (WebSocket publico de su web, solo lectura)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Kick no tiene WebSocket oficial para leer el chat sin servidor propio:
 * se usa la misma conexion de invitado (Centrifugo) que abre kick.com en el
 * navegador, solo lectura y sin cuenta. No es oficial y puede cambiar: el
 * usuario lo ve avisado en la interfaz. */
#include "conn-internal.h"
#include "http.h"
#include "version.h"
#include <obs-data.h>
#include <util/bmem.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

#define KICK_API "https://web.kick.com/api/v1/realtime"
#define KICK_WS_DEFAULT "wss://realtime.us-east-1.platform.kick.com/connection/websocket"
#define KICK_HEADERS "Content-Type: application/json\r\nAccept: application/json\r\nUser-Agent: " RC_BROWSER_UA

/* "micanal#123456" permite dar el id del chat a mano si la consulta falla */
static long long kick_chatroom_id(rc_conn_t *c, char *slug, size_t slen, char *err, size_t errlen)
{
	const char *hash = strchr(c->channel, '#');
	size_t n = 0;
	for (const char *p = c->channel; *p && p != hash && n < slen - 1; p++)
		if (*p != '@' && *p != ' ')
			slug[n++] = (char)tolower((unsigned char)*p);
	slug[n] = 0;
	if (hash)
		return atoll(hash + 1);
	struct dstr url = {0};
	dstr_printf(&url, "https://kick.com/api/v2/channels/%s", slug);
	long status = 0;
	char *body = rc_http("GET", url.array, "Accept: application/json\r\nUser-Agent: " RC_BROWSER_UA, NULL, &status);
	dstr_free(&url);
	long long id = 0;
	if (status == 404) {
		snprintf(err, errlen, "El canal de Kick no existe");
	} else if (status != 200 || !body) {
		snprintf(err, errlen, "Kick no respondio (HTTP %ld). Puedes poner el canal como canal#ID", status);
	} else {
		obs_data_t *d = obs_data_create_from_json(body);
		obs_data_t *room = d ? obs_data_get_obj(d, "chatroom") : NULL;
		if (room)
			id = obs_data_get_int(room, "id");
		obs_data_release(room);
		obs_data_release(d);
		if (!id)
			snprintf(err, errlen, "Respuesta de Kick sin id de chat");
	}
	bfree(body);
	return id;
}

/* [emote:37226:KEKW] -> emote con imagen; el texto se queda con el nombre */
static void parse_kick_text(rc_msg_t *m, const char *content)
{
	struct dstr out = {0};
	dstr_init(&out);
	const char *p = content;
	while (*p) {
		if (strncmp(p, "[emote:", 7) == 0) {
			const char *idb = p + 7;
			const char *c1 = strchr(idb, ':');
			const char *close = c1 ? strchr(c1, ']') : NULL;
			if (c1 && close) {
				char id[32];
				size_t il = (size_t)(c1 - idb);
				if (il < sizeof(id)) {
					memcpy(id, idb, il);
					id[il] = 0;
					size_t start = out.len;
					dstr_ncat(&out, c1 + 1, (size_t)(close - c1 - 1));
					char url[160];
					snprintf(url, sizeof(url), "https://files.kick.com/emotes/%s/fullsize", id);
					rc_msg_add_emote(m, start, out.len - start, url);
					p = close + 1;
					continue;
				}
			}
		}
		dstr_ncat(&out, p, 1);
		p++;
	}
	m->text = out.array ? out.array : bstrdup("");
}

static void handle_chat(rc_conn_t *c, obs_data_t *d)
{
	rc_msg_t m = {0};
	m.kind = RC_EV_CHAT;
	m.id = bstrdup(obs_data_get_string(d, "id"));
	obs_data_t *sender = obs_data_get_obj(d, "sender");
	if (sender) {
		m.user = bstrdup(obs_data_get_string(sender, "username"));
		char uid[32];
		snprintf(uid, sizeof(uid), "%lld", obs_data_get_int(sender, "id"));
		m.user_id = bstrdup(uid);
		obs_data_t *ident = obs_data_get_obj(sender, "identity");
		if (ident) {
			const char *col = obs_data_get_string(ident, "color");
			if (col && *col)
				m.color = bstrdup(col);
			obs_data_array_t *badges = obs_data_get_array(ident, "badges");
			size_t nb = obs_data_array_count(badges);
			for (size_t i = 0; i < nb; i++) {
				obs_data_t *b = obs_data_array_item(badges, i);
				const char *t = obs_data_get_string(b, "type");
				if (!strcmp(t, "broadcaster"))
					m.flags |= RC_F_OWNER;
				else if (!strcmp(t, "moderator"))
					m.flags |= RC_F_MOD;
				else if (!strcmp(t, "vip") || !strcmp(t, "og"))
					m.flags |= RC_F_VIP;
				else if (!strcmp(t, "subscriber") || !strcmp(t, "founder")) {
					m.flags |= RC_F_SUB;
					m.sub_months = (int)obs_data_get_int(b, "count");
				} else if (!strcmp(t, "verified"))
					m.flags |= RC_F_VERIFIED;
				obs_data_release(b);
			}
			obs_data_array_release(badges);
			badges = obs_data_get_array(ident, "badges_v2");
			nb = obs_data_array_count(badges);
			for (size_t i = 0; i < nb; i++) {
				obs_data_t *b = obs_data_array_item(badges, i);
				const char *t = obs_data_get_string(b, "name");
				if (!strcmp(t, "broadcaster"))
					m.flags |= RC_F_OWNER;
				else if (!strcmp(t, "moderator"))
					m.flags |= RC_F_MOD;
				else if (!strcmp(t, "vip") || !strcmp(t, "og"))
					m.flags |= RC_F_VIP;
				else if (!strncmp(t, "subscriber", 10) || !strcmp(t, "founder"))
					m.flags |= RC_F_SUB;
				else if (!strcmp(t, "verified"))
					m.flags |= RC_F_VERIFIED;
				obs_data_release(b);
			}
			obs_data_array_release(badges);
			obs_data_release(ident);
		}
		obs_data_release(sender);
	}
	parse_kick_text(&m, obs_data_get_string(d, "content"));
	rc_conn_emit(c, &m);
	rc_msg_free(&m);
}

static void handle_event(rc_conn_t *c, const char *event, const char *data_json)
{
	obs_data_t *d = data_json && *data_json == '{' ? obs_data_create_from_json(data_json) : NULL;
	if (!d)
		return;
	if (strstr(event, "ChatMessageEvent")) {
		handle_chat(c, d);
	} else if (strstr(event, "MessageDeletedEvent")) {
		rc_msg_t m = {0};
		m.kind = RC_EV_DELETE_MSG;
		obs_data_t *msg = obs_data_get_obj(d, "message");
		m.target_id = bstrdup(msg ? obs_data_get_string(msg, "id") : "");
		obs_data_release(msg);
		rc_conn_emit(c, &m);
		rc_msg_free(&m);
	} else if (strstr(event, "UserBannedEvent")) {
		rc_msg_t m = {0};
		m.kind = RC_EV_DELETE_USER;
		obs_data_t *u = obs_data_get_obj(d, "user");
		char uid[32];
		snprintf(uid, sizeof(uid), "%lld", u ? obs_data_get_int(u, "id") : 0LL);
		m.target_id = bstrdup(uid);
		obs_data_release(u);
		rc_conn_emit(c, &m);
		rc_msg_free(&m);
	} else if (strstr(event, "ChatroomClearEvent")) {
		rc_msg_t m = {0};
		m.kind = RC_EV_CLEAR;
		rc_conn_emit(c, &m);
		rc_msg_free(&m);
	} else if (strstr(event, "SubscriptionEvent") || strstr(event, "GiftedSubscriptionsEvent") ||
		   strstr(event, "StreamHostEvent") || strstr(event, "KicksGifted")) {
		/* En fase 0 se pasan como aviso con el nombre del evento; la 1.0 los redacta */
		rc_msg_t m = {0};
		m.kind = strstr(event, "Kicks") ? RC_EV_PAID : RC_EV_NOTICE;
		m.status_text = bstrdup(event);
		m.user = bstrdup(obs_data_get_string(d, "username"));
		rc_conn_emit(c, &m);
		rc_msg_free(&m);
	}
	obs_data_release(d);
}

/* Pide a Kick la direccion del WebSocket y un permiso de invitado (caduca a los 45 min) */
static bool kick_guest(char **url, char **token, char *err, size_t errlen)
{
	char body[128];
	snprintf(body, sizeof(body), "{\"client_id\":\"ritmotron-%08x\"}", (unsigned)(os_gettime_ns() & 0xffffffff));
	long status = 0;
	char *resp = rc_http("POST", KICK_API "/auth/connection", KICK_HEADERS, body, &status);
	obs_data_t *d = resp && status == 200 ? obs_data_create_from_json(resp) : NULL;
	obs_data_t *data = d ? obs_data_get_obj(d, "data") : NULL;
	const char *tok = data ? obs_data_get_string(data, "token") : "";
	*token = *tok ? bstrdup(tok) : NULL;
	obs_data_release(data);
	obs_data_release(d);
	bfree(resp);
	if (!*token) {
		snprintf(err, errlen, "Kick no dio permiso de invitado (HTTP %ld)", status);
		return false;
	}
	/* Direccion del servidor (si falla, la conocida) */
	snprintf(body, sizeof(body),
		 "{\"client\":{\"id\":null,\"type\":\"web\"},\"capabilities\":{\"accepted_providers\":[{\"provider\":\"centrifugo\"}]}}");
	resp = rc_http("POST", KICK_API "/connection", KICK_HEADERS, body, &status);
	char *u = resp ? rc_extract_between(resp, "\"url\":\"", '"') : NULL;
	bfree(resp);
	*url = u && strncmp(u, "wss://", 6) == 0 ? u : (bfree(u), bstrdup(KICK_WS_DEFAULT));
	return true;
}

static void kick_handle_frame(rc_conn_t *c, rc_ws_t *ws, long long room, const char *json, bool *connected)
{
	if (!strcmp(json, "{}")) { /* ping del servidor */
		rc_ws_send_text(ws, "{}");
		return;
	}
	obs_data_t *d = obs_data_create_from_json(json);
	if (!d)
		return;
	obs_data_t *conn = obs_data_get_obj(d, "connect");
	obs_data_t *push = obs_data_get_obj(d, "push");
	obs_data_t *error = obs_data_get_obj(d, "error");
	if (conn && !*connected) {
		*connected = true;
		struct dstr sub = {0};
		dstr_printf(&sub, "{\"id\":2,\"subscribe\":{\"channel\":\"chatrooms.%lld.v2\"}}", room);
		rc_ws_send_text(ws, sub.array);
		dstr_printf(&sub, "{\"id\":3,\"subscribe\":{\"channel\":\"chatroom_%lld\"}}", room);
		rc_ws_send_text(ws, sub.array);
		dstr_free(&sub);
	} else if (obs_data_get_int(d, "id") == 2 && obs_data_has_user_value(d, "subscribe")) {
		rc_conn_status(c, RC_ST_CONNECTED, "Conectado");
	} else if (error) {
		rc_conn_status(c, RC_ST_ERROR, obs_data_get_string(error, "message"));
	} else if (push) {
		obs_data_t *pub = obs_data_get_obj(push, "pub");
		obs_data_t *pd = pub ? obs_data_get_obj(pub, "data") : NULL;
		if (pd)
			handle_event(c, obs_data_get_string(pd, "event"), obs_data_get_string(pd, "data"));
		obs_data_release(pd);
		obs_data_release(pub);
	}
	obs_data_release(error);
	obs_data_release(push);
	obs_data_release(conn);
	obs_data_release(d);
}

void rc_run_kick(rc_conn_t *c)
{
	char slug[128], err[256] = "";
	int backoff = 2000;
	long long room = 0;
	while (!rc_conn_stopping(c) && !room) {
		rc_conn_status(c, RC_ST_CONNECTING, "Buscando el canal");
		room = kick_chatroom_id(c, slug, sizeof(slug), err, sizeof(err));
		if (!room) {
			rc_conn_status(c, RC_ST_ERROR, err);
			if (!rc_conn_sleep(c, 60000))
				break;
		}
	}
	while (!rc_conn_stopping(c)) {
		rc_conn_status(c, RC_ST_CONNECTING, "Conectando");
		char *url = NULL, *token = NULL;
		rc_ws_t *ws = NULL;
		if (kick_guest(&url, &token, err, sizeof(err)))
			ws = rc_ws_connect(url, err, sizeof(err));
		bfree(url);
		if (!ws) {
			bfree(token);
			rc_conn_status(c, RC_ST_ERROR, err);
			if (!rc_conn_sleep(c, backoff))
				break;
			backoff = backoff < 60000 ? backoff * 2 : 60000;
			continue;
		}
		rc_conn_set_ws(c, ws);
		struct dstr hello = {0};
		dstr_printf(&hello, "{\"id\":1,\"connect\":{\"token\":\"%s\",\"name\":\"js\"}}", token);
		rc_ws_send_text(ws, hello.array);
		dstr_free(&hello);
		bfree(token);
		bool connected = false;
		uint64_t start = os_gettime_ns(), last = start;
		while (!rc_conn_stopping(c)) {
			char *msg = NULL;
			int r = rc_ws_recv(ws, &msg, NULL, 1000);
			if (r < 0)
				break;
			uint64_t now = os_gettime_ns();
			/* Sin noticias en 60 s (el servidor hace ping cada 25 s) o el permiso
			 * de invitado va a caducar (45 min): conexion nueva */
			if (r == 0) {
				if (now - last > 60000000000ULL || now - start > 2400000000000ULL)
					break;
				continue;
			}
			last = now;
			backoff = 2000;
			/* Centrifugo puede juntar varios JSON separados por saltos de linea */
			char *save = NULL;
			for (char *line = strtok_r(msg, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
				kick_handle_frame(c, ws, room, line, &connected);
			bfree(msg);
			if (now - start > 2400000000000ULL)
				break;
		}
		rc_conn_set_ws(c, NULL);
		rc_ws_close(ws);
		if (!rc_conn_stopping(c)) {
			rc_conn_status(c, RC_ST_CONNECTING, "Reconectando");
			if (!rc_conn_sleep(c, backoff))
				break;
			backoff = backoff < 60000 ? backoff * 2 : 60000;
		}
	}
	rc_conn_status(c, RC_ST_STOPPED, "Parado");
}
