#!/usr/bin/env bash
# Ritmotron by DarthPoti - compila el plugin para macOS (Apple Silicon e Intel)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Ejecutar en macOS con Xcode Command Line Tools.
# Uso: OBS_SRC=/ruta/obs-studio [VOSK_DYLIB=/ruta/libvosk.dyld] [MODEL_DIR=...] [VERSION=1.0.0] scripts/build-macos.sh
# libvosk NO se enlaza: Ritmotron la carga solo si activas el modo voz.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${OBS_SRC:?Indica OBS_SRC (codigo de OBS Studio)}"
VERSION=${VERSION:-0.0.0-fase0}
OUT="$ROOT/build/macos"
NAME="Ritmotron-$VERSION-macos"
BUNDLE="$OUT/$NAME/ritmotron.plugin"
rm -rf "$OUT"; mkdir -p "$OUT/shim" "$BUNDLE/Contents/MacOS" "$BUNDLE/Contents/Resources"

cat > "$OUT/shim/obsconfig.h" <<'H'
#pragma once
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
H

if [ -n "${VOSK_DYLIB:-}" ] && [ -f "$VOSK_DYLIB" ]; then
  cp "$VOSK_DYLIB" "$BUNDLE/Contents/MacOS/libvosk.dylib"
  install_name_tool -id @rpath/libvosk.dylib "$BUNDLE/Contents/MacOS/libvosk.dylib"
else
  echo "AVISO: sin libvosk (el modo voz no estará disponible)"
fi

ARCH="-arch arm64 -arch x86_64 -mmacosx-version-min=11.0"
mkdir -p "$OUT/obj"
for f in "$ROOT"/src/*.c; do
  clang $ARCH -O2 -std=gnu11 -Wall -Wno-unused-parameter -Wno-missing-braces \
    -DRITMOTRON_VERSION="\"$VERSION\"" \
    -I"$OUT/shim" -I"$OBS_SRC/libobs" -I"$OBS_SRC/UI/obs-frontend-api" \
    -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
clang $ARCH "$OUT"/obj/*.o -bundle -undefined dynamic_lookup -lcurl \
  -o "$BUNDLE/Contents/MacOS/ritmotron"

cp -r "$ROOT/data/." "$BUNDLE/Contents/Resources/"
if [ -n "${MODEL_DIR:-}" ] && [ -d "$MODEL_DIR" ]; then
  cp -r "$MODEL_DIR" "$BUNDLE/Contents/Resources/modelo-es"
  "$ROOT/scripts/ajustar-modelo.sh" "$BUNDLE/Contents/Resources/modelo-es"
else
  echo "AVISO: sin modelo de voz; descarga vosk-model-small-es-0.42"
fi
cat > "$BUNDLE/Contents/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>ritmotron</string>
  <key>CFBundleIdentifier</key><string>com.darthpoti.ritmotron</string>
  <key>CFBundleExecutable</key><string>ritmotron</string>
  <key>CFBundlePackageType</key><string>BNDL</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>NSHumanReadableCopyright</key><string>Copyright (C) 2026 DarthPoti - GPL-3.0-or-later</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
</dict></plist>
PL
# firma local (sin cuenta de Apple Developer): necesaria para cargar en Apple Silicon
[ -f "$BUNDLE/Contents/MacOS/libvosk.dylib" ] && codesign --force --sign - "$BUNDLE/Contents/MacOS/libvosk.dylib"
codesign --force --deep --sign - "$BUNDLE"

cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/TERCEROS.md" "$OUT/$NAME/"
cat > "$OUT/$NAME/instalar.command" <<'SH'
#!/bin/bash
# Ritmotron by DarthPoti - instala el plugin para tu usuario (doble clic)
set -e
cd "$(dirname "$0")"
DEST="$HOME/Library/Application Support/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/ritmotron.plugin"
cp -R ritmotron.plugin "$DEST/"
xattr -r -d com.apple.quarantine "$DEST/ritmotron.plugin" 2>/dev/null || true
echo "Ritmotron instalado. Abre OBS y pon el filtro Ritmotron en tu micrófono."
SH
chmod +x "$OUT/$NAME/instalar.command"
cat > "$OUT/$NAME/LEEME-PRIMERO.txt" <<'TXT'
Ritmotron by DarthPoti - instalacion en Mac

1. Cierra OBS.
2. Haz doble clic en instalar.command.

Si macOS dice que no se puede abrir y ofrece "Trasladar a la papelera":
(pasa porque el plugin aun no esta firmado con un certificado de pago de Apple)
  a. Pulsa "Hecho" (no lo mandes a la papelera).
  b. Abre Ajustes del Sistema > Privacidad y seguridad, baja hasta el final
     y pulsa "Abrir igualmente" junto al aviso de instalar.command.
  c. Vuelve a hacer doble clic en instalar.command y pulsa "Abrir".

Si no aparece "Abrir igualmente":
  abre Terminal, escribe   xattr -dr com.apple.quarantine   (con un espacio
  al final), arrastra esta carpeta a la ventana, pulsa Intro y vuelve a abrir
  instalar.command.

Despues: en OBS, filtros del microfono > + > Ritmotron.
TXT
(cd "$OUT" && ditto -c -k --keepParent "$NAME" "$NAME.zip")
echo "Listo: $OUT/$NAME.zip"
