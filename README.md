# VocalSuite Pro

## Compilar en GitHub
Sube el contenido de esta carpeta a la raíz de un repositorio (incluida `.github/`).
En la pestaña **Actions**, descarga los artefactos de Windows (VST3) y macOS (VST3 + AU).

## Compilar en local
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

## Instalar
- Windows: `C:\Program Files\Common Files\VST3\`
- macOS: `~/Library/Audio/Plug-Ins/VST3/` y `~/Library/Audio/Plug-Ins/Components/`
  Sin notarizar: ejecuta `xattr -cr "ruta del plugin"`.

## Alcance de esta versión
- Diseño propio inspirado en hardware clásico, sin logotipos ni marcas de terceros.
- Pitch shifter granular sincronizado al periodo (añade unos 15 ms de latencia).
- FORMANT desplaza una resonancia; no es preservación real de formantes.
- El oversampling 2x se aplica a la saturación del preamp.
- +48V es decorativo. La cola de reverb en pantalla es ilustrativa.
- Air a 40 kHz se limita por debajo de Nyquist.
- DAW con SYNC: TIME se ajusta a la división más cercana.

JUCE se distribuye bajo AGPLv3 o licencia comercial: revísalo antes de distribuir.
