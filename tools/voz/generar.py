#!/usr/bin/env python3
# Ritmotron by DarthPoti - genera las frases de prueba (tests/voz/<voz>/NN.wav)
# con voces neuronales Piper en espanol. Solo hace falta para regenerarlas.
# Uso: pip install piper-tts; python3 tools/voz/generar.py carpeta_voces_piper
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import io, os, subprocess, sys, wave
from piper import PiperVoice, SynthesisConfig

# El orden importa: tests/obs_harness.c las coloca en su linea de tiempo
FRASES = [
    "hola a todos, bienvenidos al directo, hoy vamos a jugar unas partidas tranquilas",  # 00
    "vale, ya estoy aquí, perdonad, estaba mirando el mapa",                          # 01
    "toni, uso ochocientos de sensibilidad",                                          # 02
    "la verdad es que este mapa me encanta, siempre gano aquí",                       # 03
    "dark, la canción es de un grupo que me gusta mucho",                             # 04
    "venga, otra partida y luego descansamos un rato",                                # 05
]
VOCES = {"davefx": ("es_ES-davefx-medium", None, 1.0), "claude": ("es_MX-claude-high", None, 1.05)}
d = sys.argv[1]
raiz = os.path.join(os.path.dirname(__file__), "..", "..", "tests", "voz")
for nombre, (modelo, spk, ls) in VOCES.items():
    v = PiperVoice.load(os.path.join(d, modelo + ".onnx"))
    os.makedirs(os.path.join(raiz, nombre), exist_ok=True)
    for i, f in enumerate(FRASES):
        b = io.BytesIO()
        with wave.open(b, "wb") as w:
            v.synthesize_wav(f, w, syn_config=SynthesisConfig(speaker_id=spk, length_scale=ls))
        tmp = f"/tmp/rt_{nombre}_{i}.wav"
        open(tmp, "wb").write(b.getvalue())
        # 16 kHz mono (la prueba la pasa a 48 kHz)
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", tmp, "-ac", "1", "-ar", "16000",
                        os.path.join(raiz, nombre, f"{i:02d}.wav")], check=True)
    print("ok", nombre)
