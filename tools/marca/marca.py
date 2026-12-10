#!/usr/bin/env python3
# Ritmotron by DarthPoti - icono, logo y portada (norma gama Tron: RITMO claro, TRON azul)
# El icono es el semaforo del panel: anillo que se llena mientras callas
# (azul -> rojo) y el pulso de la voz cruzandolo.
# Uso: python3 tools/marca/marca.py <carpeta salida>
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import sys, os, math
from PIL import Image, ImageDraw, ImageFont
OUT = sys.argv[1]; os.makedirs(OUT, exist_ok=True)
HERE = os.path.dirname(os.path.abspath(__file__))
OSW = os.path.join(HERE, 'fonts/TK3_WkUHHAIjg75cFRf3bXL8LICs1xZogUE.ttf')
MONO = os.path.join(HERE, 'fonts/J7aHnp1uDWRBEqV98dVQztYldFc7pA.ttf')
BG, RED, BLUE, LIGHT, GREY, AMBER = (17, 22, 29), (207, 70, 85), (62, 143, 214), (230, 235, 240), (125, 136, 150), (233, 185, 73)

def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def icon(size=1024, small=False):
    S = 4; N = size * S
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, N - 1, N - 1), radius=int(N * 0.2), fill=BG + (255,))
    if not small:
        d.rounded_rectangle((int(N * .03),) * 2 + (int(N * .97),) * 2, radius=int(N * .18), outline=(40, 49, 61, 255), width=int(N * .012))
    c = N / 2; R = N * (0.33 if not small else 0.36); w = int(N * (0.06 if not small else 0.09))
    box = (c - R, c - R, c + R, c + R)
    d.ellipse(box, outline=(38, 48, 65, 255), width=w)
    # anillo: de las 12 en sentido horario, azul que pasa a rojo (300 grados)
    steps = 120
    for i in range(steps):
        t0 = i / steps; a0 = -90 + 300 * t0; a1 = -90 + 300 * (i + 1.4) / steps
        col = lerp(BLUE, RED, max(0, (t0 - 0.45) / 0.55)) if t0 > 0.45 else BLUE
        d.arc(box, a0, a1, fill=col + (255,), width=w)
    # punta redonda al final
    a = math.radians(-90 + 300)
    px, py = c + (R - w / 2) * math.cos(a), c + (R - w / 2) * math.sin(a)
    d.ellipse((px - w / 2, py - w / 2, px + w / 2, py + w / 2), fill=RED + (255,))
    a = math.radians(-90)
    px, py = c + (R - w / 2) * math.cos(a), c + (R - w / 2) * math.sin(a)
    d.ellipse((px - w / 2, py - w / 2, px + w / 2, py + w / 2), fill=BLUE + (255,))
    # pulso de voz
    lw = int(N * (0.038 if not small else 0.06))
    pts = [(-.62, 0), (-.30, 0), (-.18, -.34), (-.04, .40), (.10, -.52), (.22, .18), (.32, 0), (.62, 0)]
    if small:
        pts = [(-.6, 0), (-.25, 0), (-.08, -.45), (.10, .45), (.25, 0), (.6, 0)]
    P = [(c + x * R * 0.95, c + y * R * 0.95) for x, y in pts]
    d.line(P, fill=LIGHT + (255,), width=lw, joint='curve')
    for x, y in (P[0], P[-1]):
        d.ellipse((x - lw / 2, y - lw / 2, x + lw / 2, y + lw / 2), fill=LIGHT + (255,))
    return im.resize((size, size), Image.LANCZOS)

def name(d, xy, h, first=LIGHT, sp=0.04):
    f = ImageFont.truetype(OSW, h)
    x, y = xy
    for text, col in (('RITMO', first), ('TRON', BLUE)):
        for ch in text:
            d.text((x, y), ch, font=f, fill=col); x += d.textlength(ch, font=f) + h * sp
    return x

ic = icon(1024); ic.save(f'{OUT}/ritmotron-icono-1024.png')
small = icon(256, small=True)
ic.resize((512, 512), Image.LANCZOS).save(f'{OUT}/ritmotron-logo-512.png')
ic.resize((96, 96), Image.LANCZOS).save(f'{OUT}/logo-ritmotron.png')
imgs = [(small if s <= 48 else ic).resize((s, s), Image.LANCZOS) for s in (16, 24, 32, 48, 64, 128, 256)]
imgs[-1].save(f'{OUT}/ritmotron.ico', sizes=[(i.width, i.height) for i in imgs], append_images=imgs[:-1])

# portada 1280x640
W, H = 1280, 640
im = Image.new('RGB', (W, H), BG); d = ImageDraw.Draw(im)
for x in range(0, W, 40): d.line((x, 0, x, H), fill=(22, 28, 36))
for y in range(0, H, 40): d.line((0, y, W, y), fill=(22, 28, 36))
im.paste(ic.resize((300, 300), Image.LANCZOS), (110, 150), ic.resize((300, 300), Image.LANCZOS))
name(d, (460, 190), 96)
fm = ImageFont.truetype(MONO, 28)
d.text((466, 345), 'AVISOS PRIVADOS DE RITMO PARA OBS', font=fm, fill=GREY)
d.text((466, 385), 'SILENCIOS · CHAT SIN ATENDER · RECORDATORIOS', font=fm, fill=GREY)
d.text((466, 435), 'by DarthPoti', font=ImageFont.truetype(MONO, 38), fill=LIGHT)
d.rectangle((0, H - 10, W // 2, H), fill=RED); d.rectangle((W // 2, H - 10, W, H), fill=BLUE)
im.save(f'{OUT}/ritmotron-social-1280x640.png')

# logo horizontal (README), fondo transparente
im = Image.new('RGBA', (1200, 260), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
im.paste(ic.resize((220, 220), Image.LANCZOS), (20, 20), ic.resize((220, 220), Image.LANCZOS))
x = name(d, (270, 30), 150)
im.crop((0, 0, int(x) + 20, 260)).save(f'{OUT}/ritmotron-logo.png')
print('listo', OUT)
