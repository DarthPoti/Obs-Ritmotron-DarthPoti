/* Ritmotron by DarthPoti - prueba de chat en vivo sin OBS: conecta a los
 * canales que le digas (conectores propios) y pasa cada mensaje por el nucleo
 * de Ritmotron, que dice si es normal, pregunta, mencion, evento o no cuenta.
 * Uso: chat_vivo segundos twitch:canal kick:canal youtube:@canal ...
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>
#include <util/bmem.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/dstr.h>
#include "../src/chat.h"
#include "../src/ritmo.h"

static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static struct rt_ritmo R;
static int n[RC_PLATFORM_COUNT][6]; /* no cuenta, normal, pregunta, mencion, evento, estado */
static double t_primero[RC_PLATFORM_COUNT];
static double t0;

static double ahora(void)
{
	return os_gettime_ns() / 1e9;
}

static void on_msg(void *data, const rc_msg_t *m)
{
	(void)data;
	if (m->platform >= RC_PLATFORM_COUNT)
		return;
	pthread_mutex_lock(&mtx);
	if (m->kind == RC_EV_STATUS) {
		n[m->platform][5]++;
		printf("[%s] estado: %s\n", rc_platform_name(m->platform), m->status_text ? m->status_text : "");
	} else if (m->kind == RC_EV_CHAT || m->kind == RC_EV_NOTICE || m->kind == RC_EV_PAID) {
		bool ev = m->kind != RC_EV_CHAT;
		int prio = rt_chat(&R, ahora(), rc_platform_name(m->platform), m->user ? m->user : "?",
				   m->text ? m->text : "", ev);
		n[m->platform][prio + 1]++;
		if (!t_primero[m->platform])
			t_primero[m->platform] = ahora() - t0;
		static const char *et[] = {"no cuenta", "normal", "PREGUNTA", "MENCIÓN", "EVENTO"};
		if (prio != 0)
			printf("[%s] %-9s %s: %.90s\n", rc_platform_name(m->platform), et[prio + 1], m->user ? m->user : "?",
			       m->text ? m->text : "");
	}
	fflush(stdout);
	pthread_mutex_unlock(&mtx);
}

int main(int argc, char **argv)
{
	if (argc < 3) {
		fprintf(stderr, "uso: chat_vivo segundos plataforma:canal...\n");
		return 2;
	}
	curl_global_init(CURL_GLOBAL_DEFAULT);
	rt_init(&R);
	t0 = ahora();
	rt_empezar(&R, t0);
	rc_conn_t *c[16] = {0};
	int nc = 0;
	struct dstr cuentas = {0};
	for (int i = 2; i < argc && nc < 16; i++) {
		char *sep = strchr(argv[i], ':');
		if (!sep)
			continue;
		*sep = 0;
		rc_platform_t p = !strcmp(argv[i], "twitch") ? RC_TWITCH : !strcmp(argv[i], "kick") ? RC_KICK : RC_YOUTUBE;
		/* el propio canal es «tu cuenta» y su nombre cuenta como mencion */
		dstr_catf(&cuentas, "%s,", sep + 1 + (sep[1] == '@'));
		c[nc++] = rc_conn_start(p, sep + 1, on_msg, NULL);
	}
	pthread_mutex_lock(&mtx);
	rt_set_cuentas(&R, cuentas.array);
	pthread_mutex_unlock(&mtx);
	os_sleep_ms((uint32_t)atoi(argv[1]) * 1000);
	double ts = ahora();
	for (int i = 0; i < nc; i++)
		rc_conn_stop(c[i]);
	printf("parar las conexiones: %.1f ms\n", (ahora() - ts) * 1000);
	pthread_mutex_lock(&mtx);
	for (int p = 0; p < RC_PLATFORM_COUNT; p++) {
		int tot = n[p][0] + n[p][1] + n[p][2] + n[p][3] + n[p][4];
		if (!tot && !n[p][5])
			continue;
		printf("RESUMEN %s: %d mensajes (primero a %.1f s) · no cuentan %d · normales %d · preguntas %d · "
		       "menciones %d · eventos %d\n",
		       rc_platform_name((rc_platform_t)p), tot, t_primero[p], n[p][0], n[p][1], n[p][2], n[p][3], n[p][4]);
	}
	pthread_mutex_unlock(&mtx);
	os_sleep_ms(300);
	return 0;
}
