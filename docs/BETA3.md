# Ritmotron 1.0.0-beta.3: elegir la salida de audio de los avisos

Ritmotron by DarthPoti · 14-12-2026 · primera beta pública (release v1.0.0-beta.3 en GitHub).

## Lo que pidió DarthPoti

> Añadimos en ritmotron un desplegable para seleccionar por qué salida de audio lo queremos, así podemos elegir uno que no esté en conflicto con el sistema, el juego, el micro, etc y no suena en el directo.

## Qué se ha hecho

- Nuevo ajuste **«Salida de los avisos»** (grupo Avisos de los ajustes del filtro y ventana «¿Cómo?» del panel):
  - **Monitorización de OBS (de serie)**: como en la beta 2, por la fuente «Ritmotron · Avisos» en «Solo monitorizar».
  - **Predeterminado del sistema**.
  - **Cada salida del ordenador**, con el mismo nombre que en OBS (Ajustes › Audio › Avanzado).
- Con otra salida, Ritmotron toca los avisos él mismo por esa salida (Windows WASAPI, Mac CoreAudio/AudioQueue, Linux PulseAudio/PipeWire con `libpulse-simple` cargada solo si hace falta). Lo hace en un hilo propio: abrir la salida nunca frena OBS.
- La fuente «Ritmotron · Avisos» sigue en el Mezclador: su barra y su botón de silencio valen también para la otra salida.
- **Que no se cuele:** la comprobación de fuga usa la salida elegida en vez del dispositivo de monitorización. Si el Audio del escritorio captura esa salida, no pita. Al cambiar de salida, sin emitir, se repite sola la prueba del tono suave.
- Si la salida elegida falla (desconectada, ocupada), sale en el registro y en la ventana «¿Cómo?»; si no está conectada al abrirla, el desplegable la muestra como «(no conectada)».
- Textos y guía (paso 4 y novedades) en español e inglés.
- Arreglado: OBS llama al cambio de un ajuste también al abrir la ventana de ajustes; ahora solo se prueba si la salida cambia de verdad y nunca hay dos pruebas a la vez ni dos fuentes de avisos.

## Pruebas

- Núcleo: 84/84.
- Con libobs de verdad y PulseAudio con dos salidas falsas («cascos» y «otra»):
  - Monitorización en «cascos», que captura el Audio del escritorio, y salida de avisos «otra»: la prueba dice que no se cuela, suenan los avisos (4 pitidos grabados en «otra») y la mezcla emitida tiene RMS 0.
  - Salida de avisos «cascos», capturada por el Audio del escritorio: la prueba detecta la fuga y no pita.
  - Los casos de la beta 2 (fuga, predeterminado, otro dispositivo, voces, tarareos, sin modelo) siguen bien.
- Windows: compila con MinGW y la DLL solo pide a obs.dll funciones de OBS (CI la carga con OBS 33.0.1 e instala con el instalador común).
