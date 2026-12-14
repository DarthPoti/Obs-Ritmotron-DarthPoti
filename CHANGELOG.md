# Historial de Ritmotron by DarthPoti

## 1.0.0-beta.3 (primera beta pública)
- **Nuevo desplegable «Salida de los avisos»**: eliges por qué salida de audio suenan los avisos (unos cascos, la salida de la placa, un cable de audio virtual...), para que no choquen con el sistema, el juego o el micro y no se oigan en el directo. Opciones: «Monitorización de OBS (de serie)», «Predeterminado del sistema» y cada salida que tenga el ordenador.
- Está en los ajustes del filtro (grupo Avisos) y en la ventana «¿Cómo?» del panel, con un botón ↻ para volver a buscar salidas si acabas de conectar algo. Si la salida elegida no está conectada, se avisa en esa ventana.
- La barra y el silencio de «Ritmotron · Avisos» en el Mezclador siguen mandando en el volumen, también con otra salida.
- La comprobación de que no se cuela en el directo mira la salida elegida: si tu audio del escritorio captura esa salida, no pita y te lo dice. La prueba con el tono suave se repite sola al cambiar de salida (sin emitir).
- Sonido propio por sistema: Windows (WASAPI), Mac (CoreAudio) y Linux (PulseAudio/PipeWire), sin librerías nuevas que instalar.
- Arreglado: abrir los ajustes del filtro mientras se probaba el pitido podía lanzar dos pruebas a la vez.

## 1.0.0-beta.2 (sin publicar, tras la prueba de DarthPoti)
- **Hablar es decir palabras**: el reconocedor de voz confirma 3 palabras seguidas antes de contar que hablas. Tararear, «mmm», toses, silbidos o ruidos ya no quitan el aviso de silencio. El semáforo lo enseña («suena, pero sin palabras»). Sin modelo de voz, hace falta más de 1 s de voz seguida.
- **Los mensajes sin atender ya no desaparecen solo por hablar.** Nueva opción (de serie activada): se dan por atendidos cuando los **lees en voz alta**. Siguen valiendo ✓, «Todo atendido», contestar con @nombre y decir su nombre (modo voz).
- **Los avisos suenan por una fuente propia, «Ritmotron · Avisos», en el Mezclador de audio** (volumen, silenciar y monitorización como cualquier fuente; se recuerdan al reiniciar OBS). Viene en «Solo monitorizar».
- Nueva ventana **«Cómo oír los avisos solo en tus cascos»** (botón ¿Cómo? del panel) con los pasos y el estado de la comprobación; la guía (paso 4) lo explica también.
- El pitido se comprueba solo (tono suave en tus cascos) al abrir OBS y al empezar una prueba, sin emitir; el resultado se guarda. Opción «Que suene igualmente aunque se cuele» (no recomendada).
- Volumen del pitido de serie al 70 %.
- Modelo de voz ajustado (frases de 6 s como máximo y búsqueda más corta) para que un sonido que no es habla no dispare la CPU; además, tope de CPU con descanso de 15 s.

## 1.0.0-beta.1 (sin publicar)
- Panel acoplable (Paneles › Ritmotron) con el estilo de la gama Tron: semáforo con el tiempo que llevas callado (verde, ámbar, rojo), nivel del micro con la raya de voz, último aviso que parpadea al llegar, mensajes sin atender con botón ✓ y «Todo atendido», próximo recordatorio y estado del chat.
- Ventana del resumen con gráfica minuto a minuto (voz, chat y avisos), resúmenes anteriores, «Abrir carpeta» y «Copiar texto». Se abre sola al acabar el directo (se puede quitar).
- Herramientas › CodePoti › Ritmotron: mostrar el panel, añadir Ritmotron a mi micrófono con un clic, resumen, pausar avisos (casilla), guía, buscar actualizaciones y aviso al iniciar.
- Atajos (Ajustes › Atajos): pausar/reanudar avisos de silencio y dar todo el chat por atendido.
- Guía inicial con capturas reales en español e inglés; avisos y resumen también en inglés (según el idioma de OBS).
- Instalador de Windows con la plantilla común CodePoti (C:\ProgramData\obs-studio\plugins\ritmotron) y actualizador integrado.
- Logo propio RITMO + TRON.

## 0.0.0-fase0
- Prueba técnica: detector de voz y silencios, chat sin atender (TotalChatron o conexión propia a Twitch, Kick y YouTube), recordatorios, resumen, pitido solo en cascos con comprobación de fugas y modo voz con Vosk bajo demanda.
