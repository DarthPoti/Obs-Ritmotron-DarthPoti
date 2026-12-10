/* Ritmotron by DarthPoti - ciclo de vida de los conectores
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "conn-internal.h"
#include <util/bmem.h>
#include <util/base.h>
#include <util/platform.h>
#include <string.h>

const char *rc_platform_name(rc_platform_t p)
{
	switch (p) {
	case RC_TWITCH:
		return "Twitch";
	case RC_KICK:
		return "Kick";
	case RC_YOUTUBE:
		return "YouTube";
	case RC_TIKTOK:
		return "TikTok";
	default:
		return "?";
	}
}

void rc_msg_free(rc_msg_t *m)
{
	bfree(m->id);
	bfree(m->user);
	bfree(m->user_id);
	bfree(m->color);
	bfree(m->text);
	bfree(m->amount_text);
	bfree(m->target_id);
	bfree(m->status_text);
	for (size_t i = 0; i < m->num_emotes; i++)
		bfree(m->emotes[i].url);
	bfree(m->emotes);
	memset(m, 0, sizeof(*m));
}

void rc_msg_add_emote(rc_msg_t *m, size_t start, size_t len, const char *url)
{
	m->emotes = brealloc(m->emotes, sizeof(rc_emote_t) * (m->num_emotes + 1));
	m->emotes[m->num_emotes].start = start;
	m->emotes[m->num_emotes].len = len;
	m->emotes[m->num_emotes].url = bstrdup(url);
	m->num_emotes++;
}

char *rc_strndup(const char *s, size_t n)
{
	char *r = bmalloc(n + 1);
	memcpy(r, s, n);
	r[n] = 0;
	return r;
}

char *rc_extract_between(const char *hay, const char *prefix, char end)
{
	if (!hay)
		return NULL;
	const char *p = strstr(hay, prefix);
	if (!p)
		return NULL;
	p += strlen(prefix);
	const char *e = strchr(p, end);
	if (!e)
		return NULL;
	return rc_strndup(p, (size_t)(e - p));
}

static void conn_release(rc_conn_t *c)
{
	if (rt_atomico_restar(&c->refs) == 0) {
		pthread_mutex_destroy(&c->mtx);
		bfree(c->channel);
		bfree(c);
	}
}

void rc_conn_emit(rc_conn_t *c, rc_msg_t *m)
{
	m->platform = c->platform;
	m->channel = c->channel;
	pthread_mutex_lock(&c->mtx);
	if (!rc_conn_stopping(c) && c->cb)
		c->cb(c->data, m);
	pthread_mutex_unlock(&c->mtx);
}

void rc_conn_status(rc_conn_t *c, rc_status_t st, const char *text)
{
	rc_msg_t m = {0};
	m.kind = RC_EV_STATUS;
	m.status = st;
	m.status_text = text ? bstrdup(text) : NULL;
	blog(st == RC_ST_ERROR ? LOG_WARNING : LOG_INFO, "[Ritmotron] %s/%s: %s", rc_platform_name(c->platform),
	     c->channel, text ? text : "");
	rc_conn_emit(c, &m);
	rc_msg_free(&m);
}

bool rc_conn_sleep(rc_conn_t *c, int ms)
{
	while (ms > 0 && !rc_conn_stopping(c)) {
		int step = ms > 100 ? 100 : ms;
		os_sleep_ms(step);
		ms -= step;
	}
	return !rc_conn_stopping(c);
}

void rc_conn_set_ws(rc_conn_t *c, rc_ws_t *ws)
{
	pthread_mutex_lock(&c->mtx);
	c->ws = ws;
	if (ws && rc_conn_stopping(c))
		rc_ws_abort(ws);
	pthread_mutex_unlock(&c->mtx);
}

static void *conn_thread(void *arg)
{
	rc_conn_t *c = arg;
	os_set_thread_name("ritmotron-conn");
	switch (c->platform) {
	case RC_TWITCH:
		rc_run_twitch(c);
		break;
	case RC_KICK:
		rc_run_kick(c);
		break;
	case RC_YOUTUBE:
		rc_run_youtube(c);
		break;
	default:
		break;
	}
	conn_release(c);
	return NULL;
}

rc_conn_t *rc_conn_start(rc_platform_t p, const char *channel, rc_msg_cb cb, void *data)
{
	rc_conn_t *c = bzalloc(sizeof(*c));
	c->platform = p;
	c->channel = bstrdup(channel);
	c->cb = cb;
	c->data = data;
	c->refs = 2; /* quien lo arranca + el hilo */
	pthread_mutex_init(&c->mtx, NULL);
	pthread_t th;
	if (pthread_create(&th, NULL, conn_thread, c) != 0) {
		conn_release(c);
		conn_release(c);
		return NULL;
	}
	pthread_detach(th);
	return c;
}

void rc_conn_stop(rc_conn_t *c)
{
	if (!c)
		return;
	pthread_mutex_lock(&c->mtx);
	rt_atomico_poner(&c->stop, 1);
	c->cb = NULL;
	if (c->ws)
		rc_ws_abort(c->ws);
	pthread_mutex_unlock(&c->mtx);
	conn_release(c);
}
