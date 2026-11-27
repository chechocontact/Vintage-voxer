# Vintage Voxer

Plugin VST3 2 en 1 para voces e instrumentos (C++20, JUCE 9.0.5, CMake), con la estética de **Vintage Maker** (gabinete de madera, placas de metal cepillado, letras crema grabadas y luces ámbar).

Tiene **dos secciones independientes**, que no se mezclan:

| Sección | Inspirada en | Qué hace |
|---|---|---|
| **01 BACKVERB** | Backverb (Yoshi Audio) | Reverb inverso: captura un sonido y crea el *swell* que sube hasta él |
| **02 STUTTERVOX** | StutterVox (Yoshi Audio) | Stutter vocal a tempo: captura la voz, eliges una palabra y la repite en la rejilla |

Cada sección tiene su propia captura, su propio render y su propia escucha previa. Solo una sección graba o suena a la vez.

> Versión **1.0.0** (V1.0). Uso personal. No se distribuye. Es una recreación propia del funcionamiento de esos plugins (descrito en sus páginas públicas); no usa código, sonidos ni gráficos de Yoshi Audio.

![Vista previa de la interfaz](docs/preview.png)

## Estado

| Parte | Estado |
|---|---|
| Núcleo de audio sin JUCE (captura, reverb inverso, palabras, stutter, efectos, escucha previa, WAV) | **Implementado y probado en Linux** (`CoreTests`: 309 comprobaciones, con ASan/UBSan) |
| Plugin JUCE (procesador, render en segundo plano, arrastrar al DAW) | **Escrito, sin compilar todavía**: aquí no había JUCE ni red. Lo compila el CI de GitHub |
| Interfaz (madera y metal de Vintage Maker) | **Escrita, sin compilar todavía.** `docs/preview.png` es una vista previa dibujada con las mismas medidas del código, no una captura del plugin |
| Instalador | Script listo (Inno Setup); lo genera el CI |
| FL Studio | **Sin probar** |

## Cómo se usa

### 01 BACKVERB

1. Pulsa **CAPTURE** y reproduce la pista con la voz o el instrumento. Pulsa **STOP** cuando termine la frase (máximo 20 s).
2. Ajusta el *swell* y escúchalo con **PREVIEW** (se repite en bucle mientras ajustas).
3. Arrastra **DRAG TO DAW** a una pista. Coloca el clip para que **termine** justo donde empieza el sonido (la línea punteada marca ese punto).

| Control | Valores | Efecto |
|---|---|---|
| Source | Vocal / Instrument | Vocal: tipo *plate*, sin graves. Instrument: tipo *hall*, más grande y con graves |
| Length | 1/4, 1/2, 1 compás | Duración del *swell*, sincronizada al tempo del DAW |
| Size | 0–100 % | Tamaño de la sala y cuánto se alarga la cola |
| Tone | 0–100 % | Oscuro ↔ brillante |
| Width | 0–100 % | 0 = mono, 50 % = natural, 100 % = extra ancho |
| Tremolo Rate | Off, 1/8, 1/16, 1/32 | Tremolo a tempo. **Si está activo, Length queda fijo en 1/2 compás** (igual que Backverb) |
| Depth | 0–100 % | De pulso suave a corte marcado |
| Output | −24 a +12 dB | Nivel del clip. El *swell* se iguala al pico del sonido capturado |
| + DRY | encendido/apagado | El clip sigue con el sonido original: se coloca un *swell* antes y reemplaza la parte |

### 02 STUTTERVOX

1. Pulsa **CAPTURE**, reproduce la voz y pulsa **STOP**. El plugin lee el tempo del DAW y separa las palabras.
2. Haz clic en una palabra de la forma de onda (o usa ◀ ▶).
3. Ajusta y escucha con **PREVIEW**.
4. Arrastra **DRAG TO DAW** y suéltalo **en un tiempo** (*beat*): el clip dura un número exacto de pasos, así que cae en la rejilla.

| Control | Valores | Efecto |
|---|---|---|
| Repeats | 2, 4, 8 | Número de repeticiones |
| Rate | 1/4, 1/8, 1/16, 1/32 y sus tresillos (1/4T, 1/8T, 1/16T, 1/32T) | Duración de cada repetición. El tresillo dura 2/3 del valor recto. Los rectos están en la columna izquierda del selector y los tresillos en la derecha |
| Gate | 25–100 % | Cuánto suena de cada paso (el resto es silencio) |
| Fade | Off, Fade In, Fade Out | Las repeticiones suben o bajan de nivel |
| Pan | 0–100 % | Las repeticiones se alternan izquierda/derecha |
| Type | None, Phone, Chorus, Backverb | Efecto sobre las repeticiones (no sobre la palabra final) |
| Amount | 0–100 % | Cantidad del efecto. Con **Backverb** se añade un *swell* de 1/4 de compás delante: suelta el clip 1/4 de compás antes del tiempo |
| Output | −24 a +12 dB | Nivel del clip |
| + WORD | encendido/apagado | La palabra completa suena después de las repeticiones |

### Placa inferior

- **STATUS**: confirma cada acción y dice el siguiente paso.
- **MUTE IN**: silencia la entrada mientras suena PREVIEW (activo por defecto).
- **OUT**: ganancia de salida del plugin, con medidor.
- **HOST TEMPO** (arriba a la derecha): el tempo que usan la duración del *swell* y la rejilla del stutter.

Los WAV arrastrados (24 bits, estéreo, a la frecuencia de la sesión) se guardan en `Documentos\Vintage Voxer\Exports` (menú ☰ → *Open exports folder*). No se borran solos, porque los proyectos del DAW pueden seguir usándolos. Un clic sobre DRAG TO DAW, sin arrastrar, abre el archivo en el Explorador.

## Compilar en Windows 11 (Visual Studio 2022, x64)

Descomprime el proyecto en una **ruta corta** (por ejemplo `C:\dev\VintageVoxer`).

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

O ejecuta `scripts\build-windows.bat` (Debug y Release, pruebas e instalador si Inno Setup 6 está instalado).

- Resultado: `build\VintageVoxer_artefacts\Release\VST3\Vintage Voxer.vst3` (es una carpeta).
- Para FL Studio: copia esa carpeta a `C:\Program Files\Common Files\VST3\` y usa *Options → Manage plugins → Find more plugins*.

Solo el núcleo, sin JUCE: `cmake -S . -B build-core -DVV_BUILD_PLUGIN=OFF`.

## GitHub Actions (CI)

Igual que en Vintage Maker: `.github/workflows/build.yml` compila el núcleo en Linux con ASan/UBSan y el VST3 en Windows (Debug y Release), ejecuta `CoreTests`, pasa **pluginval** (strictness 10) y genera el instalador `VintageVoxer-1.0.0-Setup.exe`.

```bat
cd C:\dev\VintageVoxer
git init -b main
git add .
git commit -m "Vintage Voxer 1.0.0"
git remote add origin https://github.com/<usuario>/VintageVoxer.git
git push -u origin main
```

Artefactos: `VintageVoxer-VST3-windows-Release` y `VintageVoxer-Installer-windows`.

## Arquitectura

```text
Source/
├── Core/                     SIN JUCE
│   ├── CaptureRecorder.h       graba la entrada (búfer reservado en prepareToPlay, estados atómicos)
│   ├── ClipExchange.h          pasa clips al hilo de audio sin bloqueos y sin liberar memoria en él
│   ├── PreviewPlayer.h         escucha previa en bucle, con rampas y remuestreo lineal
│   ├── Clip.h, Settings.h, Tempo.h, ParameterIds.h
│   ├── WavEncoder.h            WAV PCM 24 bits (probado byte a byte)
│   └── SmoothedValue.h, DenormalGuard.h, LevelMeter.h   (de Vintage Maker)
├── DSP/                      SIN JUCE — render fuera del hilo de audio
│   ├── SwellReverb.*           FDN de 8 líneas (misma familia que el reverb de Vintage Maker)
│   ├── BackverbRenderer.*      invertir → reverb → invertir la cola; longitud a tempo, tremolo, ancho, tono
│   ├── Segmentation.*          inicio del sonido y detección de palabras
│   └── StutterRenderer.*       repeticiones en la rejilla, gate, fade, pan, Phone/Chorus/Backverb
├── Plugin/
│   ├── Parameters.*            parámetros del host (APVTS) ↔ ajustes del núcleo
│   └── RenderWorker.*          hilo de render en segundo plano (un trabajo pendiente por sección)
├── PluginProcessor.*         audio: captura + entrada + escucha previa; temporizador: capturas, renders, exportar
├── PluginEditor.*            gabinete, cabecera, dos secciones, placa inferior
└── UI/
    ├── Theme/                  Palette, Textures, VintageLookAndFeel (de Vintage Maker)
    ├── Components/             ParamKnob, ChoiceSelector, ToggleControls, LevelSlider (de Vintage Maker),
    │                           TransportButton, DragTile, WaveformDisplay (nuevos)
    └── Modules/                ModuleSection (de Vintage Maker, con zona reservada), VoxSection
```

**Hilos.** El audio solo graba, deja pasar la entrada y reproduce clips ya hechos: no reserva memoria ni usa bloqueos. El hilo de mensajes (30 Hz) recoge capturas terminadas, vigila los parámetros (espera 80 ms para agrupar cambios) y manda trabajos al hilo de render. El render publica el resultado; el audio recibe su propia copia mediante `ClipExchange`. Esto evita la duda de `std::atomic<std::shared_ptr>` de SHARED_DEVELOPMENT_STANDARDS §2.6: solo hay intercambios de punteros simples, sin bloqueo en x64 (`ClipExchange::isLockFree()` lo comprueba en las pruebas).

## Limitaciones conocidas

- **La captura no se guarda en el proyecto del DAW**: al reabrir el proyecto, los parámetros vuelven pero hay que capturar otra vez. Los WAV exportados sí quedan en disco.
- **El tempo** es el que informa el DAW. Si el DAW no informa ninguno, se usa 120 BPM.
- **La detección de palabras** depende de pausas o bajadas de nivel. En frases muy ligadas puede juntar dos palabras: elige la más cercana o captura una frase más corta.
- La captura graba la entrada del plugin: pon Vintage Voxer en la pista de la voz (insert), no en un bus de envío.
- El arrastre de archivos al DAW (*external drag and drop*) depende del DAW. FL Studio admite soltar WAV en el Playlist, pero **no está probado** con este plugin.
