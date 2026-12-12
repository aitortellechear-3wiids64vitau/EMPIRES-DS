# Texturas Personalizadas en Tarjeta SD — Empires DS (Nintendo DSi)

La ROM de título DSi `empires-ds.dsi` (y el híbrido `empires-ds.nds`) **no incluye texturas PNG incrustadas** para mantenerse ligera y permitirte usar tus propios gráficos directamente desde la tarjeta SD de tu Nintendo DSi.

## Ruta en la tarjeta SD
Crea la siguiente carpeta en la raíz de tu tarjeta SD:
```
SD:/EMPDS/textures/
```

## Reglas de formato
- **Formato:** `.png` (8-bit RGB, RGBA, Escala de Grises o Paleta Indexada, sin entrelazado).
- **Transparencia:** Usa fondo transparente (canal Alpha) **o** color magenta puro (`#FF00FF`).
- **Tamaño máximo:** `64×64` píxeles (tamaños recomendados abajo).
- **Nota:** No necesitas poner texturas para el paisaje (hierba, arena, agua, árboles, minas ni bayas); el terreno se genera proceduralmente. Si falta cualquier archivo, el juego usa automáticamente sprites pixel-art procedurales.

---

## Lista exacta de archivos que debes meter en `SD:/EMPDS/textures/`

### 1. Edificios (`32×32` o `48×48` px)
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

### 2. Personajes / Unidades (`24×24` o `32×32` px)
| Archivo | Unidad | Tamaño recomendado |
|---|---|---|
| `aldeano.png` | Aldeano | `24×24` o `32×32` |
| `milicia.png` | Milicia / Espadachín | `24×24` o `32×32` |
| `lancero.png` | Lancero / Piquero | `24×24` o `32×32` |
| `arquero.png` | Arquero | `24×24` o `32×32` |
| `guerrillero.png` | Guerrillero | `24×24` o `32×32` |
| `explorador.png` | Explorador a Caballo (unidad inicial) | `32×32` |
| `caballero.png` | Caballero / Caballería | `32×32` |
| `unica.png` | Unidad Única del Castillo | `32×32` |

### 3. Vehículos de Asedio y Barcos (`32×32` px)
| Archivo | Vehículo / Barco | Tamaño recomendado |
|---|---|---|
| `ariete.png` | Ariete | `32×32` |
| `mangonel.png` | Mangonel / Catapulta | `32×32` |
| `pesquero.png` | Barco Pesquero | `32×32` |
| `galera.png` | Galera de Guerra | `32×32` |

> Las unidades voltean horizontalmente automáticamente al caminar o atacar hacia la izquierda.

---

## Música Aleatoria en Tarjeta SD (`MP3` o `WAV`)
Coloca hasta 3 pistas en esta carpeta:
```
SD:/EMPDS/music/1.mp3  (o 1.wav)
SD:/EMPDS/music/2.mp3  (o 2.wav)
SD:/EMPDS/music/3.mp3  (o 3.wav)
```

### Conversión recomendada para que suene nítido y sin tirones en Nintendo DSi:
- **Si usas `.mp3`:**
  - Frecuencia: **22050 Hz**
  - Canales: **Mono** (1 canal)
  - Bitrate: **64 kbps o 96 kbps CBR** (tasa constante, MPEG-1/2 Layer 3)
  - Sin carátula ni metadatos ID3 (`-vn -map_metadata -1`)
  - Comando `ffmpeg`:
    ```bash
    ffmpeg -i entrada.mp3 -vn -map_metadata -1 -ac 1 -ar 22050 -b:a 96k 1.mp3
    ```
- **Alternativa sin consumo de CPU (`.wav`):**
  - **WAV PCM 16-bit signed (Little Endian), 22050 Hz, Mono**:
    ```bash
    ffmpeg -i entrada.mp3 -vn -ac 1 -ar 22050 -c:a pcm_s16le 1.wav
    ```

El juego precarga la pista en los 16 MB de RAM de la DSi y reproduce aleatoriamente cualquiera disponible (puedes silenciar o cambiar de pista desde el **Menú de Pausa** con `START`).

---

## Guardado en SD, Modo Reposo y Previsualización
- **Menú de Pausa (`START`):** Reanudar, **Guardar en SD (`SD:/EMPDS/save.bin`)**, **Cargar de SD**, silenciar/cambiar música MP3, intercambiar pantallas (`X`) y volver al menú.
- **Modo Reposo:** Al cerrar la tapa de la Nintendo DS/DSi entra en suspensión por hardware y pausa la música hasta abrirla de nuevo.
- **Previsualización de edificios:** Antes de confirmar una construcción verás los rombos verdes/rojos de ocupación en el mapa.
- **Selección con `A`:** Pulsa `A` sobre una unidad amiga para seleccionarla (`2× A` selecciona todo el grupo cercano).

---

## Multijugador Local en Nintendo DSi

### Opción A — Multijugador Local SIN Wi-Fi (NiFi directo DS ↔ DS)
1. En la DSi 1 elige **SIN WIFI: CREAR (NIFI DS)** y pulsa **A / START**.
2. En la DSi 2 elige **SIN WIFI: UNIRSE (NIFI DS)** y pulsa **A**.
3. Al detectarse ambas consolas por radio directa (Canal 10, sin router), la DSi 2 pulsa **A** y la DSi 1 pulsa **START** para comenzar.

### Opción B — Multijugador LAN Wi-Fi (con Router / WFC)
1. Configura la conexión Wi-Fi (WFC) en ambas Nintendo DSi conectadas al mismo router (sin aislamiento AP).
2. En la DSi 1 elige **LAN WIFI: CREAR SALA** y pulsa **START / A**.
3. En la DSi 2 elige **LAN WIFI: UNIRSE A SALA**, pulsa **A** al detectar al Host y la DSi 1 pulsa **START** para empezar.

