# Ritmotron by DarthPoti · Fase 0 (prueba técnica)

Fecha: 10 de diciembre de 2026. Versión: 0.0.0-fase0 (sin publicar).

Autor: DarthPoti. Declaración: código hecho con ayuda de IA (Claude) y revisado por DarthPoti.

## Qué hay

- **Filtro de audio «Ritmotron»** para el micro. No cambia el audio: solo mide si hablas.
- **Detector de voz** propio: el umbral va 14 dB por encima del ruido de fondo, que es el nivel más bajo de los últimos 6 s. Un ventilador o el aire acondicionado pasan a ser «fondo» en unos segundos; los clics del teclado no cuentan como voz. También se puede fijar el nivel a mano.
- **Aviso de silencio** a los 75 s de serie (deslizador de 15 a 600 s; recomendado 60-90) y repetición si sigues callado (60 s de serie). Pausa automática con el micro silenciado, en las escenas de descanso que elijas y con un botón.
- **Chat sin atender**:
  - Lee de **TotalChatron** si está instalado (todas sus redes, sin abrir conexiones propias) o con **conexión propia** a Twitch (IRC anónimo), Kick (WebSocket público de su web, no oficial) y YouTube (lectura pública, beta). Son los mismos conectores de TotalChatron (mismo autor).
  - Cada mensaje se clasifica: **normal**, **pregunta** («?», «¿», «cómo...», «alguien...»), **te nombra** (tus apodos o tu canal) o **evento** (subs, raids, bits, Super Chat). Los bots, los comandos (!algo), las reacciones («jajaja», «gg», emojis) y tus propios mensajes no cuentan.
  - Un mensaje queda **atendido** si hablas 2,5 s después de que llegue (normales) o 6 s (preguntas, menciones y eventos), si le contestas por el chat con @nombre o con el botón «Atendido». Si no, aviso a los 45 s (normales) o 25 s (importantes). Como mucho un aviso de chat cada 20 s, agrupado («ToniFPS (kick, te nombra): «...» · 2 sin atender»).
- **Modo voz** (opcional, apagado de serie): Vosk small en tu equipo. Si dices el nombre de alguien con mensajes pendientes, quedan atendidos. Con el modo voz, las preguntas, menciones y eventos de gente cuyo apodo conoce el modelo solo se dan por contestados así. **libvosk solo se carga si activas el modo voz.**
- **Recordatorios**: «45 | Bebe agua», uno por línea, contando desde que empiezas a emitir. Si estás hablando, esperan a la pausa (como mucho 30 s).
- **Resumen** al acabar el directo (o al quitar el filtro): duración, cuánto hablaste, silencios largos (los 3 peores con la hora), chat atendido y sin atender (con la lista de preguntas/menciones/eventos que se quedaron sin respuesta), avisos y una gráfica de voz por minuto. Se guarda en `plugin_config/ritmotron/resumenes/` (.txt en español e inglés y .csv por minuto).
- **Pitido solo en tus cascos** (ver abajo) y señales `ritmotron_aviso` y `ritmotron_resumen` para el panel de la fase 1.

## El pitido nunca sale en el directo (lo más importante de la fase 0)

El pitido es una fuente privada con «Solo monitorizar»: OBS la manda al dispositivo de monitorización y la quita de lo que se emite y se graba. Hay que ponerla en un canal de salida libre para que OBS procese su audio (sin eso no suena; comprobado).

**Hallazgo**: si una fuente de «Audio del escritorio» captura el mismo dispositivo que la monitorización (lo normal si no has tocado nada: todo en «Predeterminado»), el pitido entraría en el directo por esa captura. OBS 31+ solo evita oírlo doble, no evita que se emita. En Mac, la captura de ScreenCaptureKit no oye a OBS. Por eso Ritmotron:

1. **Comprobación fija** (sin sonido): si el dispositivo de monitorización es el de alguna captura de salida activa y sin silenciar → **no suena**.
2. Si uno es «Predeterminado» y el otro uno concreto, no se puede saber → **no suena hasta probar**.
3. **Probar pitido** (solo sin emitir ni grabar): un tono suave de 1 kHz y se escucha si aparece en esas capturas. El resultado vale mientras no cambien los dispositivos.

Si no puede sonar, el aviso queda en el panel (fase 1) y el registro lo explica.

## Pruebas

| Prueba | Resultado |
| --- | --- |
| Núcleo (tests/test_ritmo.c): voz/ruido/teclado, silencios, pausa, chat, prioridades, modo voz, caducados, recordatorios, resumen | 67 de 67 |
| OBS real + voz España (Piper davefx) + chat simulado, modo voz | OK: 3 avisos de silencio a 26/85/100 s (esperados 26/85/100), chat a 22/52/78 s, recordatorio a 60 s, «toni» nombrado, resumen guardado |
| OBS real + voz México (Piper claude), modo voz | OK: además nombra a «dark» (2 de 2) |
| OBS real + voz México, sin modo voz | OK: la pregunta se da por contestada al hablar 6 s |
| Mezcla de salida (lo que se emite/graba) en todos los casos | RMS 0,000000: el pitido no entra |
| Lo que llega a los «cascos» (PulseAudio, salida falsa) | 8 pitidos en 104 s |
| Audio del escritorio captura los cascos | No suena (2 avisos bloqueados) y la prueba con sonido lo confirma |
| Monitorización «Predeterminado» frente a captura concreta | No suena sin probar; la prueba detecta la fuga |
| Monitorización a otro dispositivo | Suena; la prueba da OK |
| Chat de verdad (tests/chat_vivo.c, 45-60 s) | Twitch 81 mensajes, Kick 138, YouTube 49; clasificados (preguntas, menciones, subs como evento) |
| Consumo (prueba de 105 s, todo el proceso de prueba) | Sin modo voz: 2,3 s de CPU (≈2 % de un núcleo) y 40 MB. Con modo voz: 9,3 s (≈9 %) y 148 MB (modelo de voz) |
| Windows (CI) | Compila con MinGW; la DLL carga con la obs.dll de OBS 33.0.1 y libvosk.dll carga desde la carpeta del plugin |
| macOS (CI) | Compila universal (arm64 + x86_64) y firma local |

Con la voz de España, «dark» se oyó como «boca»: se le escapa alguno, como ya se midió en WelcomeTron. No hubo ningún nombre falso.

## Cuidado con OBS (normas de la gama Tron)

- Nada de os_atomic_* de libobs (con MinGW no carga en Windows): `src/atomico.h`.
- Nunca se llama a OBS con un candado propio cogido; los avisos, señales y archivos van fuera del candado.
- Módulo fijado en memoria. Al quitar el filtro o cerrar OBS: conexiones de chat sin esperas, hilo de vigilancia ≤ 0,25 s y, si el modelo de voz se está cargando (1-2 s, no se puede cortar), no se espera: el hilo se libera solo.

## Lo que falta probar

- **Tu directo real**: tu micro con el juego de fondo y tu chat. Es lo que decide los valores de serie.
- Windows y Mac con OBS abierto de verdad (en CI se compila y se carga la DLL).

## Fase 1 (1.0.0-beta.1, sin publicar)

Panel acoplable gama Tron (semáforo de ritmo, contador de silencio, lista de pendientes con botón «Atendido», aviso visual), ventana de resumen con gráfica, atajo de pausa, Herramientas › CodePoti › Ritmotron, guía inicial es/en con imágenes, instalador común CodePoti (ProgramData), actualizador, logo RITMO + TRON azul, textos de los avisos en inglés.
