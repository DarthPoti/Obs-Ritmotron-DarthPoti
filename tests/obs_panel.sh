#!/usr/bin/env bash
# Ritmotron by DarthPoti - OBS de verdad con interfaz (Xvfb): el plugin se
# pone solo en el micro, el panel sale, la prueba vigila, llegan avisos de
# chat, el resumen se guarda y se abre al acabar, y OBS se cierra sin fallos.
# Uso: tests/obs_panel.sh <carpeta salida>   (despues de scripts/build-linux.sh)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT=${1:-/tmp/rt-panel}
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
export DISP=${DISP:-:98} DISPLAY=${DISP:-:98}
pgrep -x pulseaudio >/dev/null || pulseaudio --start --exit-idle-time=-1
(RITMOTRON_EXTRA_ENV="RITMOTRON_DEMO_FIN=30" "$ROOT/tools/guia/obs-demo.sh" es-ES "$OUT" 50 &)
sleep 16
paplay -d micro "$ROOT/tests/voz/davefx/01.wav" || true
sleep 3
import -window root "$OUT/panel.png" || true
sleep 20
import -window root "$OUT/resumen.png" || true
# cerrar OBS como una persona (Archivo › Salir, Ctrl+Q) y esperar a que salga
O=$(xdotool search --onlyvisible --name "^OBS " | head -1)
[ -n "$O" ] && { xdotool windowfocus "$O"; sleep 0.5; xdotool key ctrl+q; }
for i in $(seq 1 20); do pgrep -f "obs --multi" >/dev/null || break; sleep 1; done
sleep 2
L="$OUT/obs.log"
fallos=0
mira() { if grep -q "$1" "$L"; then echo "OK   $2"; else echo "FALLO $2"; fallos=$((fallos + 1)); fi; }
mira "filtro añadido al micro" "el plugin se pone solo en el micro"
mira "vigilando el ritmo (prueba)" "la prueba empieza a vigilar"
mira "AVISO (chat" "aviso de mensajes sin atender"
mira "en el mezclador (canal" "fuente «Ritmotron · Avisos» en el mezclador de audio"
if [ -d "$(ls -d "$ROOT"/build/linux/Ritmotron-*-linux-x86_64/ritmotron/data/modelo-es 2>/dev/null | head -1)" ]; then
  mira "hablar = palabras de verdad" "reconocedor de palabras en marcha"
fi
mira "RESUMEN DEL DIRECTO guardado" "resumen guardado al acabar la prueba"
mira "Number of memory leaks: 0" "OBS se cierra entero y sin fugas de memoria"
if grep -qi "crash\|segmentation" "$L" "$OUT/obs-stdout.log"; then echo "FALLO OBS se ha cerrado de golpe"; fallos=$((fallos + 1)); fi
echo "fallos: $fallos"
exit $fallos
