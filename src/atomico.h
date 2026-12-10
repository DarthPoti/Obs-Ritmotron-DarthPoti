/*
 * Ritmotron by DarthPoti - operaciones atomicas propias
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * No usamos os_atomic_* de libobs: en Windows esas cabeceras llaman a
 * intrinsecos de MSVC (__iso_volatile_load32) que MinGW no tiene, y el
 * plugin acabaria pidiendoselos a obs.dll y no cargaria. Las de GCC/Clang
 * valen en los tres sistemas.
 */
#pragma once

static inline long rt_atomico_leer(volatile long *p)
{
	return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

/* devuelve el valor anterior */
static inline long rt_atomico_poner(volatile long *p, long v)
{
	return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST);
}

/* resta 1 y devuelve el valor nuevo */
static inline long rt_atomico_restar(volatile long *p)
{
	return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST);
}
