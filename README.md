# HEBERIX EQ

Ecualizador paramétrico de 8 bandas en formato VST3 (C++17 + JUCE 8.0.8).

## Compilar

Necesitas CMake 3.22 o superior, Git y un compilador de C++17. CMake descarga JUCE 8.0.8 la
primera vez (requiere internet). Si ya lo tienes, añade `-DJUCE_DIR=/ruta/a/JUCE`.
Ejecuta los comandos dentro de la carpeta `heberix-eq`.

### Windows (Visual Studio 2022 con "Desarrollo para el escritorio con C++")

```bat
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Copia la carpeta `build\HeberixEQ_artefacts\Release\VST3\HEBERIX EQ.vst3` completa a
`C:\Program Files\Common Files\VST3\` (pide permisos de administrador).

### macOS (Xcode y sus herramientas de línea de comandos)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cp -R "build/HeberixEQ_artefacts/Release/VST3/HEBERIX EQ.vst3" ~/Library/Audio/Plug-Ins/VST3/
```

Un binario compilado en otro equipo y sin firmar puede quedar bloqueado por Gatekeeper.
Para uso propio: `xattr -dr com.apple.quarantine "<ruta al .vst3>"` y, si hace falta,
`codesign --force --deep -s - "<ruta al .vst3>"`. Para distribuirlo hay que firmar y notarizar.

### Linux (Ubuntu/Debian)

```sh
sudo apt install build-essential cmake git libfreetype-dev libfontconfig1-dev libx11-dev \
     libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libasound2-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
xvfb-run -a ctest --test-dir build --output-on-failure   # sin xvfb-run si hay escritorio
mkdir -p ~/.vst3 && cp -R "build/HeberixEQ_artefacts/Release/VST3/HEBERIX EQ.vst3" ~/.vst3/
```

### Sin compilador propio: GitHub Actions

Sube esta carpeta como raíz de un repositorio de GitHub. `.github/workflows/build.yml` compila en
Windows y macOS y deja el VST3 descargable en la pestaña **Actions** (sección *Artifacts*).

## Cargarlo en el DAW

Instala el `.vst3`, abre el DAW, vuelve a escanear los plugins e inserta **HEBERIX EQ** (fabricante
Heberix, categoría EQ) en una pista de audio. FL Studio, Reaper, Ableton Live, Cubase y Studio One
admiten VST3; Logic Pro y Pro Tools no.

## Uso

| Acción | Resultado |
|---|---|
| Arrastrar un nodo | Horizontal: frecuencia. Vertical: ganancia |
| Rueda sobre un nodo | Q |
| Doble clic en un nodo | Ganancia a 0 dB |
| Doble clic en un mando | Valor por defecto |
| Doble clic en un valor | Escribirlo (`2.5k`, `-3`, `0.7`) |
| Icono junto a BAND | Tipo de filtro |
| TRIM | Ganancia de salida (-24 a +12 dB) |
| Clic en el medidor | Borra el aviso rojo de saturación |

Un `*` junto al nombre del preset indica que lo has modificado. Para volver a plano, elige **Plano**.

Presets: Plano, Vocal equilibrado, Voz: presencia y aire, Bombo con pegada, Guitarra limpia,
Master suave, Efecto teléfono. Son puntos de partida: ajústalos escuchando tu material.

## Estructura

| Ruta | Contenido |
|---|---|
| `Source/DSP/Svf.h` | Coeficientes, filtro y respuesta en frecuencia (sin JUCE) |
| `Source/DSP/EqEngine.h` | Cadena de 8 bandas, suavizado, bypass y trim (sin JUCE) |
| `Source/Parameters.*` | Parámetros automatizables y su lectura |
| `Source/Presets.*` | Presets |
| `Source/PluginProcessor.*` | Integración con el host y estado |
| `Source/PluginEditor.*`, `Source/UI/` | Interfaz |
| `tests/` | Pruebas del motor y del plugin |

## Decisiones técnicas

- **Filtro SVF TPT** (Andrew Simper): se mantiene estable al modularlo. La curva usa la misma
  función de transferencia que el audio.
- **Suavizado**: frecuencia, ganancia y Q se interpolan en 30 ms y los coeficientes se recalculan cada
  16 muestras. Cambiar de tipo hace un fundido de unos 10 ms a señal seca y otros 10 de vuelta.
- **Una sola fuente de verdad**: nodos, mandos, automatización y presets leen y escriben los mismos
  parámetros.
- **Hilo de audio**: sin asignaciones ni bloqueos en el motor; la medición usa atómicos.
- **Ventana**: lienzo de 1672 x 896 escalado con proporción fija, entre el 50 % y el 150 %.

## Limitaciones

- Sin sobremuestreo: cerca de Nyquist las campanas y shelves se estrechan respecto a un EQ analógico
  (más notable a 44.1/48 kHz). La curva muestra la respuesta real.
- High-pass y low-pass son solo de 12 dB/octava. Con Q alta resuenan mucho (hasta unos +25 dB).
- No hay limitador. El procesamiento interno en coma flotante no recorta, pero la salida puede superar
  0 dBFS: usa TRIM y vigila el medidor.
- El medidor mide picos de muestra, no true-peak ni LUFS.
- La automatización se aplica una vez por bloque (con suavizado), no con precisión de muestra.
- Ganancia limitada a ±12 dB, igual que la escala del gráfico.
- Solo mono o estéreo. Sin analizador de espectro, mid/side, solo de banda ni deshacer.
- Los presets viven dentro del plugin, no en la lista de programas del host; no se guardan presets
  de usuario (usa los del DAW).

## Licencias

JUCE se distribuye bajo AGPLv3 o licencia comercial. Antes de distribuir el plugin, revisa las
condiciones en <https://juce.com/>. "VST" es una marca de Steinberg.
