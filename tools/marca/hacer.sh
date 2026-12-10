#!/bin/sh
# Ritmotron by DarthPoti - regenera logo, icono .ico, portada e imágenes del instalador
# Requiere python3 con pillow.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d)
python3 "$ROOT/tools/marca/marca.py" "$T"
cp "$T"/ritmotron-icono-1024.png "$T"/ritmotron-logo-512.png "$T"/ritmotron-social-1280x640.png "$T"/ritmotron-logo.png "$ROOT/assets/"
cp "$T/logo-ritmotron.png" "$ROOT/data/"
cp "$T/ritmotron.ico" "$ROOT/installer/"
python3 "$ROOT/tools/instalador/instalador_gama_tron.py" "$ROOT/tools/marca/fonts" "$T/ritmotron-icono-1024.png" "$ROOT/installer" RITMO TRON
rm -rf "$T"
echo "marca lista"
