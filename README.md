# Ritmotron by DarthPoti

Plugin de OBS Studio que te avisa **solo a ti** del ritmo de tu directo:

- cuando llevas rato **sin hablar** (de serie 75 s, recomendado 60-90 s, libre);
- cuando hay **chat sin atender** (Twitch, Kick y YouTube; las preguntas, los mensajes que te nombran y los subs/raids/bits, antes);
- cuando toca un **recordatorio** (beber agua, estirar, el !discord...), esperando a que acabes la frase;
- y al acabar el directo te deja un **resumen**: cuánto hablaste, silencios más largos y mensajes que se quedaron sin respuesta.

Nada de esto sale en el directo: el pitido suena por la **monitorización** de OBS (tus cascos) y Ritmotron comprueba antes que ninguna captura de «Audio del escritorio» lo pueda meter en la emisión. Si no puede asegurarlo, no suena y el aviso queda solo en el panel.

**Estado: fase 0 (prueba técnica), sin publicar.** Ver [docs/FASE0.md](docs/FASE0.md).

Autor: DarthPoti · Licencia GPL-3.0-or-later · Windows, macOS y Linux.

Declaración: código hecho con ayuda de IA (Claude) y revisado por DarthPoti.

## Cómo se usa (fase 0)

1. Instala el paquete de tu sistema (en Windows, copia las carpetas `obs-plugins` y `data` dentro de la carpeta de OBS).
2. En OBS, filtros de tu micrófono › **+** › **Ritmotron**.
3. Escribe tu canal de Twitch, Kick y/o YouTube (o deja que lo lea de TotalChatron si lo tienes).
4. Pulsa **Probar pitido** con OBS sin emitir: te dice si el pitido se quedaría solo en tus cascos.
5. Para probar sin emitir: **Empezar / terminar prueba**. Los avisos salen en el registro de OBS (`[Ritmotron] AVISO`) y, si está permitido, con pitido.

## Modo voz (opcional)

Si lo activas, Ritmotron reconoce cuando dices el nombre de alguien del chat (Vosk, en tu equipo, sin internet) y da sus mensajes por atendidos. Las preguntas y menciones solo se dan por contestadas así (o con el botón, o contestando por el chat con @nombre). El reconocedor solo se carga si activas el modo voz.

## Compilar

- Linux: `scripts/build-linux.sh` (libobs-dev y libcurl).
- Windows (desde Linux con MinGW-w64): `OBS_LIBOBS=... scripts/build-windows.sh`.
- macOS: `OBS_SRC=... scripts/build-macos.sh`.
- Pruebas: `tests/test_ritmo.c` (núcleo) y `tests/e2e.sh` (OBS real, voces y chat simulado, fugas del pitido con PulseAudio).
