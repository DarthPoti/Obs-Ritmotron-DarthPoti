/* Ritmotron by DarthPoti - los avisos por una salida de audio elegida
 * (sin pasar por la monitorizacion de OBS)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Toca un sonido (muestras float mono a rate Hz) en el dispositivo id: el
 * mismo id que da obs_enum_audio_monitoring_devices (Windows: id de WASAPI;
 * Mac: UID de CoreAudio; Linux: nombre del sink de PulseAudio/PipeWire), o
 * "default" para la salida predeterminada del sistema. Bloquea hasta que
 * acaba (llamar desde un hilo propio). false si no se pudo (motivo en err). */
bool rt_salida_tocar(const char *id, const float *m, size_t n, uint32_t rate, float vol, char *err, size_t err_size);
