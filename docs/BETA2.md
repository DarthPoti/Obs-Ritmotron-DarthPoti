# Ritmotron 1.0.0-beta.2: cambios tras la prueba de DarthPoti

Ritmotron by DarthPoti · 12-12-2026 · sin publicar (no hay release).

## Lo que pidió DarthPoti

1. Los mensajes sin atender no deben desaparecer solo por hablar. Tienen que quitarse cuando los lees en directo, y eso debe ser una opción de los ajustes.
2. Los avisos no se oían. Tienen que ir en una fuente aparte, con una explicación de cómo oírlos solo en los cascos y no en el directo.
3. Hablar es decir 3-4 palabras seguidas. Un tarareo o un sonido no cuentan.

## Qué se ha hecho

### 1. Mensajes sin atender

- Hablar ya **no** atiende ningún mensaje. En el núcleo queda la opción `habla_atiende_s`, a 0 de serie y sin casilla en los ajustes.
- Nueva casilla **«Dar por atendido un mensaje cuando lo leo en voz alta»**, activada de serie. Va en el grupo «Voz».
- Cómo sabe si lo lees:
  - el reconocedor libre (todas las palabras del modelo Vosk small) apunta lo que dices;
  - de cada mensaje se quitan las palabras corrientes («que», «de», «bueno», «vale»...), las risas y los emojis;
  - según cuántas palabras queden, hay que decir 1 (si queda 1), 2 (de 2 a 3), 3 (de 4 a 6) o 4 (más de 6);
  - tienen que ser palabras dichas después de que llegue el mensaje y en menos de 12 s;
  - decir el nombre de quien lo escribió cuenta como una;
  - se compara cómo suenan («usas» y «usaz» valen igual).
- Hablar de otra cosa no lo quita. Probado: decir «eso lo he hecho mil veces en esta partida» no atiende «cómo has hecho eso». Decir «mario pregunta cómo has hecho eso» sí.
- Siguen valiendo ✓, «Todo atendido», contestar con @nombre y decir su nombre (modo voz). El resumen cuenta «leyéndolos en voz alta».

### 2. Avisos que se oyen

- Los avisos suenan por una fuente propia, **«Ritmotron · Avisos»** (en inglés «Ritmotron · Alerts»), que sale en el **Mezclador de audio**:
  - con su barra se sube o se baja el volumen, y se puede silenciar;
  - en Propiedades avanzadas de audio se ve su monitorización;
  - viene en «Solo monitorizar»;
  - lo que cambies se guarda en `fuente-avisos.json` y se recupera al abrir OBS. Comprobado: al reiniciar no sale duplicada.
- En la beta 1, la fuente era privada y no se veía. Con el audio del escritorio y la monitorización en «Predeterminado» (lo más normal), Ritmotron detectaba que el pitido se colaría y no pitaba. Además, en caso de duda solo lo comprobaba al pulsar «Probar pitido». Probablemente por eso no se oía nada.
- Ahora el pitido **se comprueba solo**, sin emitir: al abrir OBS (4 s después), al empezar una prueba y antes del primer aviso. Suena un tono suave en los cascos y el resultado se guarda.
- Nueva ventana **«Cómo oír los avisos solo en tus cascos»**: se abre con el botón «¿Cómo?» del panel y desde Herramientas › CodePoti › Ritmotron. Tiene el estado de la comprobación, los pasos y el botón «Probar pitido». La solución recomendada en Windows es quitar el «Audio del escritorio» y capturar el juego, Discord, etc. con «Captura de audio de aplicación».
- El panel siempre dice por dónde suena el pitido, o por qué no suena (se colaría, sin comprobar o la fuente sin monitorización).
- Nueva opción «Que suene igualmente aunque se cuele en el directo», apagada de serie y no recomendada.
- Volumen de serie del pitido: 70 % (antes 50 %).

### 3. Hablar de verdad

- Con el reconocedor libre, solo cuenta como hablar cuando se oyen **3 palabras de verdad seguidas** en menos de 5 s:
  - no cuentan «eh», «mmm», letras sueltas como «w» o «m», ni la misma palabra repetida;
  - valen los resultados parciales, para no esperar al final de la frase.
- Mientras sigues hablando, sigue contando. Si pasan 6 s sin palabras nuevas, lo que suena ya no es hablar. Por ejemplo, si te pones a tararear después de hablar, el contador de silencio empieza desde la última palabra.
- El semáforo enseña «suena, pero sin palabras» cuando hay sonido de voz sin palabras.
- Casilla **«Solo cuenta como hablar si digo palabras»**, activada de serie. Sin el modelo de voz, o con la casilla quitada, vale un sonido de voz de más de 1,2 s (antes bastaban 0,15 s).
- Modelo de voz ajustado (`scripts/ajustar-modelo.sh`):
  - frases de 6 s como máximo;
  - max-active de 1500 y beam de 9.
  - Motivo: con un tarareo sintético, el reconocedor libre llegaba a gastar el 250 % de CPU. Ahora gasta entre el 7 y el 18 %, y con las voces de prueba reconoce exactamente las mismas palabras.
- Además hay un tope: si el reconocedor gasta más del 40 % de un núcleo, se salta el audio 15 s. Nunca bloquea OBS, porque va en su propio hilo.

## Pruebas

- Núcleo (`tests/test_ritmo.c`): **84/84**. Hay pruebas nuevas de relleno, tarareo, frases con retraso, resultados parciales, lectura, opción apagada y vuelta al sonido sin reconocedor.
- libobs con voces y chat simulado (`tests/e2e.sh`): **8/8**.
  - Modo voz, España y México.
  - Palabras y lectura sin modo voz: la pregunta de Toni se atiende al leerla en voz alta.
  - **Tarareos, silbidos y toses durante todo el directo**: 0 s hablando y avisos de silencio a los 20, 35, 50... s.
  - Sin modelo de voz.
  - Fuga, duda y monitorización segura. La mezcla que se emite tiene RMS 0 en todos los casos.
- OBS 30 de verdad con interfaz:
  - la fuente aparece en el mezclador;
  - el panel dice «suena, pero sin palabras» al tararear;
  - hablar reinicia el contador;
  - reiniciar OBS no duplica la fuente;
  - OBS se cierra con 0 fugas de memoria y sin el aviso «Not all sources were cleared».
- CPU de todo el proceso de prueba con el reconocedor: ~6 % de un núcleo, igual hablando que tarareando. Memoria: +150 MB por el modelo. Sin el modelo: ~1 % y 48 MB.

## Pendiente

- Que DarthPoti lo pruebe en su Windows con OBS 33:
  - si el pitido suena en los cascos y no en el directo;
  - si los mensajes se quitan al leerlos;
  - si tararear deja de contar.
- El modelo de voz es español. En inglés, la detección de palabras funciona peor; si no va bien, se puede quitar la casilla.
