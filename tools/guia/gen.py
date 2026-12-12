#!/usr/bin/env python3
# Ritmotron by DarthPoti - imagenes de la guia (data/guia/es y data/guia/en)
# a partir de las capturas reales de OBS (tools/guia/capturas.sh) y la portada.
# Uso: python3 tools/guia/gen.py <carpeta capturas>
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import sys, os
from PIL import Image, ImageDraw
SRC = sys.argv[1]
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../..')
W, H, BG = 1120, 520, (17, 22, 29)
RED, BLUE = (207, 70, 85), (62, 143, 214)

def lienzo():
    c = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(c)
    for x in range(0, W, 40): d.line((x, 0, x, H), fill=(21, 27, 35))
    for y in range(0, H, 40): d.line((0, y, W, y), fill=(21, 27, 35))
    return c

def acabar(c):
    c.paste(RED, (0, H - 6, W // 2, H)); c.paste(BLUE, (W // 2, H - 6, W, H))
    return c.quantize(256, method=Image.Quantize.FASTOCTREE)

def pone(c, img, box):
    """encaja img en box (x0, y0, x1, y1) centrada, con sombra suave"""
    x0, y0, x1, y1 = box
    img = img.convert('RGB')
    img.thumbnail((x1 - x0, y1 - y0), Image.LANCZOS)
    x = x0 + (x1 - x0 - img.width) // 2; y = y0 + (y1 - y0 - img.height) // 2
    ImageDraw.Draw(c).rectangle((x - 1, y - 1, x + img.width, y + img.height), outline=(38, 48, 65))
    c.paste(img, (x, y))

def varias(imgs, crop=None):
    c = lienzo()
    n = len(imgs)
    for i, im in enumerate(imgs):
        if crop: im = im.crop(crop(im))
        pone(c, im, (20 + i * (W - 40) // n + 8, 18, 20 + (i + 1) * (W - 40) // n - 8, H - 22))
    return acabar(c)

portada = Image.open(os.path.join(ROOT, 'assets/ritmotron-social-1280x640.png'))
for l in ('es', 'en'):
    out = os.path.join(ROOT, 'data/guia', l); os.makedirs(out, exist_ok=True)
    cap = lambda n: Image.open(os.path.join(SRC, f'{l}-{n}.png'))
    for n in ('paso-1', 'novedades'):
        c = lienzo(); pone(c, portada, (20, 18, W - 20, H - 22)); acabar(c).save(f'{out}/{n}.png')
    c = lienzo(); pone(c, cap('filtros'), (20, 18, W - 20, H - 22)); acabar(c).save(f'{out}/paso-2.png')
    varias([cap('panel-hablando'), cap('panel-callado')]).save(f'{out}/paso-3.png')
    varias([cap('panel-pitido'), cap('cascos')]).save(f'{out}/paso-4.png')
    # chat: la parte de abajo del panel, mas grande
    p = cap('panel-hablando')
    varias([p.crop((0, int(p.height * 0.42), p.width, int(p.height * 0.92)))]).save(f'{out}/paso-5.png')
    varias([cap('panel-pausa')]).save(f'{out}/paso-6.png')
    c = lienzo(); pone(c, cap('resumen'), (20, 18, W - 20, H - 22)); acabar(c).save(f'{out}/paso-7.png')
    print('listo', out)
