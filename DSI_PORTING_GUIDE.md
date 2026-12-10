# Guía de Portabilidad a Nintendo DSi (TWL) y GitHub — Empires DS

## 1. Arquitectura de Hardware Nintendo DSi vs Web 256×192
Este proyecto ya respeta las restricciones exactas de pantalla y controles de Nintendo DS / DSi:
- **Resolución nativa:** Doble pantalla exacta de `256 × 192` píxeles (`DS_W = 256`, `DS_H = 192`).
- **Sin botones L ni R:** Todo el control se basa en pantalla táctil (`touchRead`), cruceta D-Pad (`KEY_UP/DOWN/LEFT/RIGHT`) y botones frontales `A / B / X / Y / START / SELECT`.
- **Modo DSi (16 MB RAM + 133 MHz ARM9):** En Nintendo DSi (modo TWL con `libnds` / `BlocksDS`), dispones de 16 MB de RAM principal (frente a los 4 MB de la DS original), ideal para almacenar el mapa de `56×56` tiles, tablas de pathfinding A* preasignadas y sprites en VRAM (`VRAM_A_MAIN_SPRITE`, `VRAM_C_SUB_BG`).

## 2. Mapeo de Módulos al Port en C / C++ (`BlocksDS` / `devkitARM`)
| Módulo Web (`src/game/`) | Equivalente Nintendo DSi (`dsi-homebrew/source/`) |
|---|---|
| `renderer.ts` (Pantalla Juego) | Motor 2D Principal (`REG_DISPCNT`, BG2 bitmap/tiled 16bpp + OAM 128 sprites) |
| `renderer.ts` (Pantalla HUD) | Sub-motor (`REG_DISPCNT_SUB`, `consoleInit` / tiles HUD + minimapa en VRAM_C) |
| `sprites.ts` | Conversión con `grit` a `.img.bin` / `.pal.bin` (4bpp/8bpp paletas por equipo) |
| `pathfinding.ts` | A* en memoria estática (`int16_t openHeap[3136]`) sin `malloc` por frame |
| `audio.ts` | Maxmod (`mmEffect`) o PSG/ADPCM directo en ARM7 |
| `server.ts` (LAN WebSocket) | `dswifi` (`Wifi_InitDefault`, sockets UDP/TCP en puerto local o NiFi) |

## 3. Subir a GitHub y activar CI
```bash
git init
git add .
git commit -m "Empires DS: RTS 256x192 con multijugador LAN y base DSi"
git branch -M main
git remote add origin https://github.com/TU_USUARIO/empires-ds.git
git push -u origin main
```
El archivo `.github/workflows/dsi-port.yml` compila automáticamente tanto la versión web como la ROM nativa `dsi-homebrew/empires-ds.nds` usando `devkitpro/devkitarm:latest` y la deja disponible para descargar en **GitHub → Actions → empires-ds-rom**.
