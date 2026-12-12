#!/usr/bin/env bash
# Ritmotron by DarthPoti - ajusta el modelo de voz:
#  - confirma las palabras antes (fin de frase tras pausas mas cortas). Sin
#    esto, el modelo espera hasta 1 s de silencio y las palabras llegan tarde;
#  - frases de 6 s como mucho y busqueda mas corta (max-active 1500, beam 9):
#    con sonidos que no son habla (tararear) el reconocedor libre llegaba a
#    gastar 2,5 nucleos; asi se queda en ~15 % y con la voz acierta igual
#    (medido con las voces de prueba).
# Uso: scripts/ajustar-modelo.sh carpeta/del/modelo
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
CONF="$1/conf/model.conf"
[ -f "$CONF" ] || { echo "no existe $CONF" >&2; exit 1; }
sed -i.bak -E \
  -e 's/(--endpoint\.rule2\.min-trailing-silence=).*/\10.15/' \
  -e 's/(--endpoint\.rule3\.min-trailing-silence=).*/\10.3/' \
  -e 's/(--endpoint\.rule4\.min-trailing-silence=).*/\10.6/' \
  -e 's/(--max-active=).*/\11500/' \
  -e 's/(--beam=).*/\19.0/' \
  "$CONF"
rm -f "$CONF.bak"
grep -q 'rule1.min-trailing-silence' "$CONF" || echo '--endpoint.rule1.min-trailing-silence=1.0' >> "$CONF"
grep -q 'rule5.min-utterance-length' "$CONF" || echo '--endpoint.rule5.min-utterance-length=6' >> "$CONF"
echo "modelo ajustado: $CONF"
