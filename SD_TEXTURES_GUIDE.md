# Texturas, Audio y Guardado en Tarjeta SD — Empires DS (DSi, 3DS, PS Vita y Wii U)

Las versiones homebrew de **Nintendo DSi (`.dsi`/`.nds`)**, **Nintendo 3DS (`.3dsx`)**, **PS Vita (`.vpk`)** y **Nintendo Wii U (`.rpx`/`.wuhb`)** cargan texturas personalizadas, música de menú/combate, efectos de sonido y partidas guardadas desde la misma estructura de carpetas `EMPDS/`.

## Rutas según consola
- **Nintendo DSi (`SD`):** `SD:/EMPDS/textures/`, `SD:/EMPDS/music/`, `SD:/EMPDS/save.bin`
- **Nintendo 3DS (`SD`):** `SD:/EMPDS/textures/`, `SD:/EMPDS/music/`, `SD:/EMPDS/save.bin`
- **Nintendo Wii U (`SD`):** `SD:/EMPDS/textures/`, `SD:/EMPDS/music/`, `SD:/EMPDS/save.bin`
- **PlayStation Vita (`ux0`):** `ux0:data/EMPDS/textures/`, `ux0:data/EMPDS/music/`, `ux0:data/EMPDS/save.bin`

## Reglas de formato de imágenes
- **Formato:** `.png` (8-bit RGB, RGBA, Escala de Grises o Paleta Indexada, sin entrelazado).
- **Transparencia:** Fondo transparente (canal Alpha) **o** color magenta puro (`#FF00FF`).
- **Tamaño máximo:** `64×64` píxeles (tamaños recomendados abajo).
- Si falta cualquier archivo PNG, el juego usa sprites pixel-art procedurales más brillantes y saturados.

---

## Lista exacta de las 33 texturas soportadas

### 1. Edificios y Obras (`32×32` o `48×48` px)
| Archivo | Edificio | Tamaño recomendado |
|---|---|---|
| `cu.png` | Centro Urbano | `48×48` o `32×32` |
| `casa.png` | Casa | `32×32` |
| `cuartel.png` | Cuartel | `32×32` |
| `galeria.png` | Galería de Tiro con Arco | `32×32` |
| `establo.png` | Establo | `32×32` |
| `herreria.png` | Herrería | `32×32` |
| `taller.png` | Taller de Maquinaria de Asedio | `32×32` |
| `muelle.png` | Muelle | `32×32` |
| `castillo.png` | Castillo | `48×48` o `32×32` |
| `torre.png` | Torre de Vigilancia | `32×32` |
| `muro.png` | Muro / Empalizada | `24×24` o `32×32` |
| `molino.png` | Molino (depósito de comida y mejora granjas) | `32×32` |
| `granja.png` | Granja (fuente de comida) | `32×32` |
| `maderero.png` | Campamento Maderero (depósito de madera) | `32×32` |
| `minero.png` | Campamento Minero (depósito de oro y piedra) | `32×32` |
| `construccion.png` | Cualquier edificio en construcción | `32×32` |

### 2. Personajes / Unidades (`24×24` o `32×32` px)
| Archivo | Unidad | Tamaño recomendado |
|---|---|---|
| `aldeano.png` | Aldeano | `24×24` o `32×32` |
| `milicia.png` | Milicia / Espadachín | `24×24` o `32×32` |
| `lancero.png` | Lancero / Piquero | `24×24` o `32×32` |
| `arquero.png` | Arquero | `24×24` o `32×32` |
| `guerrillero.png` | Guerrillero | `24×24` o `32×32` |
| `explorador.png` | Explorador a Caballo (si falta, usa `caballero.png`) | `32×32` |
| `caballero.png` | Caballero / Caballería | `32×32` |
| `unica.png` | Unidad Única del Castillo | `32×32` |

### 3. Vehículos de Asedio y Barcos (`32×32` px)
| Archivo | Vehículo / Barco | Tamaño recomendado |
|---|---|---|
| `ariete.png` | Ariete | `32×32` |
| `mangonel.png` | Mangonel / Catapulta | `32×32` |
| `pesquero.png` | Barco Pesquero | `32×32` |
| `galera.png` | Galera de Guerra | `32×32` |

### 4. Recursos y Entorno (`24×24` o `32×32` px)
| Archivo | Elemento del mapa | Tamaño recomendado |
|---|---|---|
| `arbol.png` | Árboles (150–180 de madera) | `24×24` o `32×32` |
| `roca.png` | Rocas / Montañas | `24×24` o `32×32` |
| `oro.png` (o `mina.png`) | Minas de Oro (100–150 de oro) | `24×24` o `32×32` |
| `piedra.png` | Canteras de Piedra (200–250 de piedra) | `24×24` o `32×32` |
| `bayas.png` | Arbustos de Bayas (220 de comida) | `24×24` o `32×32` |

---

## Música y Efectos de Sonido (`MP3` o `WAV`)
Coloca tus archivos dentro de `EMPDS/music/` (`ux0:data/EMPDS/music/` en Vita):

- **Música de Intro, Título y Menú (en bucle hasta pulsar Start):** `in.mp3` (o `in.wav`)
- **Música aleatoria en partida:** `1.mp3`, `2.mp3`, `3.mp3` (o `.wav`)
- **Efectos de sonido (NO se silencian al mutear la música):**
  - `A.mp3` (o `A.wav`): Aviso cuando atacan tus unidades o edificios.
  - `Y.mp3` (o `Y.wav`): Confirmación al dar una orden o iniciar una obra.
  - `l.mp3` (o `l.wav`): Sonido de obra, unidad o mejora completada.

### Conversión recomendada con `ffmpeg`
- **MP3:**
  ```bash
  ffmpeg -i entrada.mp3 -vn -map_metadata -1 -ac 1 -ar 22050 -b:a 96k salida.mp3
  ```
- **WAV PCM 16-bit signed Little Endian:**
  ```bash
  ffmpeg -i entrada.mp3 -vn -ac 1 -ar 22050 -c:a pcm_s16le salida.wav
  ```

---

## Menú, Semillas, Guardado y Multijugador Cross-Play
- **Intro → Título → Menú de 5 botones (`MAPA`, `JUEGO`, `PAIS`, `ONLINE`, `START`):**
  - En **MAPA** puedes elegir *Llanura*, *Islas*, *Paso Mont.*, *Tundra* o **Semilla** (genera mapas únicos aleatorios en bioma Pradera, Desierto o Nieve).
  - En **JUEGO** configuras rivales IA (`0..2`), dificultad (`Fácil`, `Normal`, `Difícil`, `Pacífico`) y carga de partida guardada.
  - En **PAIS** eliges tu civilización (con bonificación y unidad única) y el país de cada rival IA.
- **Guardado (`save.bin`):** Verifica tamaño exacto, cabecera `EMSV v2` y lectura de comprobación en SD / `ux0`.
- **Controles:** Exclusivamente sticks, cruceta D-Pad, táctil y botones frontales (**sin** usar `L`, `R`, `ZL` ni `ZR` en ninguna consola).
- **Multijugador:**
  - **DSi ↔ DSi sin Wi-Fi (NiFi):** Conexión inalámbrica directa Canal 10 sin router.
  - **Cross-Play Wi-Fi UDP (puerto `47777`):** Compatible entre **Nintendo DSi ↔ 3DS ↔ PS Vita ↔ Nintendo Wii U**.
