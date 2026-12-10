/* Ritmotron by DarthPoti - nucleo (C puro, sin OBS)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "ritmo.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- detector de voz ----------
 * Nivel RMS por bloque contra un umbral. En automatico, el umbral va 14 dB
 * por encima del ruido de fondo, que es el nivel mas bajo de los ultimos 6 s
 * (medido en trozos de 0,1 s). Al hablar siempre hay huecos entre frases que
 * bajan al ruido de fondo; un ruido constante (ventilador, aire) no los tiene
 * y en unos segundos pasa a ser el nuevo fondo. Para empezar a contar como voz
 * hacen falta 0,15 s de bloques por encima en poco tiempo (un clic de teclado
 * o un golpe no bastan) y se deja de hablar tras 0,7 s seguidos por debajo. */
#define VAD_SOBRE_SUELO 14.0
#define VAD_UMBRAL_MIN -62.0 /* nunca mas bajo: micro con supresor de ruido (silencio digital) */
#define VAD_UMBRAL_MAX -24.0 /* nunca mas alto: ruido muy fuerte */
#define VAD_ARRANQUE 0.15
#define VAD_COLA 0.7

/* bots habituales: sus mensajes no cuentan */
static const char *BOTS = ",nightbot,streamelements,streamlabs,moobot,fossabot,wizebot,sery_bot,botisimo,"
			  "soundalerts,kofistreambot,commanderroot,streamstickers,pokemoncommunitygame,blerp,"
			  "frostytoolsdotcom,lumiastream,tangiabot,own3d,creatisbot,botrix,kickbot,";

void rt_cfg_defecto(struct rt_cfg *c)
{
	memset(c, 0, sizeof(*c));
	c->avisar_silencio = true;
	c->silencio_s = 75.0;
	c->repetir_s = 60.0;
	c->umbral_db = 0.0;
	c->avisar_chat = true;
	c->chat_espera_s = 45.0;
	c->chat_prio_espera_s = 25.0;
	c->habla_atiende_s = 2.5;
	c->habla_atiende_prio_s = 6.0;
	c->modo_voz = false;
	c->caduca_s = 300.0;
	c->pausa_chat_s = 20.0;
	c->espera_recordatorio_s = 30.0;
}

static char *dup_str(const char *s)
{
	size_t n = strlen(s ? s : "");
	char *r = malloc(n + 1);
	if (r)
		memcpy(r, s ? s : "", n + 1);
	return r;
}

/* «a, b ,c» -> ",a,b,c," normalizado (cada elemento con rt_normaliza) */
static char *lista_csv(const char *lista, const char *extra)
{
	size_t cap = strlen(lista ? lista : "") * 2 + strlen(extra ? extra : "") + 8;
	char *out = malloc(cap);
	if (!out)
		return NULL;
	strcpy(out, ",");
	const char *fuentes[2] = {extra, lista};
	for (int f = 0; f < 2; f++) {
		const char *p = fuentes[f] ? fuentes[f] : "";
		while (*p) {
			size_t n = strcspn(p, ",;\n\r");
			char trozo[128], norm[128];
			snprintf(trozo, sizeof(trozo), "%.*s", (int)(n < 127 ? n : 127), p);
			rt_normaliza(trozo, norm, sizeof(norm));
			if (norm[0] && strlen(out) + strlen(norm) + 2 < cap) {
				char key[132];
				snprintf(key, sizeof(key), ",%s,", norm);
				if (!strstr(out, key)) {
					strcat(out, norm);
					strcat(out, ",");
				}
			}
			p += n;
			while (*p == ',' || *p == ';' || *p == '\n' || *p == '\r')
				p++;
		}
	}
	return out;
}

static bool en_csv(const char *csv, const char *norm)
{
	if (!csv || !norm || !norm[0])
		return false;
	char key[160];
	snprintf(key, sizeof(key), ",%s,", norm);
	return strstr(csv, key) != NULL;
}

void rt_init(struct rt_ritmo *r)
{
	memset(r, 0, sizeof(*r));
	rt_cfg_defecto(&r->cfg);
	r->nombres = dup_str(",");
	r->cuentas = dup_str(",");
	r->ignorar = dup_str(BOTS);
	r->suelo_db = -60.0;
	r->umbral_actual = -50.0;
	r->nivel_db = -90.0;
}

void rt_free(struct rt_ritmo *r)
{
	free(r->msgs);
	free(r->nombres);
	free(r->cuentas);
	free(r->ignorar);
	memset(r, 0, sizeof(*r));
}

void rt_set_nombres(struct rt_ritmo *r, const char *lista)
{
	free(r->nombres);
	r->nombres = lista_csv(lista, NULL);
}

void rt_set_cuentas(struct rt_ritmo *r, const char *lista)
{
	free(r->cuentas);
	r->cuentas = lista_csv(lista, NULL);
}

void rt_set_ignorar(struct rt_ritmo *r, const char *lista)
{
	free(r->ignorar);
	r->ignorar = lista_csv(lista, BOTS);
}

int rt_set_recordatorios(struct rt_ritmo *r, const char *texto)
{
	struct rt_recordatorio nuevo[RT_REC_MAX];
	int n = 0;
	const char *p = texto ? texto : "";
	while (*p && n < RT_REC_MAX) {
		size_t len = strcspn(p, "\n\r");
		char linea[256];
		snprintf(linea, sizeof(linea), "%.*s", (int)(len < 255 ? len : 255), p);
		p += len;
		while (*p == '\n' || *p == '\r')
			p++;
		char *l = linea;
		while (*l == ' ' || *l == '\t')
			l++;
		if (*l == '#' || !isdigit((unsigned char)*l))
			continue;
		int min = atoi(l);
		while (isdigit((unsigned char)*l))
			l++;
		while (*l == ' ' || *l == '\t' || *l == '|' || *l == ':' || *l == '-' || *l == ',')
			l++;
		/* «45 min | Bebe agua» */
		if (strncmp(l, "min", 3) == 0) {
			l += 3;
			while (*l && *l != ' ' && *l != '|' && *l != ':')
				l++;
			while (*l == ' ' || *l == '\t' || *l == '|' || *l == ':' || *l == '-')
				l++;
		}
		size_t tl = strlen(l);
		while (tl && (l[tl - 1] == ' ' || l[tl - 1] == '\t'))
			l[--tl] = 0;
		if (min < 1 || min > 600 || !*l)
			continue;
		memset(&nuevo[n], 0, sizeof(nuevo[n]));
		nuevo[n].minutos = min;
		snprintf(nuevo[n].texto, sizeof(nuevo[n].texto), "%.159s", l);
		/* si ya existia igual, conserva cuantas veces ha sonado */
		for (int i = 0; i < r->n_rec; i++)
			if (r->rec[i].minutos == min && strcmp(r->rec[i].texto, nuevo[n].texto) == 0) {
				nuevo[n].veces = r->rec[i].veces;
				nuevo[n].esperando = r->rec[i].esperando;
			}
		n++;
	}
	memcpy(r->rec, nuevo, sizeof(nuevo[0]) * (size_t)n);
	r->n_rec = n;
	return n;
}

/* ---------- vigilancia ---------- */

static int minuto(const struct rt_ritmo *r, double t)
{
	if (!r->vigilando || t < r->t_inicio)
		return -1;
	int m = (int)((t - r->t_inicio) / 60.0);
	return m < RT_MIN_MAX ? m : RT_MIN_MAX - 1;
}

static void marca_minuto(struct rt_ritmo *r, double t)
{
	int m = minuto(r, t);
	if (m >= 0 && m + 1 > r->min_n)
		r->min_n = m + 1;
}

void rt_empezar(struct rt_ritmo *r, double t)
{
	r->vigilando = true;
	r->pausado = false;
	r->t_inicio = t;
	r->t_fin = 0;
	r->silencio_desde = t;
	r->silencio_avisos = 0;
	r->ultimo_aviso_silencio = 0;
	r->ultimo_aviso_chat = -1e9;
	r->n_msgs = 0;
	r->habla_total = 0;
	r->silencios_largos = 0;
	memset(r->top, 0, sizeof(r->top));
	r->msgs_total = r->reacciones = r->prio_total = r->prio_sin = 0;
	memset(r->at, 0, sizeof(r->at));
	r->n_sin_lista = 0;
	memset(r->avisos, 0, sizeof(r->avisos));
	memset(r->min_habla, 0, sizeof(r->min_habla));
	memset(r->min_msgs, 0, sizeof(r->min_msgs));
	memset(r->min_avisos, 0, sizeof(r->min_avisos));
	r->min_n = 0;
	for (int i = 0; i < r->n_rec; i++) {
		r->rec[i].veces = 0;
		r->rec[i].esperando = 0;
	}
	r->version_apodos++;
}

/* cierra un silencio: estadistica de silencios largos */
static void cierra_silencio(struct rt_ritmo *r, double fin)
{
	if (!r->vigilando)
		return;
	double d = fin - r->silencio_desde;
	if (d < r->cfg.silencio_s || r->cfg.silencio_s <= 0)
		return;
	r->silencios_largos++;
	struct rt_tramo nuevo = {r->silencio_desde - r->t_inicio, d};
	for (int i = 0; i < RT_TOP; i++) {
		if (nuevo.dur > r->top[i].dur) {
			struct rt_tramo tmp = r->top[i];
			r->top[i] = nuevo;
			nuevo = tmp;
		}
	}
}

static void apunta_sin_atender(struct rt_ritmo *r, const struct rt_msg *m)
{
	r->at[RT_AT_CADUCA]++;
	if (m->prio == RT_P_NORMAL)
		return;
	r->prio_sin++;
	if (r->n_sin_lista < RT_SIN_LISTA) {
		int s = (int)(m->t - r->t_inicio);
		snprintf(r->sin_lista[r->n_sin_lista++], sizeof(r->sin_lista[0]), "%02d:%02d:%02d %s (%s): %s", s / 3600,
			 s / 60 % 60, s % 60, m->user, m->plat, m->texto);
	}
}

void rt_terminar(struct rt_ritmo *r, double t)
{
	if (!r->vigilando)
		return;
	if (!r->hablando && !r->pausado)
		cierra_silencio(r, t);
	for (size_t i = 0; i < r->n_msgs; i++)
		apunta_sin_atender(r, &r->msgs[i]);
	r->n_msgs = 0;
	marca_minuto(r, t);
	r->t_fin = t;
	r->vigilando = false;
	r->version_apodos++;
}

void rt_pausar(struct rt_ritmo *r, double t, bool pausa)
{
	if (pausa == r->pausado)
		return;
	if (pausa && !r->hablando)
		cierra_silencio(r, t);
	r->pausado = pausa;
	/* al volver se empieza a contar el silencio de cero */
	r->silencio_desde = t;
	r->silencio_avisos = 0;
}

/* ---------- audio ---------- */

static void quita_atendidos(struct rt_ritmo *r)
{
	size_t o = 0;
	bool cambio = false;
	for (size_t i = 0; i < r->n_msgs; i++) {
		if (r->msgs[i].atendido == RT_AT_NO)
			r->msgs[o++] = r->msgs[i];
		else
			cambio = true;
	}
	r->n_msgs = o;
	if (cambio)
		r->version_apodos++;
}

static void atiende(struct rt_ritmo *r, struct rt_msg *m, int como)
{
	if (m->atendido != RT_AT_NO)
		return;
	m->atendido = como;
	if (como == RT_AT_CADUCA)
		apunta_sin_atender(r, m);
	else
		r->at[como]++;
}

void rt_audio(struct rt_ritmo *r, double t, double db, double dur)
{
	if (dur <= 0)
		return;
	if (!(db > -200.0))
		db = -200.0; /* NaN o -inf */
	r->nivel_db = db;

	/* ruido de fondo: minimo de los ultimos RT_SUELO_HUECOS trozos de 0,1 s */
	r->trozo_e += pow(10.0, db / 10.0) * dur;
	r->trozo_t += dur;
	if (r->trozo_t >= 0.1) {
		double e = r->trozo_e / r->trozo_t;
		double tdb = e > 1e-20 ? 10.0 * log10(e) : -200.0;
		if (tdb < -90)
			tdb = -90;
		r->suelo_hist[r->suelo_pos++ % RT_SUELO_HUECOS] = tdb;
		if (r->suelo_n < RT_SUELO_HUECOS)
			r->suelo_n++;
		double m = 0;
		for (int i = 0; i < r->suelo_n; i++)
			if (i == 0 || r->suelo_hist[i] < m)
				m = r->suelo_hist[i];
		r->suelo_db = m;
		r->suelo_ok = true;
		r->trozo_e = r->trozo_t = 0;
	}
	if (!r->suelo_ok)
		r->suelo_db = db < -90 ? -90 : db;
	double umbral = r->cfg.umbral_db < 0 ? r->cfg.umbral_db : r->suelo_db + VAD_SOBRE_SUELO;
	if (r->cfg.umbral_db >= 0) {
		if (umbral < VAD_UMBRAL_MIN)
			umbral = VAD_UMBRAL_MIN;
		if (umbral > VAD_UMBRAL_MAX)
			umbral = VAD_UMBRAL_MAX;
	}
	r->umbral_actual = umbral;

	bool activo = db > umbral;
	if (activo) {
		r->acc += dur;
		r->ultimo_activo = t;
	} else {
		r->acc -= dur * 0.5;
	}
	if (r->acc < 0)
		r->acc = 0;
	if (r->acc > VAD_ARRANQUE * 2)
		r->acc = VAD_ARRANQUE * 2;

	if (!r->hablando && r->acc >= VAD_ARRANQUE) {
		r->hablando = true;
		/* la voz empezo un poco antes de llegar al arranque */
		r->inicio_tramo = t - VAD_ARRANQUE;
		if (!r->pausado)
			cierra_silencio(r, r->inicio_tramo);
		r->silencio_avisos = 0;
	} else if (r->hablando && t - r->ultimo_activo >= VAD_COLA) {
		r->hablando = false;
		r->acc = 0;
		r->ultima_voz = r->ultimo_activo;
		r->silencio_desde = r->ultima_voz;
	}

	if (!r->hablando || !r->vigilando)
		return;
	r->silencio_desde = t;
	r->habla_total += dur;
	int m = minuto(r, t);
	if (m >= 0) {
		r->min_habla[m] += (float)dur;
		marca_minuto(r, t);
	}
	/* tu voz cuenta para los mensajes que ya estaban */
	bool alguno = false;
	for (size_t i = 0; i < r->n_msgs; i++) {
		struct rt_msg *ms = &r->msgs[i];
		if (ms->atendido || ms->t > t)
			continue;
		ms->habla += dur;
		bool prio = ms->prio != RT_P_NORMAL;
		if (prio && r->cfg.modo_voz && ms->nombrable)
			continue; /* con voz hay que nombrarle (si el modelo conoce su nombre) */
		double hace_falta = prio ? r->cfg.habla_atiende_prio_s : r->cfg.habla_atiende_s;
		if (ms->habla >= hace_falta) {
			atiende(r, ms, RT_AT_HABLA);
			alguno = true;
		}
	}
	if (alguno)
		quita_atendidos(r);
}

/* ---------- chat ---------- */

static const char *PREGUNTA_INICIO[] = {"como",    "cuando",  "donde",  "cual",   "cuales",  "quien",  "quienes",
					"cuanto",  "cuanta",  "cuantos", "cuantas", "por que", "alguien", "sabes",
					"puedes",  "podrias", "vas a",   "tienes",  "has",     "hay",     "what",
					"how",     "why",     "when",    "where",   "who",     "which",   "can you",
					"do you",  "did you", "are you", "is it",   "will you", NULL};

bool rt_es_pregunta(const char *texto)
{
	if (!texto)
		return false;
	if (strchr(texto, '?') || strstr(texto, "\xC2\xBF")) /* ¿ */
		return true;
	char n[256];
	rt_normaliza(texto, n, sizeof(n));
	for (int i = 0; PREGUNTA_INICIO[i]; i++) {
		size_t l = strlen(PREGUNTA_INICIO[i]);
		if (strncmp(n, PREGUNTA_INICIO[i], l) == 0 && (n[l] == ' ' || n[l] == 0) && strlen(n) > l + 3)
			return true;
	}
	return false;
}

static const char *REACCIONES = ",jaja,jajaja,jajajaja,jeje,jejeje,haha,hahaha,lol,lmao,xd,xdd,xddd,gg,ggs,f,kekw,lul,"
				"lulw,pog,pogchamp,poggers,omg,wow,ole,buah,uff,ufff,ez,nice,w,l,o7,hype,";

static bool palabra_reaccion(const char *w)
{
	size_t l = strlen(w);
	if (l == 0)
		return true;
	if (en_csv(REACCIONES, w))
		return true;
	/* jajaja, jejeje, hahaha, xddddd, aaaa... */
	bool risa = l >= 4;
	for (size_t i = 0; i < l && risa; i++)
		if (!strchr("jahe", w[i]))
			risa = false;
	if (risa)
		return true;
	bool xd = w[0] == 'x';
	for (size_t i = 1; i < l && xd; i++)
		if (w[i] != 'd')
			xd = false;
	if (xd && l >= 2)
		return true;
	return false;
}

bool rt_es_reaccion(const char *texto)
{
	char n[256];
	rt_normaliza(texto, n, sizeof(n));
	if (strlen(n) < 2)
		return true; /* solo emojis o un signo */
	char *save = NULL;
	for (char *w = strtok_r(n, " ", &save); w; w = strtok_r(NULL, " ", &save))
		if (!palabra_reaccion(w))
			return false;
	return true;
}

/* busca la palabra (o varias seguidas) en el texto normalizado, entera */
static bool contiene_palabra(const char *n, const char *w)
{
	size_t l = strlen(w);
	if (!l)
		return false;
	for (const char *p = strstr(n, w); p; p = strstr(p + 1, w)) {
		bool ini = p == n || p[-1] == ' ';
		bool fin = p[l] == 0 || p[l] == ' ';
		if (ini && fin)
			return true;
	}
	return false;
}

static bool menciona_lista(const char *n, const char *csv)
{
	const char *p = csv ? csv : "";
	while (*p) {
		while (*p == ',')
			p++;
		size_t l = strcspn(p, ",");
		if (!l)
			break;
		char w[128];
		snprintf(w, sizeof(w), "%.*s", (int)(l < 127 ? l : 127), p);
		if (contiene_palabra(n, w))
			return true;
		p += l;
	}
	return false;
}

bool rt_es_mencion(const struct rt_ritmo *r, const char *texto)
{
	char n[256];
	rt_normaliza(texto, n, sizeof(n));
	return menciona_lista(n, r->nombres) || menciona_lista(n, r->cuentas);
}

static struct rt_msg *nuevo_msg(struct rt_ritmo *r)
{
	if (r->n_msgs == r->cap_msgs) {
		/* tope: 400 pendientes. Si no cabe, el mas viejo sale como sin atender */
		if (r->cap_msgs >= 400) {
			apunta_sin_atender(r, &r->msgs[0]);
			memmove(r->msgs, r->msgs + 1, sizeof(r->msgs[0]) * (r->n_msgs - 1));
			r->n_msgs--;
		} else {
			size_t cap = r->cap_msgs ? r->cap_msgs * 2 : 32;
			struct rt_msg *m = realloc(r->msgs, sizeof(*m) * cap);
			if (!m)
				return NULL;
			r->msgs = m;
			r->cap_msgs = cap;
		}
	}
	struct rt_msg *m = &r->msgs[r->n_msgs++];
	memset(m, 0, sizeof(*m));
	return m;
}

/* el streamer contesta por el chat: «@luna sí» atiende a Luna */
static void contesta_por_chat(struct rt_ritmo *r, const char *texto)
{
	char n[256];
	rt_normaliza(texto, n, sizeof(n));
	bool alguno = false;
	for (size_t i = 0; i < r->n_msgs; i++) {
		struct rt_msg *m = &r->msgs[i];
		char u[80];
		rt_normaliza(m->user, u, sizeof(u));
		bool hit = strstr(texto, "@") && contiene_palabra(n, u);
		for (int a = 0; a < m->n_apodos && !hit; a++)
			hit = contiene_palabra(n, m->apodo[a]);
		if (hit) {
			atiende(r, m, RT_AT_CHAT);
			alguno = true;
		}
	}
	if (alguno)
		quita_atendidos(r);
}

int rt_chat(struct rt_ritmo *r, double t, const char *plat, const char *user, const char *texto, bool es_evento)
{
	if (!user || !*user)
		return -1;
	char un[80];
	rt_normaliza(user, un, sizeof(un));
	/* sin espacios: «Darth Poti» de YouTube = darthpoti */
	char unj[80];
	size_t k = 0;
	for (const char *c = un; *c && k + 1 < sizeof(unj); c++)
		if (*c != ' ')
			unj[k++] = *c;
	unj[k] = 0;
	if (en_csv(r->cuentas, un) || en_csv(r->cuentas, unj)) {
		contesta_por_chat(r, texto);
		return -1;
	}
	if (en_csv(r->ignorar, un) || en_csv(r->ignorar, unj))
		return -1;
	if (!r->vigilando)
		return -1;
	const char *tx = texto ? texto : "";
	while (*tx == ' ')
		tx++;
	if (*tx == '!' && !es_evento)
		return -1; /* comando: lo contesta un bot */
	r->msgs_total++;
	int mi = minuto(r, t);
	if (mi >= 0) {
		if (r->min_msgs[mi] < 65535)
			r->min_msgs[mi]++;
		marca_minuto(r, t);
	}
	int prio = RT_P_NORMAL;
	if (es_evento)
		prio = RT_P_EVENTO;
	else if (rt_es_mencion(r, tx))
		prio = RT_P_MENCION;
	else if (rt_es_pregunta(tx))
		prio = RT_P_PREGUNTA;
	if (prio == RT_P_NORMAL && rt_es_reaccion(tx)) {
		r->reacciones++;
		return -1; /* «jajaja», «gg», emojis: no hace falta contestar */
	}
	if (prio != RT_P_NORMAL)
		r->prio_total++;
	struct rt_msg *m = nuevo_msg(r);
	if (!m)
		return -1;
	snprintf(m->plat, sizeof(m->plat), "%s", plat ? plat : "");
	snprintf(m->user, sizeof(m->user), "%s", user);
	snprintf(m->texto, sizeof(m->texto), "%s", *tx ? tx : !es_evento ? "" : r->cfg.ingles ? "(sub, raid or gift)" : "(sub, raid o regalo)");
	m->t = t;
	m->prio = prio;
	char ap[RT_APODOS][RT_PAL];
	size_t na = rt_apodos_auto(user, ap, RT_APODOS);
	for (size_t i = 0; i < na; i++) {
		snprintf(m->apodo[m->n_apodos], RT_PAL, "%s", ap[i]);
		rt_fonetica(ap[i], m->fon[m->n_apodos], RT_PAL);
		m->n_apodos++;
	}
	/* nombre de YouTube con espacios: «Laura Martín» -> laura */
	if (!na && un[0]) {
		char primero[RT_PAL];
		snprintf(primero, sizeof(primero), "%.*s", (int)strcspn(un, " "), un);
		snprintf(m->apodo[0], RT_PAL, "%s", primero);
		rt_fonetica(primero, m->fon[0], RT_PAL);
		m->n_apodos = 1;
	}
	r->version_apodos++;
	return prio;
}

int rt_voz_palabra(struct rt_ritmo *r, double t, const char *palabra)
{
	(void)t;
	char f[RT_PAL];
	rt_fonetica(palabra, f, sizeof(f));
	if (strlen(f) < 2)
		return 0;
	int n = 0;
	for (size_t i = 0; i < r->n_msgs; i++) {
		struct rt_msg *m = &r->msgs[i];
		for (int a = 0; a < m->n_apodos; a++)
			if (strcmp(m->fon[a], f) == 0) {
				atiende(r, m, RT_AT_VOZ);
				n++;
				break;
			}
	}
	if (n)
		quita_atendidos(r);
	return n;
}

int rt_atender(struct rt_ritmo *r, double t, const char *user)
{
	(void)t;
	int n = 0;
	for (size_t i = 0; i < r->n_msgs; i++)
		if (!user || strcmp(r->msgs[i].user, user) == 0) {
			atiende(r, &r->msgs[i], RT_AT_BOTON);
			n++;
		}
	if (n)
		quita_atendidos(r);
	return n;
}

/* minusculas con tildes de un apodo normalizado: el modelo de voz conoce
 * las palabras con tildes («martín»); aqui no las tenemos, asi que se dan
 * las dos formas y el reconocedor se queda con la que conozca */
char *rt_apodos_pendientes(const struct rt_ritmo *r)
{
	size_t cap = 2;
	for (size_t i = 0; i < r->n_msgs; i++)
		cap += (size_t)r->msgs[i].n_apodos * (RT_PAL + 1);
	char *out = malloc(cap);
	if (!out)
		return NULL;
	out[0] = 0;
	for (size_t i = 0; i < r->n_msgs; i++)
		for (int a = 0; a < r->msgs[i].n_apodos; a++) {
			const char *w = r->msgs[i].apodo[a];
			bool repe = false;
			for (size_t j = 0; j <= i && !repe; j++)
				for (int b = 0; b < r->msgs[j].n_apodos && !repe; b++) {
					if (j == i && b >= a)
						break;
					repe = strcmp(r->msgs[j].apodo[b], w) == 0;
				}
			if (repe)
				continue;
			if (out[0])
				strcat(out, ",");
			strcat(out, w);
		}
	return out;
}

void rt_marcar_nombrables(struct rt_ritmo *r, bool (*conoce)(void *ctx, const char *w), void *ctx)
{
	for (size_t i = 0; i < r->n_msgs; i++) {
		struct rt_msg *m = &r->msgs[i];
		m->nombrable = false;
		for (int a = 0; a < m->n_apodos && !m->nombrable; a++)
			m->nombrable = conoce(ctx, m->apodo[a]);
	}
}

/* ---------- avisos ---------- */

static void aviso(struct rt_ritmo *r, double t, struct rt_aviso *out, int max, int *n, int tipo, int nivel,
		  const char *fmt, ...)
{
	if (*n >= max)
		return;
	struct rt_aviso *a = &out[(*n)++];
	a->tipo = tipo;
	a->nivel = nivel;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(a->texto, sizeof(a->texto), fmt, ap);
	va_end(ap);
	r->avisos[tipo]++;
	int m = minuto(r, t);
	if (m >= 0 && r->min_avisos[m] < 255)
		r->min_avisos[m]++;
}

static const char *nombre_prio(int prio, bool en)
{
	switch (prio) {
	case RT_P_EVENTO:
		return en ? "event" : "evento";
	case RT_P_MENCION:
		return en ? "mentions you" : "te nombra";
	case RT_P_PREGUNTA:
		return en ? "question" : "pregunta";
	default:
		return en ? "message" : "mensaje";
	}
}

int rt_tick(struct rt_ritmo *r, double t, struct rt_aviso *out, int max)
{
	int n = 0;
	if (!r->vigilando)
		return 0;

	/* caducados: sin atender */
	bool caduco = false;
	for (size_t i = 0; i < r->n_msgs; i++)
		if (t - r->msgs[i].t >= r->cfg.caduca_s) {
			atiende(r, &r->msgs[i], RT_AT_CADUCA);
			caduco = true;
		}
	if (caduco)
		quita_atendidos(r);

	if (r->pausado)
		return 0;

	/* silencio */
	const bool en = r->cfg.ingles;
	if (r->cfg.avisar_silencio && r->cfg.silencio_s > 0 && !r->hablando) {
		double s = t - r->silencio_desde;
		if (r->silencio_avisos == 0 && s >= r->cfg.silencio_s) {
			r->silencio_avisos = 1;
			r->ultimo_aviso_silencio = t;
			aviso(r, t, out, max, &n, RT_AV_SILENCIO, 1,
			       en ? "You have been quiet for %d s" : "Llevas %d s sin hablar", (int)(s + 0.5));
		} else if (r->silencio_avisos > 0 && r->cfg.repetir_s > 0 &&
			   t - r->ultimo_aviso_silencio >= r->cfg.repetir_s) {
			r->silencio_avisos++;
			r->ultimo_aviso_silencio = t;
			int min = (int)(s / 60.0), seg = (int)s % 60;
			aviso(r, t, out, max, &n, RT_AV_SILENCIO, r->silencio_avisos,
			      en ? "Still quiet: %d min %02d s" : "Sigues sin hablar: %d min %02d s", min, seg);
		}
	}

	/* chat */
	if (r->cfg.avisar_chat && t - r->ultimo_aviso_chat >= r->cfg.pausa_chat_s) {
		int nuevos = 0, prio_n = 0, total = 0;
		const struct rt_msg *top = NULL;
		for (size_t i = 0; i < r->n_msgs; i++) {
			struct rt_msg *m = &r->msgs[i];
			total++;
			if (m->avisado)
				continue;
			double espera = m->prio != RT_P_NORMAL ? r->cfg.chat_prio_espera_s : r->cfg.chat_espera_s;
			if (t - m->t < espera)
				continue;
			m->avisado = true;
			nuevos++;
			if (m->prio != RT_P_NORMAL) {
				prio_n++;
				if (!top || m->prio > top->prio)
					top = m;
			}
		}
		if (nuevos) {
			r->ultimo_aviso_chat = t;
			if (top && total > 1)
				aviso(r, t, out, max, &n, RT_AV_CHAT, 1,
				      en ? "%s (%s, %s): \"%.120s\" · %d unanswered" : "%s (%s, %s): «%.120s» · %d sin atender",
				      top->user, top->plat, nombre_prio(top->prio, en), top->texto, total);
			else if (top)
				aviso(r, t, out, max, &n, RT_AV_CHAT, 1, en ? "%s (%s, %s): \"%.120s\"" : "%s (%s, %s): «%.120s»",
				      top->user, top->plat, nombre_prio(top->prio, en), top->texto);
			else if (en)
				aviso(r, t, out, max, &n, RT_AV_CHAT, 1, "%d unanswered %s in chat", total,
				      total == 1 ? "message" : "messages");
			else
				aviso(r, t, out, max, &n, RT_AV_CHAT, 1, "%d %s sin atender en el chat", total,
				      total == 1 ? "mensaje" : "mensajes");
		}
	}

	/* recordatorios (cuentan desde que empezo el directo) */
	double vivo = t - r->t_inicio;
	for (int i = 0; i < r->n_rec; i++) {
		struct rt_recordatorio *rc = &r->rec[i];
		double toca = (double)(rc->veces + 1) * rc->minutos * 60.0;
		if (vivo < toca)
			continue;
		if (rc->esperando <= 0)
			rc->esperando = t;
		/* no te corta a mitad de frase: espera a una pausa (como mucho 30 s) */
		if (r->hablando && t - rc->esperando < r->cfg.espera_recordatorio_s)
			continue;
		rc->veces++;
		rc->esperando = 0;
		/* si OBS estuvo parado mucho rato, no se acumulan */
		while ((double)(rc->veces + 1) * rc->minutos * 60.0 <= vivo)
			rc->veces++;
		aviso(r, t, out, max, &n, RT_AV_RECORDATORIO, 1, "%s", rc->texto);
	}
	return n;
}

/* ---------- resumen ---------- */

struct buf {
	char *p;
	size_t len, cap;
};

static void bcat(struct buf *b, const char *fmt, ...)
{
	va_list ap;
	for (;;) {
		size_t libre = b->cap - b->len;
		va_start(ap, fmt);
		int w = b->p ? vsnprintf(b->p + b->len, libre, fmt, ap) : -1;
		va_end(ap);
		if (w >= 0 && (size_t)w < libre) {
			b->len += (size_t)w;
			return;
		}
		size_t cap = b->cap ? b->cap * 2 : 1024;
		if (w >= 0 && cap < b->len + (size_t)w + 1)
			cap = b->len + (size_t)w + 256;
		char *np = realloc(b->p, cap);
		if (!np)
			return;
		b->p = np;
		b->cap = cap;
	}
}

static void hms(double s, char *out, size_t n)
{
	int x = (int)(s + 0.5);
	if (x >= 3600)
		snprintf(out, n, "%d h %02d min", x / 3600, x / 60 % 60);
	else if (x >= 60)
		snprintf(out, n, "%d min %02d s", x / 60, x % 60);
	else
		snprintf(out, n, "%d s", x);
}

char *rt_resumen_txt(const struct rt_ritmo *r, bool en)
{
	struct buf b = {0};
	double fin = r->vigilando ? (r->t_inicio + (r->min_n ? r->min_n * 60.0 : 0)) : r->t_fin;
	double dur = fin > r->t_inicio ? fin - r->t_inicio : 0;
	char a[32], c[32];
	hms(dur, a, sizeof(a));
	hms(r->habla_total, c, sizeof(c));
	int pct = dur > 0 ? (int)(100.0 * r->habla_total / dur + 0.5) : 0;
	int atendidos = r->at[RT_AT_HABLA] + r->at[RT_AT_VOZ] + r->at[RT_AT_BOTON] + r->at[RT_AT_CHAT];
	bcat(&b, en ? "Ritmotron by DarthPoti - stream summary\n\n" : "Ritmotron by DarthPoti - resumen del directo\n\n");
	bcat(&b, en ? "Length: %s\nYou talked: %s (%d %%)\n" : "Duración: %s\nHablaste: %s (%d %%)\n", a, c, pct);
	bcat(&b, en ? "Long silences (%d s or more): %d\n" : "Silencios largos (%d s o más): %d\n",
	     (int)r->cfg.silencio_s, r->silencios_largos);
	for (int i = 0; i < RT_TOP && r->top[i].dur > 0; i++) {
		char d[32];
		int s = (int)r->top[i].inicio;
		hms(r->top[i].dur, d, sizeof(d));
		bcat(&b, "  %d. %s (%s %02d:%02d:%02d)\n", i + 1, d, en ? "at" : "en el", s / 3600, s / 60 % 60, s % 60);
	}
	int nmsg = r->msgs_total - r->reacciones;
	if (en)
		bcat(&b, "\nChat: %d %s (%d quick %s not counted)\n", nmsg, nmsg == 1 ? "message" : "messages",
		     r->reacciones, r->reacciones == 1 ? "reaction" : "reactions");
	else
		bcat(&b, "\nChat: %d %s (más %d %s)\n", nmsg, nmsg == 1 ? "mensaje" : "mensajes", r->reacciones,
		     r->reacciones == 1 ? "reacción rápida que no cuenta" : "reacciones rápidas que no cuentan");
	bcat(&b,
	     en ? "  Answered: %d (talking %d, saying their name %d, button %d, in chat %d)\n"
		  "  Unanswered: %d (questions, mentions or events: %d of %d)\n"
		: "  Atendidos: %d (hablando %d, diciendo su nombre %d, botón %d, por el chat %d)\n"
		  "  Sin atender: %d (preguntas, menciones o eventos: %d de %d)\n",
	     atendidos, r->at[RT_AT_HABLA], r->at[RT_AT_VOZ], r->at[RT_AT_BOTON], r->at[RT_AT_CHAT],
	     r->at[RT_AT_CADUCA], r->prio_sin, r->prio_total);
	for (int i = 0; i < r->n_sin_lista; i++)
		bcat(&b, "  - %s\n", r->sin_lista[i]);
	bcat(&b, en ? "\nAlerts: silence %d, chat %d, reminders %d\n" : "\nAvisos: silencio %d, chat %d, recordatorios %d\n",
	     r->avisos[RT_AV_SILENCIO], r->avisos[RT_AV_CHAT], r->avisos[RT_AV_RECORDATORIO]);
	/* grafica de texto: un caracter por minuto (hasta 120 por linea) */
	if (r->min_n > 0) {
		bcat(&b, en ? "\nTalk per minute (# lots, + some, . little, _ none):\n"
			    : "\nVoz por minuto (# mucha, + algo, . poca, _ nada):\n");
		for (int m = 0; m < r->min_n; m++) {
			float h = r->min_habla[m];
			bcat(&b, "%c", h >= 30 ? '#' : h >= 12 ? '+' : h >= 2 ? '.' : '_');
			if ((m + 1) % 60 == 0 || m + 1 == r->min_n)
				bcat(&b, "\n");
		}
	}
	if (!b.p)
		return dup_str("");
	return b.p;
}

char *rt_resumen_csv(const struct rt_ritmo *r)
{
	struct buf b = {0};
	bcat(&b, "minuto,segundos_hablando,mensajes,avisos\n");
	for (int m = 0; m < r->min_n; m++)
		bcat(&b, "%d,%.1f,%u,%u\n", m, r->min_habla[m], (unsigned)r->min_msgs[m], (unsigned)r->min_avisos[m]);
	if (!b.p)
		return dup_str("");
	return b.p;
}
