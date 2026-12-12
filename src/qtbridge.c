/* Ritmotron by DarthPoti - puente con la parte Qt (panel, resumen, guia y
 * menu CodePoti)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * En Windows la parte Qt va en ritmotron-ui.dll (compilada con MSVC como
 * el Qt de OBS) y el plugin, compilado con MinGW, solo la llama en C. En
 * macOS y Linux va dentro del propio plugin. */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dladdr */
#endif
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include "qtbridge.h"
#include "ui-core.h"

static struct rt_qt_fns fns;

#ifdef _WIN32
#include <windows.h>
#define LOAD(field, type, name) fns.field = (type)(void *)GetProcAddress(h, name)
void rt_qt_init(void)
{
	static bool tried = false;
	if (tried)
		return;
	tried = true;
	char *rel = obs_module_file("ritmotron-ui.dll");
	/* obs_module_file da una ruta relativa con '/': LoadLibraryEx con
	 * LOAD_WITH_ALTERED_SEARCH_PATH necesita una ruta absoluta con '\\' */
	char *path = rel ? os_get_abs_path_ptr(rel) : NULL;
	DWORD err = 0;
	if (path) {
		for (char *c = path; *c; c++)
			if (*c == '/')
				*c = '\\';
		int n = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
		wchar_t *w = bzalloc(sizeof(wchar_t) * (n > 0 ? n : 1));
		MultiByteToWideChar(CP_UTF8, 0, path, -1, w, n);
		HMODULE h = LoadLibraryExW(w, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		err = h ? 0 : GetLastError();
		if (!h)
			h = LoadLibraryW(w);
		bfree(w);
		if (h) {
			LOAD(guide_show, ct_guide_qt_show_fn, "ct_guide_qt_show");
			LOAD(menu_add, ct_codepoti_menu_add_fn, "ct_codepoti_menu_add");
			LOAD(menu_check, ct_codepoti_menu_check_fn, "ct_codepoti_menu_check");
			LOAD(menu_remove, ct_codepoti_menu_remove_fn, "ct_codepoti_menu_remove");
			LOAD(resumen_show, rt_resumen_show_fn, "rt_resumen_show");
			LOAD(cascos_show, rt_cascos_show_fn, "rt_cascos_show");
			LOAD(panel_close, rt_panel_close_fn, "rt_panel_close");
			LOAD(dock_create, rt_dock_create_fn, "rt_dock_create");
			LOAD(dock_show, rt_dock_show_fn, "rt_dock_show");
		}
	}
	if (!fns.dock_create || !fns.guide_show)
		blog(LOG_WARNING, "[Ritmotron] no se pudo cargar la parte Qt (%s, error %lu/%lu)",
		     path ? path : "sin ruta", (unsigned long)err, (unsigned long)GetLastError());
	bfree(path);
	bfree(rel);
}
#else
void rt_qt_init(void)
{
	fns.guide_show = ct_guide_qt_show;
	fns.menu_add = ct_codepoti_menu_add;
	fns.menu_check = ct_codepoti_menu_check;
	fns.menu_remove = ct_codepoti_menu_remove;
	fns.resumen_show = rt_resumen_show;
	fns.cascos_show = rt_cascos_show;
	fns.panel_close = rt_panel_close;
	fns.dock_create = rt_dock_create;
	fns.dock_show = rt_dock_show;
}
#endif

const struct rt_qt_fns *rt_qt(void)
{
	return &fns;
}

bool rt_qt_resumen_show(int i)
{
	if (!fns.resumen_show || !obs_frontend_get_main_window())
		return false;
	return fns.resumen_show(RT_UI_ABI, rt_core_api_get(), i) != 0;
}

bool rt_qt_cascos_show(void)
{
	if (!fns.cascos_show || !obs_frontend_get_main_window())
		return false;
	return fns.cascos_show(RT_UI_ABI, rt_core_api_get()) != 0;
}

static bool dock_added = false;

/* Paneles › Ritmotron (acoplable junto a Escenas, Fuentes...) */
void rt_qt_dock_add(void)
{
	/* sin ventana de OBS (pruebas sin interfaz) no hay QApplication */
	if (dock_added || !fns.dock_create || !obs_frontend_get_main_window())
		return;
	void *w = fns.dock_create(RT_UI_ABI, rt_core_api_get());
	if (w && obs_frontend_add_dock_by_id("ritmotron-dock", obs_module_text("Dock.Titulo"), w))
		dock_added = true;
}

void rt_qt_dock_show(void)
{
	if (dock_added && fns.dock_show)
		fns.dock_show();
}

static bool exit_hooked = false;

static void on_exit_event(enum obs_frontend_event ev, void *data)
{
	(void)data;
	if (ev != OBS_FRONTEND_EVENT_EXIT)
		return;
	void *mw = obs_frontend_get_main_window();
	if (fns.panel_close)
		fns.panel_close();
	if (fns.menu_remove && mw)
		fns.menu_remove(CT_GUIDE_ABI, mw, "Ritmotron");
}

void rt_menu_shutdown(void)
{
	if (exit_hooked) {
		obs_frontend_remove_event_callback(on_exit_event, NULL);
		exit_hooked = false;
	}
}

void *rt_menu_add(const char *text, const char *flat, int checked, void (*cb)(void *), void *data)
{
	void *mw = obs_frontend_get_main_window();
	if (!exit_hooked) {
		obs_frontend_add_event_callback(on_exit_event, NULL);
		exit_hooked = true;
	}
	if (fns.menu_add && mw) {
		void *item = fns.menu_add(CT_GUIDE_ABI, mw, "ritmotron", "Ritmotron", text, checked, cb, data);
		if (item)
			return item;
	}
	obs_frontend_add_tools_menu_item(flat, cb, data);
	return NULL;
}

void rt_menu_check(void *item, bool checked)
{
	if (item && fns.menu_check)
		fns.menu_check(item, checked ? 1 : 0);
}

#ifdef _WIN32
void rt_pin_module(void)
{
	HMODULE h = NULL;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
				(LPCWSTR)(void *)rt_pin_module, &h))
		blog(LOG_WARNING, "[Ritmotron] no se pudo fijar el modulo en memoria");
}
#else
#include <dlfcn.h>
void rt_pin_module(void)
{
	Dl_info info;
	if (dladdr((void *)rt_pin_module, &info) && info.dli_fname) {
		void *h = dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
		if (!h)
			blog(LOG_WARNING, "[Ritmotron] no se pudo fijar el modulo en memoria");
	}
}
#endif
