/* Ritmotron by DarthPoti - directo simulado de 70 minutos con el nucleo de
 * verdad, para que la captura de la ventana del resumen tenga una grafica.
 * gcc -O1 -o resumen_demo tools/guia/resumen_demo.c src/ritmo.c src/texto.c -lm
 * ./resumen_demo <carpeta resumenes> <nombre sin extension>
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../src/ritmo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void escribe(const char *ruta, const char *txt)
{
	FILE *f = fopen(ruta, "wb");
	if (f) {
		fputs(txt, f);
		fclose(f);
	}
}

int main(int argc, char **argv)
{
	if (argc < 3)
		return 1;
	struct rt_ritmo r;
	rt_init(&r);
	rt_set_nombres(&r, "poti");
	srand(7);
	double t = 0;
	rt_empezar(&r, t);
	struct rt_aviso av[16];
	const char *gente[] = {"LunaGamer", "ElTioPaco", "Marta R.", "xX_Dark99_Xx", "Nerea", "PabloFPS"};
	const char *frases[] = {"buenas!", "¿qué arma es esa?", "poti saluda", "jajaja", "qué partida", "¿a qué hora acabas?"};
	for (int s = 0; s < 70 * 60 * 10; s++) { /* pasos de 0,1 s */
		int min = s / 600;
		/* hablas mucho al principio, bajas a mitad y hay dos silencios largos */
		int prob = min < 15 ? 70 : min < 30 ? 45 : min < 40 ? 20 : 60;
		if ((s >= 33 * 600 && s < 33 * 600 + 950) || (s >= 52 * 600 && s < 52 * 600 + 820))
			prob = 0;
		static int queda = 0;
		static bool voz = false;
		if (queda <= 0) {
			voz = rand() % 100 < prob;
			queda = voz ? 20 + rand() % 60 : 15 + rand() % 60;
		}
		queda--;
		if (prob == 0)
			voz = false;
		for (int k = 0; k < 5; k++)
			rt_audio(&r, t + 0.02 * (k + 1), voz ? -22 : -58, 0.02);
		t += 0.1;
		if (rand() % 1000 < 4) {
			int g = rand() % 6;
			rt_chat(&r, t, g % 3 == 1 ? "kick" : g % 3 == 2 ? "youtube" : "twitch", gente[g], frases[rand() % 6],
				rand() % 50 == 0);
		}
		if (s % 5 == 0)
			rt_tick(&r, t, av, 16);
	}
	rt_terminar(&r, t);
	char *es = rt_resumen_txt(&r, false), *en = rt_resumen_txt(&r, true), *csv = rt_resumen_csv(&r);
	char ruta[1024];
	size_t l = strlen(es) + strlen(en) + 4;
	char *todo = malloc(l);
	snprintf(todo, l, "%s\n\n%s", es, en);
	snprintf(ruta, sizeof(ruta), "%s/%s.txt", argv[1], argv[2]);
	escribe(ruta, todo);
	snprintf(ruta, sizeof(ruta), "%s/%s.csv", argv[1], argv[2]);
	escribe(ruta, csv);
	printf("%s", es);
	free(es);
	free(en);
	free(csv);
	free(todo);
	rt_free(&r);
	return 0;
}
