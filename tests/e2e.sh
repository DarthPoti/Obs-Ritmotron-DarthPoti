#!/usr/bin/env bash
# Ritmotron by DarthPoti - prueba completa con libobs real (Linux)
# Frases de voz Piper (tests/voz) + chat falso por la señal de TotalChatron.
# PulseAudio con dos salidas falsas («cascos» y «otra») para comprobar que el
# pitido suena en el dispositivo de monitorizacion y nunca en lo que se emite.
# Requiere: python3, xvfb-run, libobs-dev, pulseaudio, pulseaudio-utils y
# linux-pulseaudio.so de OBS (RT_PULSE_PLUGIN) para los modos fuga/duda/seguro.
# Uso: tests/e2e.sh carpeta/del/paquete/ritmotron
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
P="$(cd "$1" && pwd)"
W="$(mktemp -d)"
gcc -O1 -o "$W/harness" "$ROOT/tests/obs_harness.c" "$ROOT/tests/wav.c" -I/usr/include/obs -lobs -lm -lpthread || exit 1
pulseaudio --check 2>/dev/null || pulseaudio --start --exit-idle-time=-1 2>/dev/null
pactl list short sinks | grep -q cascos || pactl load-module module-null-sink sink_name=cascos >/dev/null
pactl list short sinks | grep -q otra || pactl load-module module-null-sink sink_name=otra >/dev/null
pactl set-default-sink cascos
export RT_CONFIG="$W/config"
fallos=0
caso() { # nombre, modo, voz, [variables...]
  local n=$1 modo=$2 voz=$3; shift 3
  echo "== $n"
  if env "$@" timeout 200 xvfb-run -a "$W/harness" "$P/bin/64bit/ritmotron.so" "$P/data" "$ROOT/tests/voz/$voz" "$modo" > "$W/log" 2>&1; then
    grep -E "AVISO|nombrado|leído|PRUEBA|mezcla|estado del pitido|silencios a|chat a|recordatorio a|modo voz:|bloqueados|aviso de la|reconocedor|leídos|va cargado" "$W/log"; echo "OK"
  else
    cat "$W/log"; echo "FALLO: $n"; fallos=$((fallos+1))
  fi
}
# 1) linea de tiempo completa con modo voz; se graba lo que llega a los cascos
parec -d cascos.monitor --format=s16le --rate=16000 --channels=1 > "$W/cascos.raw" & REC=$!
caso "directo simulado, voz España, modo voz" normal davefx RT_MONITOR=cascos RT_MODELO="$P/data/modelo-es" RT_MODO_VOZ=1
kill $REC 2>/dev/null; wait $REC 2>/dev/null
python3 - "$W/cascos.raw" <<'PY' || fallos=$((fallos+1))
import array, math, sys
a = array.array('h', open(sys.argv[1], 'rb').read())
# trozos de 50 ms con sonido = pitidos (en los cascos no hay nada mas)
bloques = [math.sqrt(sum(x*x for x in a[i:i+800]) / 800) / 32768 for i in range(0, len(a) - 800, 800)]
sonando, pitidos = False, 0
for b in bloques:
    if b > 0.01 and not sonando: pitidos += 1
    sonando = b > 0.005
print(f"en los cascos: {pitidos} pitidos en {len(a)/16000:.0f} s")
sys.exit(0 if pitidos >= 4 else 1)
PY
caso "directo simulado, voz México, modo voz" normal claude RT_MONITOR=cascos RT_MODELO="$P/data/modelo-es" RT_MODO_VOZ=1
caso "directo simulado, voz México, palabras y lectura sin modo voz" normal claude RT_MONITOR=cascos RT_MODELO="$P/data/modelo-es"
caso "tarareos, silbidos y toses: no es hablar" tarareo tarareo RT_MONITOR=cascos RT_MODELO="$P/data/modelo-es"
caso "sin modelo de voz (basta el sonido)" normal claude RT_MONITOR=cascos
if [ -n "${RT_PULSE_PLUGIN:-}" ]; then
  caso "audio del escritorio captura los cascos: no suena" fuga davefx RT_MONITOR=cascos
  caso "monitorización predeterminada: no suena hasta probar y la prueba ve la fuga" duda davefx
  caso "monitorización a otro dispositivo: suena" seguro davefx RT_MONITOR=otra
  # beta 3: salida propia de los avisos, distinta de la monitorizacion
  parec -d otra.monitor --format=s16le --rate=16000 --channels=1 > "$W/otra.raw" & REC=$!
  caso "salida propia «otra» (la monitorización la captura el escritorio): suena por «otra»" seguro davefx RT_MONITOR=cascos RT_SALIDA=otra
  kill $REC 2>/dev/null; wait $REC 2>/dev/null
  python3 - "$W/otra.raw" <<'PY' || fallos=$((fallos+1))
import array, math, sys
a = array.array('h', open(sys.argv[1], 'rb').read())
bloques = [math.sqrt(sum(x*x for x in a[i:i+800]) / 800) / 32768 for i in range(0, len(a) - 800, 800)]
sonando, pitidos = False, 0
for b in bloques:
    if b > 0.01 and not sonando: pitidos += 1
    sonando = b > 0.005
print(f"en la salida «otra»: {pitidos} pitidos en {len(a)/16000:.0f} s")
sys.exit(0 if pitidos >= 2 else 1)
PY
  caso "salida propia que captura el escritorio: no suena" fuga davefx RT_MONITOR=otra RT_SALIDA=cascos
else
  echo "(sin RT_PULSE_PLUGIN: se saltan las pruebas de fuga)"
fi
echo "resúmenes guardados:"; ls "$RT_CONFIG"/ritmotron/resumenes/ 2>/dev/null | head
rm -rf "$W"
echo "casos fallidos: $fallos"
exit $fallos
