#!/usr/bin/env bash
# Ritmotron by DarthPoti - capturas reales de OBS para la guia (es y en)
# Abre OBS varias veces (tools/guia/obs-demo.sh) en distintos estados y
# recorta cada ventana: panel hablando/callado, aviso de pitido, filtros del
# micro, pausa y ventana del resumen. Luego tools/guia/gen.py arma las paginas.
# Uso: tools/guia/capturas.sh <carpeta salida>
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT=${1:-/tmp/rt-capturas}
export DISP=${DISP:-:98}
export DISPLAY=$DISP
mkdir -p "$OUT"
gcc -O1 -o "$ROOT/build/resumen_demo" "$ROOT/tools/guia/resumen_demo.c" "$ROOT/src/ritmo.c" "$ROOT/src/texto.c" -lm

ventana() { # nombre exacto -> id
  xdotool search --onlyvisible --name "^$1\$" 2>/dev/null | head -1
}
recorta() { # id salida
  local id=$1 out=$2
  eval "$(xdotool getwindowgeometry --shell "$id")"
  import -window root -crop "${WIDTH}x${HEIGHT}+${X}+${Y}" +repage "$out"
}
coloca_panel() {
  local d; d=$(ventana Ritmotron)
  [ -n "$d" ] && xdotool windowmove "$d" 1215 30 && xdotool windowsize "$d" 375 700
  local o; o=$(xdotool search --onlyvisible --name "^OBS " | head -1)
  [ -n "$o" ] && xdotool windowsize "$o" 1200 860
  sleep 1
}

for L in ${LANGS:-es-ES en-US}; do
  l=${L%%-*}
  echo "== $L"
  # A: hablando y luego callado
  (tools/guia/obs-demo.sh "$L" "$OUT/log-a-$l" 75 &)
  sleep 14; coloca_panel
  paplay -d micro "$ROOT/tests/voz/davefx/01.wav"; paplay -d micro "$ROOT/tests/voz/davefx/02.wav" &
  sleep 2; recorta "$(ventana Ritmotron)" "$OUT/$l-panel-hablando.png"
  sleep 47; recorta "$(ventana Ritmotron)" "$OUT/$l-panel-callado.png"
  sleep 16
  # B: pitido que se colaria (audio del escritorio en Predeterminado, monitor en «cascos»)
  # y la ventana «Como oir los avisos solo en tus cascos»
  (ESCRITORIO=1 MONITOR=cascos RITMOTRON_EXTRA_ENV="RITMOTRON_ABRIR_CASCOS=1" \
    tools/guia/obs-demo.sh "$L" "$OUT/log-b-$l" 34 &)
  sleep 14; coloca_panel; sleep 6
  recorta "$(ventana Ritmotron)" "$OUT/$l-panel-pitido.png"
  C=$(xdotool search --onlyvisible --name "(solo en tus cascos|only in your headphones)" 2>/dev/null | head -1 || true)
  [ -n "$C" ] && { xdotool windowmove "$C" 10 10; xdotool windowsize "$C" 560 760; sleep 1; recorta "$C" "$OUT/$l-cascos.png"; }
  sleep 14
  # C: filtros del micro, panel en pausa y resumen guardado
  (RESUMEN_DEMO="$ROOT/build/resumen_demo" RITMOTRON_EXTRA_ENV="RITMOTRON_ABRIR_FILTROS=1 RITMOTRON_DEMO_PAUSA=3" \
    tools/guia/obs-demo.sh "$L" "$OUT/log-c-$l" 34 &)
  sleep 14; coloca_panel; sleep 2
  F=$(xdotool search --onlyvisible --name "^(Filtros para|Filters for)" | head -1)
  [ -n "$F" ] && { xdotool windowmove "$F" 10 10; sleep 1; recorta "$F" "$OUT/$l-filtros.png"; }
  recorta "$(ventana Ritmotron)" "$OUT/$l-panel-pausa.png"
  sleep 20
  (RESUMEN_DEMO="$ROOT/build/resumen_demo" RITMOTRON_EXTRA_ENV="RITMOTRON_ABRIR_RESUMEN=guardado" \
    tools/guia/obs-demo.sh "$L" "$OUT/log-d-$l" 26 &)
  sleep 14; coloca_panel
  R=$(xdotool search --onlyvisible --name "^(Resumen del directo|Stream summary)$" | head -1)
  [ -n "$R" ] && { xdotool windowmove "$R" 10 10; xdotool windowsize "$R" 900 640; sleep 2; recorta "$R" "$OUT/$l-resumen.png"; }
  sleep 13
done
ls -la "$OUT"/*.png
