# Ritmotron by DarthPoti · Fase 1 (1.0.0-beta.1, sin publicar)

Fecha: 2026-12-10 · Autor: DarthPoti (código hecho con ayuda de IA, Claude) · Licencia GPL-3.0-or-later

La fase 0 demostró que el núcleo funciona (silencios, chat, recordatorios, pitido solo en cascos, modo voz). La fase 1 le pone la interfaz común de la gama Tron y lo deja listo para que DarthPoti lo pruebe en su OBS. **No hay release**: se publicará cuando él lo pida.

## Qué hay nuevo

| Pieza | Qué hace |
| --- | --- |
| Panel acoplable (Paneles › Ritmotron) | Semáforo con el tiempo que llevas callado (verde < 50 % del aviso, ámbar, rojo al pasarlo), nivel del micro con la raya donde empieza la voz, último aviso que parpadea 12 s con el color de su tipo (y hace parpadear OBS en la barra de tareas si no está delante), mensajes sin atender (preguntas, menciones y eventos primero) con ✓ por persona y «Todo atendido», próximo recordatorio, de dónde lee el chat y estado del modo voz. Botones Pausa, Ajustes, Prueba, Probar pitido, Resumen y Guía. Si aún no vigila ningún micro, un botón lo pone con un clic. La primera vez se muestra solo, flotando a la derecha de OBS. |
| Ventana del resumen | Gráfica minuto a minuto: barras de voz (azul, ámbar si poca, rojo si callado), línea de mensajes del chat y rombos de avisos, con detalle al pasar el ratón. Texto del resumen en el idioma de OBS, lista de resúmenes anteriores, «Abrir carpeta», «Copiar texto». Se abre sola al acabar el directo (casilla para quitarlo). Mientras emites muestra el directo en curso y se refresca cada 5 s. |
| Herramientas › CodePoti › Ritmotron | Mostrar el panel · Añadir Ritmotron a mi micrófono (busca el Mic/Aux o la primera captura de entrada de audio en uso, pone el filtro y abre sus ajustes) · Resumen del directo · Pausar avisos de silencio (casilla) · Guía de uso · Buscar actualizaciones · Aviso de actualizaciones al iniciar. |
| Atajos | Ajustes › Atajos: «Ritmotron: pausar / reanudar avisos de silencio» y «Ritmotron: dar todo el chat por atendido». Se guardan con la colección de escenas. |
| Guía inicial | 7 pasos + novedades, ventana Qt común (atrás/adelante, imágenes) en español e inglés con capturas reales de OBS (tools/guia/capturas.sh y gen.py). |
| Inglés | Avisos («You have been quiet for 75 s»...), resumen, panel, guía y menús según el idioma de OBS. |
| Instalador Windows | Plantilla común CodePoti: C:\ProgramData\obs-studio\plugins\ritmotron (o OBS portátil), limpia copias antiguas, registra en Agregar o quitar programas, desinstalador. |
| Actualizador | El común de la gama Tron (GitHub Releases, betas solo si tienes beta, SHA-256). |
| Marca | Icono propio (el semáforo del panel: anillo azul que pasa a rojo y el pulso de la voz), RITMO claro + TRON azul #3e8fd6, portada 1280×640, imágenes del instalador. tools/marca/hacer.sh. |

## Arquitectura

- El plugin (C) solo comparte con la parte Qt una tabla de funciones C con estructuras planas (src/ui-api.h): `estado` (lo pide el panel 4 veces por segundo, copia en un búfer suyo), acciones (pausa, prueba, atender, probar pitido, añadir al micro, abrir ajustes) y resúmenes.
- En Windows la parte Qt (panel, resumen, guía, menú CodePoti) va en `ritmotron-ui.dll`, compilada con MSVC como el Qt de OBS; el resto sigue siendo MinGW. En Mac y Linux va dentro del plugin.
- Nada nuevo corre en el hilo de audio. El panel solo lee; los cambios van con los candados de siempre.
- Variables de prueba (solo para capturas y CI): `RITMOTRON_DEMO`, `RITMOTRON_DEMO_FIN`, `RITMOTRON_DEMO_PAUSA`, `RITMOTRON_ABRIR_PANEL`, `RITMOTRON_ABRIR_RESUMEN`, `RITMOTRON_ABRIR_FILTROS`.

## Pruebas hechas

| Prueba | Resultado |
| --- | --- |
| Núcleo (tests/test_ritmo.c) | 71/71 (4 nuevas: avisos en inglés y singulares «1 reacción», «1 message») |
| Prueba completa con libobs (tests/e2e.sh: voces Piper, chat simulado, PulseAudio con cascos y salida falsos) | 6/6 casos; lo emitido con RMS 0 (el pitido nunca sale); fuga y «sin comprobar» bloquean el pitido como en la fase 0 |
| OBS 30 de verdad con interfaz (tests/obs_panel.sh, Xvfb) | Filtro puesto solo en el micro, prueba vigilando, aviso de chat, resumen guardado y abierto, OBS se cierra con Ctrl+Q entero y con «Number of memory leaks: 0» |
| Panel a ojo (capturas) | Hablar 2-3 s después de un mensaje normal lo da por atendido; las preguntas y menciones siguen hasta 6 s de voz; el semáforo pasa a ámbar a la mitad; el aviso de pitido sin comprobar sale con audio del escritorio en «Predeterminado» y monitor concreto |
| Windows de verdad (CI, windows-latest) | ritmotron.dll, ritmotron-ui.dll (con el Qt de OBS 33.0.1: están rt_dock_create, rt_resumen_show, ct_guide_qt_show, ct_codepoti_menu_add...) y libvosk.dll cargan junto a la obs.dll de OBS 33.0.1. El instalador /S deja todo en C:\ProgramData\obs-studio\plugins\ritmotron (guía es/en, modelo de voz, logo), aparece en Agregar o quitar programas y el desinstalador lo borra entero |
| macOS (CI) | Binario universal arm64 + x86_64 con el panel dentro, firma local válida |

CI: ejecución 48527572854 (commit 9f1f638), los 5 trabajos en verde: linux, ui-windows, windows, windows-prueba y macos.

## Pendiente

- Prueba de DarthPoti en su OBS 33 (Windows): panel, aviso que parpadea, resumen al acabar, instalador.
- Probar el panel en un Mac de verdad (en CI solo se compila y se comprueba el paquete).
- Publicar (release, repo público, CodePoti Suite, aviso a Juanjo) solo cuando él lo pida.
