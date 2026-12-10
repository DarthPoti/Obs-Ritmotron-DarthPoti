; Ritmotron by DarthPoti - instalador para Windows (NSIS) con la plantilla común CodePoti
; Copyright (C) 2026 DarthPoti
; SPDX-License-Identifier: GPL-3.0-or-later
;
; makensis -DVERSION=1.0.0-beta.1 -DPKG=<carpeta del paquete> -DOUTFILE=<exe> ritmotron.nsi
; El panel y la guía (ritmotron-ui.dll) van dentro de data\; libvosk.dll (modo voz) junto a ritmotron.dll.

!define CP_ID     "ritmotron"
!define CP_NOMBRE "Ritmotron"
!define CP_FRASE  "el plugin de OBS que te avisa en privado de silencios largos, chat sin atender y recordatorios"
!define CP_VOSK
!define CP_TERCEROS

!include "${__FILEDIR__}\codepoti-instalador.nsh"
