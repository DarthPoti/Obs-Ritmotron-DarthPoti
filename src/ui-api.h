/* Ritmotron by DarthPoti - interfaz en C entre el plugin y el panel Qt
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * El panel acoplable y la ventana del resumen (Qt, C++) solo hablan con el
 * plugin por esta tabla de funciones. En Windows van en ritmotron-ui.dll
 * (MSVC, como el Qt de OBS) y el plugin es MinGW: nunca se pasan objetos ni
 * memoria entre los dos, solo tipos simples y estructuras planas copiadas en
 * buferes del que llama. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RT_UI_ABI 3
#define RT_UI_PEND 10
#define RT_UI_MIN (24 * 60)

enum rt_ui_vigilar { RT_UI_VIGILAR_DIRECTO = 0, RT_UI_VIGILAR_DIRECTO_GRABANDO = 1, RT_UI_VIGILAR_SIEMPRE = 2 };

/* Un mensaje del chat que espera respuesta */
struct rt_ui_pend {
	char plat[12]; /* twitch, kick, youtube */
	char user[64];
	char texto[200];
	int prio;     /* enum rt_prio: 0 normal, 1 pregunta, 2 te nombra, 3 evento */
	int espera_s; /* segundos desde que llego */
	bool avisado;
};

/* Lo que pinta el panel (se pide 4 veces por segundo) */
struct rt_ui_estado {
	int filtros;      /* filtros Ritmotron puestos (0 = aun no vigila ningun micro) */
	char fuente[128]; /* micro que vigila */
	bool vigilando;   /* en directo, grabando (si se eligio) o en prueba */
	bool prueba;      /* «Prueba» del panel */
	bool pausado;     /* avisos de silencio en pausa (por lo que sea) */
	bool pausa_manual;
	bool micro_silenciado;
	bool escena_pausa;
	bool hablando;
	int vigilar; /* enum rt_ui_vigilar */
	bool avisar_silencio, avisar_chat, pitido, modo_voz;
	int silencio_s;     /* segundos callado ahora mismo */
	int silencio_max;   /* avisa a los ... */
	float nivel_db;     /* nivel del micro */
	float umbral_db;    /* a partir de aqui cuenta como voz */
	int duracion_s;     /* desde que empezo a vigilar */
	int habla_pct;      /* % del tiempo hablando */
	int pend_total;     /* mensajes sin atender */
	int pend_prio;      /* de ellos, preguntas, menciones o eventos */
	int n_pend;
	struct rt_ui_pend pend[RT_UI_PEND]; /* importantes primero, luego por antiguedad */
	uint32_t aviso_seq; /* sube con cada aviso */
	int aviso_tipo;     /* 0 silencio, 1 chat, 2 recordatorio */
	int aviso_nivel;
	int aviso_hace_s;
	char aviso[400];
	int avisos[3]; /* de cada tipo en este directo */
	char rec_texto[160];
	int rec_falta_s; /* proximo recordatorio; -1 = ninguno */
	int pitido_estado; /* 0 bien, 1 sin comprobar, 2 se oiria en el directo */
	char pitido_info[256];
	char chat[256];       /* de donde lee el chat */
	char voz[160];        /* estado del modo voz */
	uint32_t resumen_seq; /* sube cada vez que se guarda un resumen */
	bool resumen_auto;    /* abrir el resumen al acabar */
	/* beta 2 */
	bool sonando;         /* hay sonido de voz en el micro (aunque no sean palabras) */
	bool palabras;        /* hablar = palabras de verdad (ajuste) */
	bool palabras_listo;  /* el reconocedor de palabras esta funcionando */
	bool leer_atiende;    /* leer un mensaje en voz alta lo atiende */
	int pitido_monitor;   /* monitorizacion de la fuente de avisos: 0 no, 1 solo monitorizar, 2 monitorizar y emitir */
	bool pitido_forzar;   /* «Que suene igualmente» */
	char fuente_avisos[96]; /* nombre de la fuente de avisos en el mezclador */
	/* beta 3: salida propia de los avisos (pitido_monitor = 3) */
	char salida_nombre[160]; /* "" = monitorizacion de OBS; "default" = la del sistema */
	char salida_error[160];  /* ultimo fallo al sonar por ella */
};

/* Una salida de audio para los avisos */
struct rt_ui_salida {
	char nombre[160];
	char id[256]; /* "" = monitorizacion de OBS, "default" = la del sistema */
};

/* Un resumen: el del directo de ahora (o el ultimo) o uno guardado */
struct rt_ui_resumen {
	bool hay;
	bool en_curso;
	char titulo[96]; /* «2026-12-10 21:30» o «Ahora» */
	char texto[8192];
	int silencio_aviso_s;
	int min_n;
	float habla[RT_UI_MIN]; /* segundos hablando en cada minuto */
	unsigned short msgs[RT_UI_MIN];
	unsigned char avisos[RT_UI_MIN];
};

struct rt_core_api {
	int abi;
	const char *(*text)(const char *key); /* textos traducidos */
	const char *(*footer)(void);           /* "Ritmotron 1.0.0 by DarthPoti" */
	void (*estado)(struct rt_ui_estado *out);
	/* acciones */
	void (*set_pausa)(bool on);
	void (*set_prueba)(bool on);
	int (*atender)(const char *user); /* NULL = todos; devuelve cuantos */
	void (*probar_pitido)(void);
	bool (*anadir_al_micro)(char *nombre, size_t n); /* pone el filtro en el micro */
	void (*abrir_ajustes)(void);                      /* filtros del micro */
	void (*set_resumen_auto)(bool on);
	/* resumenes: i = -1 el de ahora o el ultimo; 0.. los guardados (el mas nuevo primero) */
	int (*resumenes)(void);
	bool (*resumen_nombre)(int i, char *out, size_t n);
	bool (*resumen)(int i, struct rt_ui_resumen *out);
	bool (*carpeta_resumenes)(char *out, size_t n);
	/* guia y actualizaciones */
	void (*open_guide)(void);
	void (*check_updates)(void);
	/* ruta absoluta de un archivo de data/ del plugin */
	bool (*data_path)(const char *rel, char *out, size_t n);
	/* beta 3: salida de los avisos */
	int (*salidas)(struct rt_ui_salida *out, int max); /* devuelve cuantas */
	const char *(*salida)(void);                       /* id elegido */
	void (*set_salida)(const char *id);
};

#if defined(_WIN32) && defined(CT_GUIDE_DLL)
#define RT_PANEL_API __declspec(dllexport)
#else
#define RT_PANEL_API
#endif

/* Panel acoplable: devuelve un QWidget* que pasa a ser de OBS */
RT_PANEL_API void *rt_dock_create(int abi, const struct rt_core_api *api);
typedef void *(*rt_dock_create_fn)(int abi, const struct rt_core_api *api);
/* Abre la ventana del resumen (i como en rt_core_api.resumen) */
RT_PANEL_API int rt_resumen_show(int abi, const struct rt_core_api *api, int i);
typedef int (*rt_resumen_show_fn)(int abi, const struct rt_core_api *api, int i);
/* Ventana «Como oir los avisos solo en tus cascos» */
RT_PANEL_API int rt_cascos_show(int abi, const struct rt_core_api *api);
typedef int (*rt_cascos_show_fn)(int abi, const struct rt_core_api *api);
/* Muestra el panel acoplable (la primera vez que se instala) */
RT_PANEL_API void rt_dock_show(void);
typedef void (*rt_dock_show_fn)(void);
/* Al cerrar OBS */
RT_PANEL_API void rt_panel_close(void);
typedef void (*rt_panel_close_fn)(void);

#ifdef __cplusplus
}
#endif
