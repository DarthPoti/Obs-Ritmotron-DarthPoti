/* Ritmotron by DarthPoti - utilidades de texto: normalizar, sonido en
 * espanol y apodos automaticos (C puro, sin OBS)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "texto.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- texto ---------- */

void rt_normaliza(const char *in, char *out, size_t out_size)
{
	size_t o = 0;
	bool space = true;
	if (!out_size)
		return;
	for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p && o + 1 < out_size; p++) {
		char ch = 0;
		if (*p == 0xC3 && p[1]) {
			unsigned char b = p[1] | 0x20; /* mayusculas -> minusculas */
			p++;
			switch (b) {
			case 0xA1: case 0xA0: case 0xA4: case 0xA2: ch = 'a'; break;
			case 0xA9: case 0xA8: case 0xAB: case 0xAA: ch = 'e'; break;
			case 0xAD: case 0xAC: case 0xAF: case 0xAE: ch = 'i'; break;
			case 0xB3: case 0xB2: case 0xB6: case 0xB4: ch = 'o'; break;
			case 0xBA: case 0xB9: case 0xBC: case 0xBB: ch = 'u'; break;
			case 0xB1: ch = 'n'; break;
			case 0xA7: ch = 'c'; break;
			default: ch = 0;
			}
		} else if (*p < 0x80 && isalnum(*p)) {
			ch = (char)tolower(*p);
		}
		if (ch) {
			out[o++] = ch;
			space = false;
		} else if (!space) {
			out[o++] = ' ';
			space = true;
		}
	}
	if (o && out[o - 1] == ' ')
		o--;
	out[o] = 0;
}

void rt_minusculas(const char *in, char *out, size_t out_size)
{
	size_t o = 0;
	if (!out_size)
		return;
	for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p && o + 2 < out_size; p++) {
		if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0x9E && p[1] != 0x97) {
			out[o++] = (char)*p;
			out[o++] = (char)(p[1] + 0x20); /* Á -> á, Ñ -> ñ */
			p++;
		} else if (*p < 0x80) {
			out[o++] = (char)tolower(*p);
		} else {
			out[o++] = (char)*p;
		}
	}
	out[o] = 0;
}

static bool vocal(char c)
{
	return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
}

void rt_fonetica(const char *in, char *out, size_t out_size)
{
	char n[128], t[256];
	size_t o = 0;
	rt_normaliza(in, n, sizeof(n));
	size_t len = strlen(n);
	/* 1) grafias -> sonidos (X = ch) */
	for (size_t i = 0; i < len && o + 3 < sizeof(t); i++) {
		char c = n[i], d = n[i + 1];
		if (c == ' ' || isdigit((unsigned char)c))
			continue;
		/* letra repetida («draxx», «zz»), salvo «ll» que es otro sonido */
		if (i && c == n[i - 1] && c != 'l')
			continue;
		if (c == 'p' && d == 'h') {
			t[o++] = 'f';
			i++;
		} else if ((c == 'c' || c == 's') && d == 'h') {
			t[o++] = 'X';
			i++;
		} else if (c == 'q' && d == 'u') {
			t[o++] = 'k';
			i++;
		} else if (c == 'l' && d == 'l') {
			t[o++] = 'y';
			i++;
		} else if (c == 'c') {
			t[o++] = (d == 'e' || d == 'i') ? 's' : 'k';
		} else if (c == 'q') {
			t[o++] = 'k';
		} else if (c == 'z') {
			t[o++] = 's';
		} else if (c == 'v') {
			t[o++] = 'b';
		} else if (c == 'w') {
			t[o++] = 'u';
		} else if (c == 'h') {
			/* muda */
		} else if (c == 'x') {
			t[o++] = 'k';
			t[o++] = 's';
		} else if (c == 'g' && (d == 'e' || d == 'i')) {
			t[o++] = 'j';
		} else if (c == 'y' && (d == 0 || d == ' ' || !vocal(d))) {
			t[o++] = 'i';
		} else {
			t[o++] = c;
		}
	}
	t[o] = 0;
	/* 2) letras repetidas -> una («draxx», «vickky», «hola» = «ola») */
	size_t k = 0;
	if (!out_size)
		return;
	for (size_t i = 0; t[i] && k + 3 < out_size; i++) {
		if (i && t[i] == t[i - 1])
			continue;
		if (t[i] == 'X') {
			out[k++] = 'c';
			out[k++] = 'h';
		} else {
			out[k++] = t[i];
		}
	}
	out[k] = 0;
}

/* palabras de relleno en los nombres de usuario */
static const char *RELLENO[] = {"el",     "la",      "los",   "las",   "the",    "mr",      "mrs",   "miss",
				"sr",     "don",     "tv",    "ttv",   "yt",     "gg",      "fps",   "plays",
				"play",   "player",  "gamer", "gamers","gaming", "games",   "game",  "twitch",
				"official","oficial","live",  "xx",    "x",      "chan",    "kun",   "san",
				"real",   "pro",     "yt",    "tw",    "stream", "streams", "streamer","de",
				"del",    "_",       NULL};

static bool es_relleno(const char *w)
{
	for (int i = 0; RELLENO[i]; i++)
		if (strcmp(w, RELLENO[i]) == 0)
			return true;
	return false;
}

static bool ya_esta(char out[][RT_PAL], size_t n, const char *w)
{
	for (size_t i = 0; i < n; i++)
		if (strcmp(out[i], w) == 0)
			return true;
	return false;
}

size_t rt_apodos_auto(const char *nombre, char out[][RT_PAL], size_t max)
{
	/* trozos: separa por simbolos, numeros y cambios minuscula->Mayuscula */
	char trozos[12][RT_PAL];
	size_t nt = 0, l = 0;
	char cur[RT_PAL];
	const unsigned char *p = (const unsigned char *)(nombre ? nombre : "");
	size_t len = strlen((const char *)p);
	for (size_t i = 0; i <= len; i++) {
		unsigned char c = p[i];
		bool letra = c && c < 0x80 && isalpha(c);
		bool corte = !letra;
		/* «LunaGamer»: corte antes de una mayuscula que sigue a minuscula;
		 * «MrPOTATO» no se corta dentro de las mayusculas */
		if (letra && l && isupper(c) && islower(p[i - 1]))
			corte = true;
		/* «XXDark»: «XX» seguido de mayuscula+minuscula */
		if (letra && l && isupper(c) && isupper(p[i - 1]) && p[i + 1] && islower(p[i + 1]))
			corte = true;
		if (corte && l) {
			cur[l] = 0;
			if (nt < 12)
				snprintf(trozos[nt++], RT_PAL, "%s", cur);
			l = 0;
		}
		if (letra && l + 1 < RT_PAL)
			cur[l++] = (char)tolower(c);
	}
	size_t n = 0;
	/* 1) el primer trozo con sentido (2+ letras, no relleno) */
	for (size_t i = 0; i < nt && n < max; i++) {
		if (strlen(trozos[i]) >= 3 && !es_relleno(trozos[i])) {
			snprintf(out[n++], RT_PAL, "%s", trozos[i]);
			break;
		}
	}
	/* 2) el nombre entero si es una sola palabra de letras («Draxx») */
	char entero[RT_PAL];
	rt_normaliza(nombre, entero, sizeof(entero));
	bool solo_letras = entero[0] != 0;
	for (const char *c = entero; *c; c++)
		if (!isalpha((unsigned char)*c))
			solo_letras = false;
	if (solo_letras && n < max && !ya_esta(out, n, entero) && strlen(entero) <= 14)
		snprintf(out[n++], RT_PAL, "%s", entero);
	return n;
}

bool rt_canal_limpio(const char *in, char *out, size_t out_size)
{
	if (!in || out_size < 2)
		return false;
	const char *p = strstr(in, "twitch.tv/");
	const char *k = strstr(in, "kick.com/");
	p = p ? p + 10 : k ? k + 9 : in;
	while (*p == ' ' || *p == '#' || *p == '@')
		p++;
	size_t n = 0;
	for (; *p && *p != '/' && *p != '?' && *p != ' '; p++) {
		char ch = (char)tolower((unsigned char)*p);
		if (!(isalnum((unsigned char)ch) || ch == '_' || ch == '-'))
			return false;
		if (n + 1 >= out_size || n >= 25)
			return false;
		out[n++] = ch;
	}
	out[n] = 0;
	return n > 0;
}
