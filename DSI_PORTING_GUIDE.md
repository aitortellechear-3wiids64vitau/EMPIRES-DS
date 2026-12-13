# Guía de Portabilidad Multiplataforma — Empires DS (DSi, 3DS, PS Vita y Wii U)

## 1. Ports Homebrew Disponibles
Todos los ports comparten el motor táctico isométrico RTS, 10 civilizaciones, mapas por semilla única, molinos/granjas/campamentos, guardado binario `save.bin` y multijugador cross-play por UDP (`47777`) además de NiFi sin Wi-Fi entre Nintendo DS/DSi:

| Plataforma | Carpeta | Salida | Ruta de SD / Datos | Controles |
|---|---|---|---|---|
| **Nintendo DSi / DS** | `dsi-homebrew/` | `.dsi`, `.nds` | `sd:/EMPDS/` | Táctil inferior + D-Pad + A/B/X/Y/START/SELECT (sin L/R) |
| **Nintendo 3DS** | `3ds-homebrew/` | `.3dsx`, `.smdh` | `sd:/EMPDS/` | Táctil inferior + Circle Pad + D-Pad + A/B/X/Y/START/SELECT (sin L/R/ZL/ZR) |
| **PlayStation Vita** | `vita-homebrew/` | `.vpk` | `ux0:data/EMPDS/` | Táctil 480×272 + Sticks Izq/Der + D-Pad + X/O/[]/^/START/SELECT (sin L/R) |
| **Nintendo Wii U** | `wiiu-homebrew/` | `.rpx`, `.wuhb` | `sd:/EMPDS/` | TV + GamePad Táctil 480×272 + Sticks + D-Pad + A/B/X/Y/+/- (sin L/R/ZL/ZR) |

## 2. Compilación Automática en GitHub Actions
El workflow `.github/workflows/dsi-port.yml` compila en cada push o ejecución manual:
- **Web (`bun run build`)**
- **Nintendo DSi (`devkitpro/devkitarm:latest`)** → artefacto `empires-ds-rom`
- **Nintendo 3DS (`devkitpro/devkitarm:latest`)** → artefacto `empires-3ds-rom`
- **PS Vita (`vitasdk/vitasdk:latest`)** → artefacto `empires-vita-vpk`
- **Nintendo Wii U (`devkitpro/devkitppc:latest`)** → artefacto `empires-wiiu-rpx`

## 3. Reglas Compartidas de Arquitectura
- **Cero botones L / R / ZL / ZR:** Ninguna plataforma mapea gatillos traseros ni superiores para mantener compatibilidad total en hardware con gatillos averiados o sin uso.
- **Endianness en red:** Los paquetes `NetHeader`, `NetCmdPacket` y `NetSnapshotPacket` usan empaquetado Little Endian explícito en `wiiu-homebrew/source/net.c` para juego cruzado Wii U (PowerPC Big Endian) ↔ DSi/3DS/Vita (ARM Little Endian).
- **Audio desacoplado:** `in.mp3` en intro/menú, `1..3.mp3` en partida y `A.mp3` / `Y.mp3` / `l.mp3` como efectos independientes que no se apagan al silenciar la música.
