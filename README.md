# Ritmotron by DarthPoti

Plugin de OBS Studio que te avisa **solo a ti** del ritmo de tu directo:

- cuando llevas rato **sin hablar** (de serie 75 s, recomendado 60-90 s, libre);
- cuando hay **chat sin atender** (Twitch, Kick y YouTube; las preguntas, los mensajes que te nombran y los subs/raids/bits, antes);
- cuando toca un **recordatorio** (beber agua, estirar, el !discord...), esperando a que acabes la frase;
- y al acabar el directo te deja un **resumen**: cuánto hablaste, silencios más largos y mensajes que se quedaron sin respuesta.

Nada de esto sale en el directo: el pitido suena por la fuente **«Ritmotron · Avisos»** del Mezclador de audio, en **Solo monitorizar** (tus cascos), o por la **salida de audio que elijas** solo para los avisos (desplegable «Salida de los avisos»), y Ritmotron comprueba antes que ninguna captura de «Audio del escritorio» lo pueda meter en la emisión. Si no puede asegurarlo, no suena y el panel te explica cómo arreglarlo (botón **¿Cómo?**).

**Hablar es decir palabras**: con el reconocedor de voz incluido (en tu equipo, sin internet) hacen falta 3 palabras seguidas; tararear, «mmm», toses o ruidos no te quitan el aviso de silencio. Y **hablar de otra cosa no da por contestado un mensaje**: sale de «Sin atender» cuando lo lees en voz alta (opcional), con ✓, contestando con @nombre o diciendo su nombre.

<p align="center"><img src="assets/ritmotron-social-1280x640.png" alt="Ritmotron by DarthPoti" width="640"></p>

**Estado: 1.0.0-beta.3 (beta pública).** Descárgala en [Releases](https://github.com/DarthPoti/Obs-Ritmotron-DarthPoti/releases). Ver [docs/BETA3.md](docs/BETA3.md), [docs/BETA2.md](docs/BETA2.md), [docs/FASE1.md](docs/FASE1.md) y [CHANGELOG.md](CHANGELOG.md).

Autor: DarthPoti · Licencia GPL-3.0-or-later · Windows, macOS y Linux · OBS 30 o posterior.

## Uso de IA

Código hecho con ayuda de IA (Claude) y revisado por DarthPoti. Lo decimos siempre, sin esconderlo.

## Instalación

- **Windows**: ejecuta `Ritmotron-<versión>-windows-x64-instalador.exe` con OBS cerrado. Se instala en `C:\ProgramData\obs-studio\plugins\ritmotron\`. (A mano: copia las carpetas `obs-plugins` y `data` del zip dentro de la carpeta de OBS.)
- **macOS**: descomprime el zip y abre `instalar.command` (lee `LEEME-PRIMERO.txt` si macOS lo bloquea).
- **Linux**: descomprime el `.tar.gz` y ejecuta `instalar.sh`.

## Cómo se usa

1. Al abrir OBS sale la guía (también en Herramientas › CodePoti › Ritmotron › Guía de uso).
2. **Herramientas › CodePoti › Ritmotron › Añadir Ritmotron a mi micrófono** (o filtros del micro › **+** › **Ritmotron**). Ahí están todos los ajustes.
3. Escribe tu canal de Twitch, Kick y/o YouTube (o deja que lo lea de TotalChatron si lo tienes).
4. Pulsa **Probar pitido** con OBS sin emitir: te dice si el pitido se quedaría solo en tus cascos (también lo prueba solo al empezar una **Prueba**). Si se colaría, pulsa **¿Cómo?** en el panel.
5. Mira el panel **Ritmotron** mientras emites. Para probar sin emitir: botón **Prueba**.
6. Al acabar el directo se abre el **resumen** con su gráfica (se guardan todos).

Atajos opcionales en Ajustes › Atajos: «Ritmotron: pausar / reanudar avisos de silencio» y «Ritmotron: dar todo el chat por atendido».

## Voz

Ritmotron trae un reconocedor de voz pequeño (Vosk, en tu equipo, sin internet) que se usa para tres cosas, cada una con su casilla en el grupo **Voz** de los ajustes:

- **Solo cuenta como hablar si digo palabras** (de serie sí): 3 palabras seguidas. Sin el modelo de voz, cuenta cualquier sonido de voz de más de 1 segundo.
- **Dar por atendido un mensaje cuando lo leo en voz alta** (de serie sí): hacen falta varias palabras del mensaje, dichas después de que llegue y en pocos segundos (decir su nombre cuenta como una).
- **Dar por atendido a alguien cuando digo su nombre** (de serie no).

Si apagas las tres, el reconocedor no se carga. Gasta poco (~10 % de un núcleo hablando) y, si un sonido raro lo dispara, se toma 15 s de descanso para no cargar el equipo.

## Compilar

- Linux: `scripts/build-linux.sh` (libobs-dev, libcurl y qt6-base-dev).
- Windows: `scripts/build-ui-windows.cmd` en Windows con MSVC y el Qt de obs-deps (panel, resumen y guía: `ritmotron-ui.dll`), y el resto desde Linux con MinGW-w64: `OBS_LIBOBS=... UI_DLL=... scripts/build-windows.sh` (también hace el instalador si hay NSIS).
- macOS: `OBS_SRC=... QT_DIR=... scripts/build-macos.sh`.
- Pruebas: `tests/test_ritmo.c` (núcleo), `tests/e2e.sh` (libobs, voces y chat simulado, fugas del pitido con PulseAudio) y `tests/obs_panel.sh` (OBS de verdad con interfaz).
- Marca y guía: `tools/marca/hacer.sh`, `tools/guia/capturas.sh` + `tools/guia/gen.py`.
