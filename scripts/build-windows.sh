#!/usr/bin/env bash
# Ritmotron by DarthPoti - compila el plugin para Windows x64 con MinGW-w64
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Uso: OBS_LIBOBS=/ruta/obs-studio/libobs [VOSK_DIR=/ruta/con/libvosk.dll] \
#      [MODEL_DIR=/ruta/vosk-model-small-es-0.42] [UI_DLL=ritmotron-ui.dll] scripts/build-windows.sh
# ritmotron-ui.dll (panel, resumen y guia, MSVC + Qt de OBS): scripts/build-ui-windows.cmd
# libvosk.dll NO se enlaza: Ritmotron la carga solo si activas el modo voz.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${OBS_LIBOBS:?Indica OBS_LIBOBS (carpeta libobs del codigo de OBS)}"
: "${OBS_FRONTEND:=$OBS_LIBOBS/../UI/obs-frontend-api}"
CC=${CC:-x86_64-w64-mingw32-gcc}
DLLTOOL=${DLLTOOL:-x86_64-w64-mingw32-dlltool}
VERSION=${VERSION:-1.0.0-beta.2}
OUT="$ROOT/build/windows"
OBJ="$OUT/obj"
rm -rf "$OUT"; mkdir -p "$OBJ" "$OUT/shim"
cat > "$OUT/shim/obsconfig.h" <<'H'
#pragma once
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
H
CFLAGS="-O2 -std=gnu11 -Wall -Wno-unused-parameter -Wno-missing-braces -Wno-format-truncation -DUNICODE -D_UNICODE \
 -D_WIN32_WINNT=0x0A00 -DRITMOTRON_VERSION=\"$VERSION\" -I$OUT/shim -I$OBS_LIBOBS -I$OBS_FRONTEND"
for f in "$ROOT"/src/*.c; do
  $CC $CFLAGS -c "$f" -o "$OBJ/$(basename "${f%.c}").o"
done
LDFLAGS="-shared -static-libgcc -Wl,--enable-stdcall-fixup"
LIBS="-Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -lwinhttp -lbcrypt -lshell32 -lole32 -luser32 -lkernel32 -lws2_32 -lm"
# 1) enlazar sin libobs para saber que funciones vienen de obs.dll
set +e
$CC $LDFLAGS -o "$OUT/tmp.dll" "$OBJ"/*.o $LIBS 2> "$OUT/undef.log"
set -e
grep -o "undefined reference to \`[^']*'" "$OUT/undef.log" | sed "s/undefined reference to \`//; s/'$//" | sort -u > "$OUT/undef.txt"
{ echo "LIBRARY obs.dll"; echo "EXPORTS"; grep -v '^obs_frontend_' "$OUT/undef.txt"; } > "$OUT/obs.def"
{ echo "LIBRARY obs-frontend-api.dll"; echo "EXPORTS"; grep '^obs_frontend_' "$OUT/undef.txt" || true; } > "$OUT/obs-frontend-api.def"
# Seguridad: una funcion del sistema tomada como de OBS impide cargar el plugin
# (os_atomic_* de libobs con MinGW pide __iso_volatile_load32 a obs.dll: por
# eso usamos src/atomico.h) y os_fopen con MinGW cierra OBS (FILE de otro CRT).
if grep -E "^(__imp_|__WSA|WSA|WinHttp|__iso_volatile|_Interlocked|os_fopen$|os_stat$|os_fstat$)" "$OUT/obs.def"; then
  echo "ERROR: funciones del sistema tomadas como de obs.dll (falta una -l en LIBS o un os_atomic_*)" >&2
  exit 1
fi
echo "Funciones de libobs usadas: $(($(wc -l < "$OUT/obs.def") - 2)); de la interfaz: $(($(wc -l < "$OUT/obs-frontend-api.def") - 2))"
$DLLTOOL -d "$OUT/obs.def" -l "$OUT/libobs.dll.a" -D obs.dll
$DLLTOOL -d "$OUT/obs-frontend-api.def" -l "$OUT/libobs-frontend-api.dll.a" -D obs-frontend-api.dll
$CC $LDFLAGS -o "$OUT/ritmotron.dll" "$OBJ"/*.o "$OUT/libobs.dll.a" "$OUT/libobs-frontend-api.dll.a" $LIBS
rm -f "$OUT/tmp.dll"
x86_64-w64-mingw32-objdump -p "$OUT/ritmotron.dll" | grep "DLL Name" || true

PKG="$OUT/Ritmotron-$VERSION-windows-x64"
mkdir -p "$PKG/obs-plugins/64bit" "$PKG/data/obs-plugins/ritmotron"
cp "$OUT/ritmotron.dll" "$PKG/obs-plugins/64bit/"
cp -r "$ROOT/data/." "$PKG/data/obs-plugins/ritmotron/"
if [ -n "${UI_DLL:-}" ] && [ -f "$UI_DLL" ]; then
  cp "$UI_DLL" "$PKG/data/obs-plugins/ritmotron/ritmotron-ui.dll"
else
  echo "AVISO: sin ritmotron-ui.dll (MSVC): no habra panel ni ventana del resumen en Windows"
fi
if [ -n "${VOSK_DIR:-}" ] && [ -f "$VOSK_DIR/libvosk.dll" ]; then
  cp "$VOSK_DIR"/libvosk.dll "$VOSK_DIR"/libgcc_s_seh-1.dll "$VOSK_DIR"/libstdc++-6.dll \
     "$VOSK_DIR"/libwinpthread-1.dll "$PKG/obs-plugins/64bit/"
else
  echo "AVISO: sin libvosk.dll (el modo voz no estará disponible)"
fi
if [ -n "${MODEL_DIR:-}" ] && [ -d "$MODEL_DIR" ]; then
  cp -r "$MODEL_DIR" "$PKG/data/obs-plugins/ritmotron/modelo-es"
  "$ROOT/scripts/ajustar-modelo.sh" "$PKG/data/obs-plugins/ritmotron/modelo-es"
else
  echo "AVISO: sin modelo de voz; descarga vosk-model-small-es-0.42"
fi
cp "$ROOT/LICENSE" "$ROOT/TERCEROS.md" "$PKG/"
cp "$ROOT/README.md" "$PKG/" 2>/dev/null || true
(cd "$OUT" && rm -f "$(basename "$PKG").zip" && zip -qr "$(basename "$PKG").zip" "$(basename "$PKG")")
echo "Listo: $PKG.zip"

# instalador (si hay NSIS): plantilla comun CodePoti (C:\ProgramData\obs-studio\plugins\ritmotron)
if command -v makensis >/dev/null; then
  VIVER="$(echo "$VERSION" | sed "s/[^0-9.].*//")"
  makensis -V2 -DVERSION="$VERSION" -DVIVERSION="${VIVER:-0.0.0}" -DPKG="$PKG" \
    -DOUTFILE="$OUT/Ritmotron-$VERSION-windows-x64-instalador.exe" "$ROOT/installer/ritmotron.nsi"
  (cd "$OUT" && sha256sum "Ritmotron-$VERSION-windows-x64-instalador.exe" "$(basename "$PKG").zip" > SHA256SUMS.txt)
  echo "Instalador: $OUT/Ritmotron-$VERSION-windows-x64-instalador.exe"
fi
