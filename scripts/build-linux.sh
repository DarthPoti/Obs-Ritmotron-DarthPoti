#!/usr/bin/env bash
# Ritmotron by DarthPoti - compila el plugin para Linux x86_64
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Requiere: gcc, g++, libobs-dev, libcurl4-openssl-dev, qt6-base-dev
# Uso: [VOSK_DIR=/ruta/con/libvosk.so] [MODEL_DIR=...] [VERSION=1.0.0] scripts/build-linux.sh
# Sin VOSK_DIR/MODEL_DIR el plugin funciona igual, sin modo voz.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION=${VERSION:-1.0.0-beta.3}
OBS_INC=${OBS_INC:-/usr/include/obs}
OUT="$ROOT/build/linux"
NAME="Ritmotron-$VERSION-linux-x86_64"
PKG="$OUT/$NAME"
rm -rf "$OUT"; mkdir -p "$PKG/ritmotron/bin/64bit" "$PKG/ritmotron/data" "$OUT/obj"
for f in "$ROOT"/src/*.c; do
  gcc -fPIC -O2 -std=gnu11 -Wall -Wno-unused-parameter -fvisibility=hidden \
    -DRITMOTRON_VERSION="\"$VERSION\"" -DRT_UPDATER_POSIX \
    -I"$OBS_INC" -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
QT="$(pkg-config --cflags Qt6Widgets)"
for f in "$ROOT"/src/*.cpp; do
  g++ -fPIC -O2 -std=c++17 -Wall -fvisibility=hidden $QT -I"$OBS_INC" -c "$f" -o "$OUT/obj/$(basename "${f%.cpp}").cpp.o"
done
g++ -shared "$OUT"/obj/*.o -o "$PKG/ritmotron/bin/64bit/ritmotron.so" \
  -lobs -lobs-frontend-api -lcurl -lm -lpthread -ldl $(pkg-config --libs Qt6Widgets)
cp -r "$ROOT/data/." "$PKG/ritmotron/data/"
if [ -n "${VOSK_DIR:-}" ] && [ -f "$VOSK_DIR/libvosk.so" ]; then
  cp "$VOSK_DIR/libvosk.so" "$PKG/ritmotron/bin/64bit/"
else
  echo "AVISO: sin libvosk.so (el modo voz no estará disponible)"
fi
if [ -n "${MODEL_DIR:-}" ] && [ -d "$MODEL_DIR" ]; then
  cp -r "$MODEL_DIR" "$PKG/ritmotron/data/modelo-es"
  "$ROOT/scripts/ajustar-modelo.sh" "$PKG/ritmotron/data/modelo-es"
else
  echo "AVISO: sin modelo de voz; descarga vosk-model-small-es-0.42"
fi
cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/TERCEROS.md" "$PKG/"
cat > "$PKG/instalar.sh" <<'SH'
#!/usr/bin/env bash
# Ritmotron by DarthPoti - instala el plugin para tu usuario
set -e
DEST="${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/ritmotron"
cp -r "$(dirname "$0")/ritmotron" "$DEST/"
echo "Ritmotron instalado en $DEST/ritmotron. Abre OBS y pon el filtro Ritmotron en tu micrófono."
SH
chmod +x "$PKG/instalar.sh"
(cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME")
echo "Listo: $OUT/$NAME.tar.gz"
