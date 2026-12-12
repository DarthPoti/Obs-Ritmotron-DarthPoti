#!/usr/bin/env bash
# Ritmotron by DarthPoti - abre OBS de verdad (Xvfb + PulseAudio) con el
# plugin, un micro falso y el chat de ejemplo (RITMOTRON_DEMO) para hacer las
# capturas de la guia y comprobar el panel a ojo.
# Uso: tools/guia/obs-demo.sh <idioma es-ES|en-US> <carpeta capturas> [segundos]
# Requiere: obs-studio, Xvfb, pulseaudio, imagemagick (import), build/linux hecho.
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
LANG_OBS=${1:-es-ES}; OUTD=${2:-/tmp/capturas}; SECS=${3:-70}
# RT_HOME=carpeta de una ejecucion anterior: vuelve a abrir OBS con esa misma
# configuracion (para probar que todo se recuerda al reiniciar)
H=${RT_HOME:-$(mktemp -d /tmp/rt-obs-XXXX)}
DISP=${DISP:-:98}
mkdir -p "$OUTD"; OUTD="$(cd "$OUTD" && pwd)"
if [ -z "${RT_HOME:-}" ]; then
mkdir -p "$H/.config/obs-studio/plugins" "$H/.config/obs-studio/basic/scenes" \
  "$H/.config/obs-studio/basic/profiles/Ritmo" "$H/.config/obs-studio/plugin_config/ritmotron"
cp -r "$ROOT"/build/linux/Ritmotron-*-linux-x86_64/ritmotron "$H/.config/obs-studio/plugins/"
VER=$(grep -o '"[0-9][^"]*"' "$ROOT/src/version.h" | head -1 | tr -d '"')
echo "{\"guia_version\":\"${VERSION:-$VER}\"}" > "$H/.config/obs-studio/plugin_config/ritmotron/estado.json"
cat > "$H/.config/obs-studio/global.ini" <<INI
[General]
FirstRun=true
LastVersion=503316482
Language=$LANG_OBS
EnableAutoUpdates=false
[Basic]
Profile=Ritmo
ProfileDir=Ritmo
SceneCollection=Ritmo
SceneCollectionFile=Ritmo
INI
printf '[General]\nName=Ritmo\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1280\nOutputCY=720\n[Audio]\nMonitoringDeviceId=%s\nMonitoringDeviceName=%s\n' "${MONITOR:-default}" "${MONITOR:-default}" \
  > "$H/.config/obs-studio/basic/profiles/Ritmo/basic.ini"
ESC=$([ "$LANG_OBS" = es-ES ] && echo "Juego" || echo "Game")
DESK=""
# ESCRITORIO=1: audio del escritorio en «Predeterminado» (para ver el aviso de pitido sin comprobar)
[ -n "${ESCRITORIO:-}" ] && DESK='"DesktopAudioDevice1":{"id":"pulse_output_capture","versioned_id":"pulse_output_capture","name":"Desktop Audio","settings":{"device_id":"default"},"mixers":255,"muted":false,"volume":1.0,"enabled":true,"flags":0},'
cat > "$H/.config/obs-studio/basic/scenes/Ritmo.json" <<JSON
{$DESK
 "AuxAudioDevice1":{"id":"pulse_input_capture","versioned_id":"pulse_input_capture","name":"Mic/Aux",
 "settings":{"device_id":"micro.monitor"},"mixers":255,"muted":false,"volume":1.0,"enabled":true,"flags":0},
 "current_scene":"$ESC","current_program_scene":"$ESC","name":"Ritmo",
 "scene_order":[{"name":"$ESC"}],
 "sources":[{"id":"scene","versioned_id":"scene","name":"$ESC","settings":{"items":[],"id_counter":0}}]}
JSON
fi
pactl list short sinks | grep -q "^[0-9]*\smicro\s" || pactl load-module module-null-sink sink_name=micro sink_properties=device.description=Micro >/dev/null
pgrep -f "Xvfb $DISP" >/dev/null || { Xvfb $DISP -screen 0 1600x900x24 >/dev/null 2>&1 & sleep 2; }
[ -n "${RESUMEN_DEMO:-}" ] && { mkdir -p "$H/.config/obs-studio/plugin_config/ritmotron/resumenes"; \
  "$RESUMEN_DEMO" "$H/.config/obs-studio/plugin_config/ritmotron/resumenes" 2026-12-09_21-00 >/dev/null; }
# con otro HOME el cliente de PulseAudio no encuentra el servidor: se lo damos
PS=$(pactl info | sed -n 's/^Server String: //p')
export PULSE_SERVER="unix:$PS" PULSE_COOKIE="$HOME/.config/pulse/cookie"
cd "$H"
HOME="$H" XDG_CONFIG_HOME="$H/.config" DISPLAY=$DISP RITMOTRON_DEMO=1 RITMOTRON_TOTALCHATRON=1 RITMOTRON_ABRIR_PANEL=1 \
  env ${RITMOTRON_EXTRA_ENV:-} timeout "$SECS" obs --multi --disable-shutdown-check --disable-updater >"$OUTD/obs-stdout.log" 2>&1 &
OBSPID=$!
echo "$H" > "$OUTD/home.txt"
wait $OBSPID || true
cp "$(ls -t "$H"/.config/obs-studio/logs/*.txt | head -1)" "$OUTD/obs.log" 2>/dev/null || true
