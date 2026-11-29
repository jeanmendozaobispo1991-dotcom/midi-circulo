# Compositor (v0.1)

VST3 instrumento con piano interno para armar progresiones de acordes
(círculo de quintas, Armonía Clásica/Ampliada, séptimas) y arrastrar el MIDI al piano roll de FL Studio.

## 1. Compilar en GitHub (sin instalar nada)

1. Crea una cuenta en github.com y un repositorio nuevo (privado está bien).
2. Sube TODO el contenido de esta carpeta a la raíz del repositorio.
   - Lo mejor es **GitHub Desktop** (arrastras la carpeta y haces Commit + Push).
   - Si subes desde la web y la carpeta oculta `.github` no se sube, crea el archivo a mano:
     *Add file → Create new file*, nombre `.github/workflows/build.yml`, y pega el contenido de abajo.
3. Ve a la pestaña **Actions**. La compilación arranca sola (o pulsa *Build → Run workflow*). Tarda unos 10 min.
4. Cuando termine en verde, entra a esa ejecución y baja `Compositor-Windows` de **Artifacts** (es un zip).
5. Dentro, en la carpeta `VST3`, está `Compositor.vst3`.

## 2. Instalar

Copia `Compositor.vst3` (es una carpeta) a `C:\Program Files\Common Files\VST3\`

En FL Studio: *Options → Manage plugins → Find installed plugins* (con "Verify" activado).
Luego añádelo desde *Add → Compositor*.

## 3. Uso

- Elige tonalidad, Mayor/Menor, Armonía Clásica o Ampliada, y Séptimas.
- Clic en un acorde de la paleta: se añade a la línea de tiempo y suena con el piano interno.
- Clic en un bloque para seleccionarlo: **Anterior/Siguiente** cambia solo ese acorde, **± 1 tiempo** cambia su duración.
- **Reproducir** usa el BPM del proyecto de FL.
- **Arrastra la franja ámbar** al piano roll de FL (o usa *Exportar .mid*).
- La ventana se redimensiona arrastrando la esquina.

Si no suena en FL: abre los ajustes del wrapper del plugin (icono de engranaje) y revisa la opción
de desactivar el procesamiento cuando no hay señal ("Smart disable").

## 4. Qué trae la v0.1 y qué falta

Incluye: tonalidad mayor/menor, 7 grados + acordes de color (Ampliada), séptimas, línea de tiempo con duraciones,
voces automáticas (inversión y octava por menor movimiento), piano interno, reproducción con BPM del proyecto,
arrastrar/exportar MIDI, ventana redimensionable y guardado con el proyecto. Cambiar de tonalidad transpone los acordes.

Falta (próximas versiones): varias secciones, círculo de quintas dibujado, huecos/silencios, candado,
inversión y octava manual, piano roll interno, "Sugerir progresiones" con A/B/C, y reglas de sugerencia
por función armónica (ahora "Siguiente" recorre la paleta en orden).

Probado: las fuentes compilan con JUCE 8.0.4 en Linux. No se ha probado dentro de FL Studio todavía.

## build.yml (por si hay que crearlo a mano)

```yaml
name: Build
on:
  push:
  workflow_dispatch:
jobs:
  build:
    runs-on: windows-latest
    steps:
      - uses: actions/checkout@v4
      - name: Configure
        run: cmake -B build
      - name: Build
        run: cmake --build build --config Release --parallel
      - name: Upload
        uses: actions/upload-artifact@v4
        with:
          name: Compositor-Windows
          path: build/Compositor_artefacts/Release
```
