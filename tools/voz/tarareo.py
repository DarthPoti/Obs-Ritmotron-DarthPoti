#!/usr/bin/env python3
# Ritmotron by DarthPoti - genera los sonidos de prueba que NO son hablar
# (tests/voz/tarareo/NN.wav): tarareos con la boca cerrada («mmm») y abierta
# («aaa»), un silbido, «eeeh» y toses. Van en la misma linea de tiempo que
# las frases (tests/obs_harness.c): el aviso de silencio tiene que saltar
# igual, porque no hay palabras.
# Uso: python3 tools/voz/tarareo.py   (solo numpy)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import os, wave
import numpy as np

R = 16000
rng = np.random.default_rng(7)
raiz = os.path.join(os.path.dirname(__file__), "..", "..", "tests", "voz", "tarareo")
os.makedirs(raiz, exist_ok=True)


def nota(f0, d, boca):
    t = np.arange(int(R * d)) / R
    f = f0 * (1 + 0.012 * np.sin(2 * np.pi * 5.5 * t))  # vibrato
    ph = 2 * np.pi * np.cumsum(f) / R
    caida = 1.6 if boca == "m" else 0.9  # boca cerrada: casi sin agudos
    x = sum((1 / k ** caida) * np.sin(k * ph) for k in range(1, 25) if k * f0 < 7000)
    env = np.minimum(1, np.minimum(t / 0.04, (d - t) / 0.05))
    return x * env / 3


def tarareo(boca, seg):
    mel = [220, 247, 262, 294, 262, 247, 220, 196, 220, 262, 330, 294, 262, 247, 220]
    out, total, i = [], 0.0, 0
    while total < seg:
        d = rng.uniform(0.25, 0.5)
        out += [nota(mel[i % len(mel)] * rng.uniform(0.98, 1.02), d, boca), np.zeros(int(R * 0.03))]
        total += d + 0.03
        i += 1
    return np.concatenate(out)


def silbido(seg):
    t = np.arange(int(R * seg)) / R
    f = 1200 + 300 * np.sin(2 * np.pi * 0.7 * t)
    return 0.3 * np.sin(2 * np.pi * np.cumsum(f) / R)


def ruidos(seg):
    out, total = [], 0.0
    while total < seg:
        tos = rng.normal(size=int(R * 0.25)) * np.exp(-np.arange(int(R * 0.25)) / R * 12) * 0.5
        out += [tos, np.zeros(int(R * 0.3)), nota(130, 1.2, "m"), np.zeros(int(R * 0.3)), nota(150, 0.8, "a"),
                np.zeros(int(R * 0.3))]
        total += 3.15
    return np.concatenate(out)


SONIDOS = [tarareo("m", 9), tarareo("a", 6), silbido(5), tarareo("m", 8), ruidos(6), tarareo("a", 7)]
for i, x in enumerate(SONIDOS):
    x = np.clip(x / max(1e-9, np.max(np.abs(x))) * 0.5, -1, 1)
    with wave.open(os.path.join(raiz, f"{i:02d}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(R)
        w.writeframes((x * 32767).astype(np.int16).tobytes())
print("listo:", os.path.normpath(raiz))
