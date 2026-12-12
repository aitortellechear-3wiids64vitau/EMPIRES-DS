import { CIVILIZATIONS } from './civs';
import {
  AGE_SHORT,
  BUILD_MENU_ORDER,
  BUILDING_DATA,
  TECH_DATA,
  UNIT_DATA,
  getAdjustedBuildingCost,
  getAdjustedTechCost,
  getAdjustedUnitCost,
  getEffectiveUnitStats,
  getTechMinAge,
} from './data';
import {
  canAfford,
  canPlaceBuilding,
  getAvailableTechsForBuilding,
  getAvailableUnitsForBuilding,
  getFogLevel,
  getPlayerState,
} from './engine';
import {
  TILE_H,
  TILE_W,
  drawBuildingSprite,
  drawIsoDiamond,
  drawResourceNode,
  drawTerrainTile,
  drawUnitSprite,
  getTeamPalette,
  worldToIso,
} from './sprites';
import {
  Building,
  BuildingType,
  FactionOwner,
  GameState,
  ResourceCost,
  Stance,
  TechId,
  TopScreenButton,
  TouchActionMode,
  Unit,
  UnitType,
} from './types';

export const DS_W = 256;
export const DS_H = 192;

export interface UIRuntimeState {
  perspectiveOwner: FactionOwner;
  selectedUnitIds: number[];
  selectedBuildingId: number | null;
  buildModeType: BuildingType | null;
  buildPaletteOpen: boolean;
  touchActionMode: TouchActionMode;
  dragBox: { x1: number; y1: number; x2: number; y2: number } | null;
  hoverWorld: { wx: number; wy: number; tx: number; ty: number } | null;
  speedMultiplier: number;
  paused: boolean;
  hoveredInfoText: string | null;
}

export interface BottomTouchButton {
  id: string;
  x: number;
  y: number;
  w: number;
  h: number;
  label: string;
  active?: boolean;
}

export function getBottomTouchButtons(ui: UIRuntimeState): BottomTouchButton[] {
  return [
    { id: 'idle_vill', x: 4, y: 172, w: 36, h: 16, label: 'ALD?' },
    { id: 'tc', x: 42, y: 172, w: 30, h: 16, label: 'C.U.' },
    { id: 'build_toggle', x: 74, y: 172, w: 38, h: 16, label: 'OBRA', active: ui.buildPaletteOpen || !!ui.buildModeType },
    {
      id: 'mode_toggle',
      x: 114,
      y: 172,
      w: 44,
      h: 16,
      label: ui.touchActionMode === 'move' ? 'MOVER' : ui.touchActionMode === 'attack_move' ? 'ATAC' : 'ORDEN',
      active: ui.touchActionMode !== 'smart',
    },
  ];
}

export function renderGameWorldScreen(
  ctx: CanvasRenderingContext2D,
  state: GameState,
  ui: UIRuntimeState,
  time: number
) {
  const perspective = ui.perspectiveOwner;
  const pState = getPlayerState(state, perspective);

  ctx.fillStyle = '#070B14';
  ctx.fillRect(0, 0, DS_W, DS_H);

  const camIso = worldToIso(state.cameraX, state.cameraY);
  const offsetX = DS_W * 0.5 - camIso.sx;
  const offsetY = DS_H * 0.5 - camIso.sy;
  const N = state.mapSize;

  // 1. Isometric Tiles
  for (let ty = 0; ty < N; ty++) {
    for (let tx = 0; tx < N; tx++) {
      const tile = state.tiles[ty * N + tx];
      const iso = worldToIso(tx, ty);
      const sx = iso.sx + offsetX;
      const sy = iso.sy + offsetY;
      if (sx < -TILE_W || sx > DS_W + TILE_W || sy < -TILE_H - 12 || sy > DS_H + TILE_H) {
        continue;
      }

      const fog = getFogLevel(tile, perspective);
      if (fog === 0) {
        drawIsoDiamond(ctx, Math.round(sx), Math.round(sy), TILE_W, TILE_H, '#070B14');
        continue;
      }

      drawTerrainTile(ctx, sx, sy, tile.terrain, tile.variant, time);

      if (state.treatyRemaining > 0 && (tx + ty === N || tx + ty === N - 1)) {
        drawIsoDiamond(
          ctx,
          Math.round(sx),
          Math.round(sy),
          TILE_W,
          TILE_H,
          'rgba(56, 189, 248, 0.16)',
          'rgba(56, 189, 248, 0.55)'
        );
      }

      if (fog === 1) {
        drawIsoDiamond(ctx, Math.round(sx), Math.round(sy), TILE_W, TILE_H, 'rgba(7, 11, 20, 0.52)');
      }
    }
  }

  // 2. Z-Sorted Drawables
  interface DrawItem {
    depth: number;
    draw: () => void;
  }
  const drawables: DrawItem[] = [];

  for (const b of state.buildings) {
    if (b.hp <= 0 || b.type !== 'farm') continue;
    const tile = state.tiles[b.ty * N + b.tx];
    if (!tile) continue;
    const fog = getFogLevel(tile, perspective);
    if (fog === 0) continue;
    if (b.owner !== perspective && fog < 2) continue;
    const iso = worldToIso(b.tx, b.ty);
    const sx = iso.sx + offsetX;
    const sy = iso.sy + offsetY;
    if (sx < -40 || sx > DS_W + 40 || sy < -30 || sy > DS_H + 30) continue;
    drawables.push({
      depth: b.tx + b.ty + 0.1,
      draw: () => {
        drawBuildingSprite(ctx, b, sx, sy, time, perspective);
        if (ui.selectedBuildingId === b.id) {
          drawIsoDiamond(ctx, Math.round(sx), Math.round(sy), TILE_W, TILE_H, 'rgba(96,165,250,0.18)', '#60A5FA');
        }
      },
    });
  }

  for (const r of state.resources) {
    if (r.amount <= 0) continue;
    const tx = Math.max(0, Math.min(N - 1, r.tx));
    const ty = Math.max(0, Math.min(N - 1, r.ty));
    const tile = state.tiles[ty * N + tx];
    if (!tile) continue;
    const fog = getFogLevel(tile, perspective);
    if (fog === 0) continue;
    if ((r.type === 'sheep' || r.type === 'deer') && fog < 2) continue;
    const iso = worldToIso(r.x, r.y);
    const sx = iso.sx + offsetX;
    const sy = iso.sy + offsetY;
    if (sx < -24 || sx > DS_W + 24 || sy < -28 || sy > DS_H + 28) continue;

    drawables.push({
      depth: r.x + r.y,
      draw: () => {
        drawResourceNode(ctx, r, sx, sy, time, perspective);
        if (fog === 1) {
          ctx.fillStyle = 'rgba(7,11,20,0.45)';
          ctx.fillRect(Math.round(sx - 6), Math.round(sy - 18), 12, 18);
        }
      },
    });
  }

  for (const b of state.buildings) {
    if (b.hp <= 0 || b.type === 'farm') continue;
    const tile = state.tiles[b.ty * N + b.tx];
    if (!tile) continue;
    const fog = getFogLevel(tile, perspective);
    if (fog === 0) continue;
    if (b.owner !== perspective && fog < 2 && !b.built) continue;
    const iso = worldToIso(b.tx, b.ty);
    const sx = iso.sx + offsetX;
    const sy = iso.sy + offsetY;
    if (sx < -64 || sx > DS_W + 64 || sy < -64 || sy > DS_H + 64) continue;

    drawables.push({
      depth: b.tx + b.ty + b.size * 0.85,
      draw: () => {
        drawBuildingSprite(ctx, b, sx, sy, time, perspective);
        const isSel = ui.selectedBuildingId === b.id;
        if (isSel || b.hp < b.maxHp) {
          const bw = b.size * 16;
          const bx = Math.round(sx - bw * 0.5);
          const by = Math.round(sy - 26);
          ctx.fillStyle = '#0F172A';
          ctx.fillRect(bx - 1, by - 1, bw + 2, 4);
          ctx.fillStyle = b.owner === perspective ? '#22C55E' : '#EF4444';
          ctx.fillRect(bx, by, Math.max(1, Math.round((bw * b.hp) / b.maxHp)), 2);
        }
        if (isSel) {
          drawIsoDiamond(
            ctx,
            Math.round(sx),
            Math.round(sy),
            b.size * TILE_W,
            b.size * TILE_H,
            'rgba(96,165,250,0.12)',
            '#60A5FA'
          );
          if (b.owner === perspective) {
            const rIso = worldToIso(b.rallyX, b.rallyY);
            const rx = Math.round(rIso.sx + offsetX);
            const ry = Math.round(rIso.sy + offsetY);
            ctx.fillStyle = '#FACC15';
            ctx.fillRect(rx, ry - 8, 1, 8);
            ctx.fillRect(rx + 1, ry - 8, 4, 3);
          }
        }
      },
    });
  }

  for (const u of state.units) {
    if (u.hp <= 0) continue;
    const tx = Math.max(0, Math.min(N - 1, Math.floor(u.x)));
    const ty = Math.max(0, Math.min(N - 1, Math.floor(u.y)));
    const tile = state.tiles[ty * N + tx];
    const fog = tile ? getFogLevel(tile, perspective) : 0;
    if (u.owner !== perspective && fog < 2) continue;

    const iso = worldToIso(u.x, u.y);
    const sx = iso.sx + offsetX;
    const sy = iso.sy + offsetY;
    if (sx < -24 || sx > DS_W + 24 || sy < -28 || sy > DS_H + 28) continue;

    drawables.push({
      depth: u.x + u.y,
      draw: () => {
        const isSel = ui.selectedUnitIds.includes(u.id);
        if (isSel) {
          ctx.strokeStyle = '#60A5FA';
          ctx.lineWidth = 1;
          ctx.beginPath();
          ctx.ellipse(Math.round(sx), Math.round(sy), 6, 3, 0, 0, Math.PI * 2);
          ctx.stroke();
        }
        drawUnitSprite(ctx, u, sx, sy, time, perspective);
        if (isSel || u.hp < u.maxHp) {
          const bx = Math.round(sx - 6);
          const by = Math.round(sy - 19);
          ctx.fillStyle = '#0F172A';
          ctx.fillRect(bx - 1, by - 1, 14, 3);
          ctx.fillStyle = u.owner === perspective ? '#4ADE80' : '#EF4444';
          ctx.fillRect(bx, by, Math.max(1, Math.round((12 * u.hp) / u.maxHp)), 1);
        }
      },
    });
  }

  drawables.sort((a, b) => a.depth - b.depth);
  for (const d of drawables) d.draw();

  // 3. Projectiles & Particles & Floating Texts
  for (const pr of state.projectiles) {
    const iso = worldToIso(pr.x, pr.y);
    const arc = Math.sin(pr.progress * Math.PI) * (pr.kind === 'stone' ? 16 : 6);
    const px = Math.round(iso.sx + offsetX);
    const py = Math.round(iso.sy + offsetY - 6 - arc);
    ctx.fillStyle =
      pr.kind === 'stone' ? '#CBD5E1' : pr.kind === 'bullet' ? '#FDE047' : pr.kind === 'axe' ? '#94A3B8' : '#FEF3C7';
    ctx.fillRect(px - 1, py - 1, pr.kind === 'stone' ? 3 : 2, pr.kind === 'stone' ? 3 : 2);
  }

  for (const pt of state.particles) {
    const iso = worldToIso(pt.x, pt.y);
    const px = Math.round(iso.sx + offsetX);
    const py = Math.round(iso.sy + offsetY - pt.z * 8);
    ctx.fillStyle = pt.color;
    ctx.globalAlpha = Math.max(0, pt.life / pt.maxLife);
    ctx.fillRect(px - 1, py - 1, 2, 2);
    ctx.globalAlpha = 1;
  }

  ctx.font = 'bold 7px monospace';
  for (const ft of state.floatingTexts) {
    const iso = worldToIso(ft.x, ft.y);
    const fx = Math.round(iso.sx + offsetX - 8);
    const fy = Math.round(iso.sy + offsetY - 14);
    ctx.fillStyle = '#000000';
    ctx.fillText(ft.text, fx + 1, fy + 1);
    ctx.fillStyle = ft.color;
    ctx.fillText(ft.text, fx, fy);
  }

  // 4. Building Placement Ghost & Silhouette Preview
  if (ui.buildModeType && ui.hoverWorld) {
    const bStats = BUILDING_DATA[ui.buildModeType];
    const valid = canPlaceBuilding(state, perspective, ui.buildModeType, ui.hoverWorld.tx, ui.hoverWorld.ty, true);
    const iso = worldToIso(ui.hoverWorld.tx, ui.hoverWorld.ty);
    const px = Math.round(iso.sx + offsetX);
    const py = Math.round(iso.sy + offsetY);
    drawIsoDiamond(
      ctx,
      px,
      py,
      bStats.size * TILE_W,
      bStats.size * TILE_H,
      valid ? 'rgba(34, 197, 94, 0.35)' : 'rgba(239, 68, 68, 0.4)',
      valid ? '#4ADE80' : '#F87171'
    );
    const ghW = bStats.size * 12;
    const ghH = bStats.size * 8 + 6;
    ctx.fillStyle = valid ? 'rgba(74, 222, 128, 0.22)' : 'rgba(248, 113, 113, 0.25)';
    ctx.fillRect(px - Math.round(ghW / 2), py + Math.round((bStats.size * TILE_H) / 2) - ghH, ghW, ghH);
    ctx.strokeStyle = valid ? '#86EFAC' : '#FCA5A5';
    ctx.lineWidth = 1;
    ctx.strokeRect(
      px - Math.round(ghW / 2) + 0.5,
      py + Math.round((bStats.size * TILE_H) / 2) - ghH + 0.5,
      ghW,
      ghH
    );
    ctx.font = '7px monospace';
    ctx.fillStyle = valid ? '#BBF7D0' : '#FECACA';
    ctx.fillText(bStats.name, px - Math.round(bStats.name.length * 2.1), py - 4);
  }

  // 5. Marquee Selection Box
  if (ui.dragBox) {
    const x = Math.min(ui.dragBox.x1, ui.dragBox.x2);
    const y = Math.min(ui.dragBox.y1, ui.dragBox.y2);
    const w = Math.abs(ui.dragBox.x2 - ui.dragBox.x1);
    const h = Math.abs(ui.dragBox.y2 - ui.dragBox.y1);
    ctx.fillStyle = 'rgba(59, 130, 246, 0.16)';
    ctx.fillRect(x, y, w, h);
    ctx.strokeStyle = '#93C5FD';
    ctx.lineWidth = 1;
    ctx.strokeRect(x + 0.5, y + 0.5, w, h);
  }

  // 6. Top Notification Toast
  if (state.notifications.length > 0) {
    const note = state.notifications[0];
    ctx.fillStyle = 'rgba(9, 13, 22, 0.85)';
    ctx.fillRect(4, 3, DS_W - 8, 12);
    ctx.strokeStyle = note.color;
    ctx.strokeRect(4.5, 3.5, DS_W - 9, 11);
    ctx.font = '7px monospace';
    ctx.fillStyle = note.color;
    ctx.fillText(note.text.slice(0, 40), 8, 11);
  }

  // 7. Quick Build Palette Drawer
  if (ui.buildPaletteOpen) {
    ctx.fillStyle = 'rgba(15, 23, 42, 0.94)';
    ctx.fillRect(4, 110, 248, 59);
    ctx.strokeStyle = '#475569';
    ctx.strokeRect(4.5, 110.5, 247, 58);

    const cols = 5;
    BUILD_MENU_ORDER.forEach((bType, idx) => {
      const col = idx % cols;
      const row = Math.floor(idx / cols);
      const bx = 7 + col * 48;
      const by = 113 + row * 18;
      const stats = BUILDING_DATA[bType];
      const cost = getAdjustedBuildingCost(bType, pState.civ);
      const unlocked = pState.age >= stats.minAge;
      const affordable = canAfford(pState.resources, cost);
      const active = ui.buildModeType === bType;

      ctx.fillStyle = active ? '#1D4ED8' : !unlocked ? '#1E293B' : affordable ? '#334155' : '#292524';
      ctx.fillRect(bx, by, 46, 16);
      ctx.strokeStyle = active ? '#93C5FD' : affordable && unlocked ? '#64748B' : '#334155';
      ctx.strokeRect(bx + 0.5, by + 0.5, 45, 15);
      ctx.font = '6px monospace';
      ctx.fillStyle = unlocked ? (affordable ? '#F8FAFC' : '#F87171') : '#64748B';
      ctx.fillText(stats.shortName.slice(0, 8), bx + 2, by + 7);
      const costStr = `${cost.wood ? cost.wood + 'M ' : ''}${cost.stone ? cost.stone + 'P' : ''}`.trim() || 'Gratis';
      ctx.fillStyle = '#CBD5E1';
      ctx.fillText(costStr.slice(0, 9), bx + 2, by + 14);
    });
  }

  // 8. Corner Tactile Controls
  const touchBtns = getBottomTouchButtons(ui);
  for (const btn of touchBtns) {
    ctx.fillStyle = btn.active ? 'rgba(37, 99, 235, 0.92)' : 'rgba(15, 23, 42, 0.88)';
    ctx.fillRect(btn.x, btn.y, btn.w, btn.h);
    ctx.strokeStyle = btn.active ? '#93C5FD' : '#64748B';
    ctx.strokeRect(btn.x + 0.5, btn.y + 0.5, btn.w - 1, btn.h - 1);
    ctx.font = 'bold 7px monospace';
    ctx.fillStyle = '#F8FAFC';
    ctx.fillText(btn.label, btn.x + 4, btn.y + 10);
  }

  ctx.fillStyle = 'rgba(15, 23, 42, 0.82)';
  ctx.fillRect(194, 174, 58, 14);
  ctx.strokeStyle = '#334155';
  ctx.strokeRect(194.5, 174.5, 57, 13);
  ctx.font = '7px monospace';
  ctx.fillStyle = ui.paused ? '#F87171' : '#94A3B8';
  ctx.fillText(ui.paused ? 'PAUSA' : `VEL x${ui.speedMultiplier}`, 198, 183);

  if (ui.buildModeType) {
    ctx.fillStyle = 'rgba(29, 78, 216, 0.9)';
    ctx.fillRect(4, 18, 248, 12);
    ctx.font = '7px monospace';
    ctx.fillStyle = '#FFFFFF';
    ctx.fillText(`Colocar: ${BUILDING_DATA[ui.buildModeType].name} (Clic der. cancela)`, 8, 26);
  }
}

function formatClock(sec: number): string {
  const s = Math.max(0, Math.floor(sec));
  const m = Math.floor(s / 60);
  const rem = s % 60;
  return `${String(m).padStart(2, '0')}:${String(rem).padStart(2, '0')}`;
}

function formatCostShort(c: ResourceCost): string {
  const parts: string[] = [];
  if (c.wood > 0) parts.push(`${c.wood}M`);
  if (c.food > 0) parts.push(`${c.food}C`);
  if (c.gold > 0) parts.push(`${c.gold}O`);
  if (c.stone > 0) parts.push(`${c.stone}P`);
  return parts.join(' ');
}

export const MINIMAP_RECT = { x: 162, y: 24, w: 90, h: 90 };

export function minimapPixelToWorld(px: number, py: number, mapSize: number): { wx: number; wy: number } | null {
  const { x, y, w, h } = MINIMAP_RECT;
  if (px < x || px > x + w || py < y || py > y + h) return null;
  const rx = (px - (x + w * 0.5)) / (w * 0.46);
  const ry = (py - (y + h * 0.5)) / (h * 0.46);
  const halfN = mapSize * 0.5;
  const wx = halfN + (rx + ry) * halfN;
  const wy = halfN + (ry - rx) * halfN;
  if (wx < 0 || wy < 0 || wx >= mapSize || wy >= mapSize) return null;
  return { wx, wy };
}

export function renderHudScreen(
  ctx: CanvasRenderingContext2D,
  state: GameState,
  ui: UIRuntimeState,
  onSelectBuildingBuildMode: (bType: BuildingType) => void,
  onSetStance: (stance: Stance) => void,
  onAssignGroup: (g: number) => void,
  onQueueProduction: (buildingId: number, kind: 'unit' | 'tech', id: UnitType | TechId) => void,
  onCancelProduction: (buildingId: number, idx: number) => void
): TopScreenButton[] {
  const buttons: TopScreenButton[] = [];
  const perspective = ui.perspectiveOwner;
  const pState = getPlayerState(state, perspective);

  ctx.fillStyle = '#0F172A';
  ctx.fillRect(0, 0, DS_W, DS_H);

  // 1. TOP RESOURCE BAR
  ctx.fillStyle = '#1E293B';
  ctx.fillRect(0, 0, DS_W, 20);
  ctx.fillStyle = '#334155';
  ctx.fillRect(0, 20, DS_W, 1);

  const res = pState.resources;
  ctx.font = 'bold 7px monospace';
  ctx.fillStyle = '#4ADE80';
  ctx.fillRect(4, 4, 4, 5);
  ctx.fillStyle = '#F8FAFC';
  ctx.fillText(String(Math.floor(res.wood)), 10, 9);

  ctx.fillStyle = '#FB7185';
  ctx.fillRect(40, 4, 4, 5);
  ctx.fillStyle = '#F8FAFC';
  ctx.fillText(String(Math.floor(res.food)), 46, 9);

  ctx.fillStyle = '#FACC15';
  ctx.fillRect(76, 4, 4, 5);
  ctx.fillStyle = '#F8FAFC';
  ctx.fillText(String(Math.floor(res.gold)), 82, 9);

  ctx.fillStyle = '#CBD5E1';
  ctx.fillRect(112, 4, 4, 5);
  ctx.fillStyle = '#F8FAFC';
  ctx.fillText(String(Math.floor(res.stone)), 118, 9);

  ctx.fillStyle = pState.popUsed >= pState.popCap ? '#F87171' : '#93C5FD';
  ctx.fillText(`P:${pState.popUsed}/${pState.popCap}`, 148, 9);
  ctx.fillStyle = '#E2E8F0';
  ctx.fillText(formatClock(state.elapsedTime), 214, 9);

  ctx.fillStyle = '#FBBF24';
  ctx.fillText(AGE_SHORT[pState.age], 4, 18);
  ctx.fillStyle = '#94A3B8';
  ctx.fillText(CIVILIZATIONS[pState.civ].name, 62, 18);

  if (state.treatyRemaining > 0) {
    ctx.fillStyle = '#38BDF8';
    ctx.fillText(`PAZ ${formatClock(state.treatyRemaining)}`, 148, 18);
  } else if (pState.attackAlertTimer > 0) {
    ctx.fillStyle = '#EF4444';
    ctx.fillText('¡ALERTA ATAQUE!', 148, 18);
  } else {
    ctx.fillStyle = '#64748B';
    ctx.fillText(`Pts:${pState.score}`, 148, 18);
  }

  // 2. ISOMETRIC MINIMAP
  const mm = MINIMAP_RECT;
  ctx.fillStyle = '#070B14';
  ctx.fillRect(mm.x, mm.y, mm.w, mm.h);
  ctx.strokeStyle = '#475569';
  ctx.strokeRect(mm.x + 0.5, mm.y + 0.5, mm.w - 1, mm.h - 1);

  const N = state.mapSize;
  const cxM = mm.x + mm.w * 0.5;
  const cyM = mm.y + mm.h * 0.5;
  const scale = (mm.w * 0.45) / (N * 0.5);

  const toMinimap = (wx: number, wy: number) => {
    const dx = (wx - N * 0.5) * 0.5;
    const dy = (wy - N * 0.5) * 0.5;
    return {
      mx: Math.round(cxM + (dx - dy) * scale),
      my: Math.round(cyM + (dx + dy) * scale),
    };
  };

  for (let ty = 0; ty < N; ty++) {
    for (let tx = 0; tx < N; tx++) {
      const tile = state.tiles[ty * N + tx];
      const fog = getFogLevel(tile, perspective);
      if (fog === 0) continue;
      const { mx, my } = toMinimap(tx, ty);
      let col = '#3F6B2E';
      if (tile.terrain === 'water') col = '#1D5E96';
      else if (tile.terrain === 'shallow') col = '#3E8B9E';
      else if (tile.terrain === 'sand') col = '#C2A66B';
      else if (tile.terrain === 'rock') col = '#78716C';
      else if (tile.terrain === 'dirt') col = '#7B6043';
      else if (tile.terrain === 'snow') col = '#DCE8F5';

      ctx.fillStyle = col;
      ctx.fillRect(mx, my, 2, 2);
      if (fog === 1) {
        ctx.fillStyle = 'rgba(7,11,20,0.48)';
        ctx.fillRect(mx, my, 2, 2);
      }
    }
  }

  for (const r of state.resources) {
    if (r.amount <= 0) continue;
    const tile = state.tiles[Math.min(N - 1, r.ty) * N + Math.min(N - 1, r.tx)];
    if (!tile || getFogLevel(tile, perspective) === 0) continue;
    if (r.type === 'gold' || r.type === 'stone' || r.type === 'tree') {
      const { mx, my } = toMinimap(r.x, r.y);
      ctx.fillStyle = r.type === 'gold' ? '#FACC15' : r.type === 'stone' ? '#CBD5E1' : '#166534';
      ctx.fillRect(mx, my, 1, 1);
    }
  }

  for (const b of state.buildings) {
    if (b.hp <= 0) continue;
    const tile = state.tiles[b.ty * N + b.tx];
    if (b.owner !== perspective && (!tile || getFogLevel(tile, perspective) < 2)) continue;
    const { mx, my } = toMinimap(b.tx + b.size * 0.5, b.ty + b.size * 0.5);
    const pal = getTeamPalette(b.owner, perspective);
    ctx.fillStyle = pal.light;
    ctx.fillRect(mx - 1, my - 1, 3, 3);
  }

  for (const u of state.units) {
    if (u.hp <= 0) continue;
    const tx = Math.max(0, Math.min(N - 1, Math.floor(u.x)));
    const ty = Math.max(0, Math.min(N - 1, Math.floor(u.y)));
    const tile = state.tiles[ty * N + tx];
    if (u.owner !== perspective && (!tile || getFogLevel(tile, perspective) < 2)) continue;
    const { mx, my } = toMinimap(u.x, u.y);
    const pal = getTeamPalette(u.owner, perspective);
    ctx.fillStyle = pal.light;
    ctx.fillRect(mx, my, 2, 2);
  }

  const camMM = toMinimap(state.cameraX, state.cameraY);
  ctx.strokeStyle = '#FFFFFF';
  ctx.lineWidth = 1;
  ctx.strokeRect(camMM.mx - 7, camMM.my - 5, 14, 10);

  // 3. CONTEXTUAL INFO & COMMAND PANEL
  ctx.fillStyle = '#1E293B';
  ctx.fillRect(4, 24, 154, 164);
  ctx.strokeStyle = '#334155';
  ctx.strokeRect(4.5, 24.5, 153, 163);

  const selectedBuilding = ui.selectedBuildingId
    ? state.buildings.find((b) => b.id === ui.selectedBuildingId && b.hp > 0)
    : null;
  const selectedUnits = state.units.filter((u) => ui.selectedUnitIds.includes(u.id) && u.hp > 0);

  if (selectedBuilding) {
    drawBuildingPanel(ctx, state, selectedBuilding, perspective, buttons, onQueueProduction, onCancelProduction);
  } else if (selectedUnits.length > 0) {
    drawUnitsPanel(ctx, state, selectedUnits, perspective, buttons, onSelectBuildingBuildMode, onSetStance, onAssignGroup);
  } else {
    drawOverviewPanel(ctx, state, perspective);
  }

  // 4. BOTTOM-RIGHT STATUS PANEL
  ctx.fillStyle = '#1E293B';
  ctx.fillRect(162, 118, 90, 70);
  ctx.strokeStyle = '#334155';
  ctx.strokeRect(162.5, 118.5, 89, 69);

  ctx.font = '7px monospace';
  if (ui.hoveredInfoText) {
    ctx.fillStyle = '#FACC15';
    const lines = wrapText(ui.hoveredInfoText, 14);
    lines.slice(0, 6).forEach((ln, i) => {
      ctx.fillText(ln, 166, 128 + i * 9);
    });
  } else {
    const vills = state.units.filter((u) => u.owner === perspective && u.type === 'villager').length;
    const mil = state.units.filter((u) => u.owner === perspective && u.type !== 'villager').length;
    const idleV = state.units.filter((u) => u.owner === perspective && u.type === 'villager' && u.task === 'idle').length;

    ctx.fillStyle = '#93C5FD';
    ctx.fillText(state.config.isMultiplayer ? 'DUELO LAN DS' : 'RESUMEN IMPERIO', 166, 128);
    ctx.fillStyle = '#E2E8F0';
    ctx.fillText(`Aldeanos: ${vills}`, 166, 139);
    ctx.fillStyle = idleV > 0 ? '#FBBF24' : '#94A3B8';
    ctx.fillText(`Inactivos: ${idleV}`, 166, 149);
    ctx.fillStyle = '#E2E8F0';
    ctx.fillText(`Ejército: ${mil}`, 166, 159);
    ctx.fillStyle = '#34D399';
    ctx.fillText(`Bajas rival: ${pState.kills}`, 166, 169);

    if (state.config.rivalCount === 0 && !state.config.isMultiplayer) {
      ctx.fillStyle = '#34D399';
      ctx.fillText('Modo Libre', 166, 179);
    } else if (state.config.rivalCount === 2) {
      ctx.fillStyle = '#C084FC';
      ctx.fillText('2 Rivales (3P)', 166, 179);
    } else {
      const oppOwner = perspective === 'player' ? 'ai' : 'player';
      const opp = getPlayerState(state, oppOwner);
      ctx.fillStyle = '#94A3B8';
      ctx.fillText(`Vs: ${CIVILIZATIONS[opp.civ].name.slice(0, 9)}`, 166, 179);
    }
  }

  return buttons;
}

function wrapText(str: string, maxChars: number): string[] {
  const words = str.split(' ');
  const lines: string[] = [];
  let cur = '';
  for (const w of words) {
    if ((cur + ' ' + w).trim().length > maxChars) {
      if (cur) lines.push(cur);
      cur = w;
    } else {
      cur = (cur + ' ' + w).trim();
    }
  }
  if (cur) lines.push(cur);
  return lines;
}

function drawBuildingPanel(
  ctx: CanvasRenderingContext2D,
  state: GameState,
  b: Building,
  perspective: FactionOwner,
  buttons: TopScreenButton[],
  onQueueProduction: (buildingId: number, kind: 'unit' | 'tech', id: UnitType | TechId) => void,
  onCancelProduction: (buildingId: number, idx: number) => void
) {
  const stats = BUILDING_DATA[b.type];
  const pal = getTeamPalette(b.owner, perspective);
  const pState = getPlayerState(state, perspective);

  ctx.font = 'bold 8px monospace';
  ctx.fillStyle = pal.light;
  ctx.fillText(stats.name.slice(0, 20), 9, 34);

  ctx.fillStyle = '#0F172A';
  ctx.fillRect(9, 38, 90, 5);
  ctx.fillStyle = b.owner === perspective ? '#22C55E' : '#EF4444';
  ctx.fillRect(9, 38, Math.max(1, Math.round((90 * b.hp) / b.maxHp)), 5);
  ctx.font = '7px monospace';
  ctx.fillStyle = '#E2E8F0';
  ctx.fillText(`${Math.ceil(b.hp)}/${b.maxHp}`, 103, 43);

  if (!b.built) {
    ctx.fillStyle = '#FBBF24';
    ctx.fillText(`Construyendo: ${Math.round(b.buildProgress * 100)}%`, 9, 56);
    return;
  }

  if (b.type === 'farm') {
    ctx.fillStyle = '#84CC16';
    ctx.fillText(`Comida restante: ${Math.round(b.farmFood)}`, 9, 56);
    return;
  }

  if (b.owner !== perspective) {
    const oppP = b.owner === 'gaia' ? null : getPlayerState(state, b.owner);
    ctx.fillStyle = '#FCA5A5';
    ctx.fillText(`Enemigo (${oppP ? CIVILIZATIONS[oppP.civ].name : 'Gaia'})`, 9, 56);
    return;
  }

  if (b.queue.length > 0) {
    const q = b.queue[0];
    const pct = Math.min(1, q.progress / q.totalTime);
    const label = q.kind === 'unit' ? UNIT_DATA[q.id as UnitType].shortName : TECH_DATA[q.id as TechId].shortName;
    ctx.fillStyle = '#93C5FD';
    ctx.fillText(`Creando: ${label} ${Math.round(pct * 100)}%`, 9, 53);
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(9, 56, 100, 4);
    ctx.fillStyle = '#38BDF8';
    ctx.fillRect(9, 56, Math.round(100 * pct), 4);

    b.queue.forEach((_item, idx) => {
      const qx = 114 + idx * 9;
      ctx.fillStyle = '#334155';
      ctx.fillRect(qx, 53, 8, 8);
      ctx.fillStyle = '#F8FAFC';
      ctx.fillText(String(idx + 1), qx + 2, 60);
      buttons.push({
        id: `cancel_${idx}`,
        x: qx,
        y: 53,
        w: 8,
        h: 8,
        label: 'Cancelar cola',
        enabled: true,
        onClick: () => onCancelProduction(b.id, idx),
      });
    });
  } else {
    ctx.fillStyle = '#64748B';
    ctx.fillText(stats.attack ? `Atq: ${stats.attack}  Alc: ${stats.range}` : 'Listo para órdenes', 9, 54);
  }

  const units = getAvailableUnitsForBuilding(state, b);
  const techs = getAvailableTechsForBuilding(state, b);
  const items: Array<{ kind: 'unit' | 'tech'; id: UnitType | TechId; label: string; cost: ResourceCost; unlocked: boolean }> = [];

  for (const ut of units) {
    const uStats = UNIT_DATA[ut];
    items.push({
      kind: 'unit',
      id: ut,
      label: uStats.shortName,
      cost: getAdjustedUnitCost(ut, pState.civ),
      unlocked: pState.age >= uStats.minAge,
    });
  }
  for (const tid of techs) {
    const tStats = TECH_DATA[tid];
    items.push({
      kind: 'tech',
      id: tid,
      label: tStats.shortName,
      cost: getAdjustedTechCost(tid, pState.civ),
      unlocked: pState.age >= getTechMinAge(tid, pState.civ),
    });
  }

  items.slice(0, 8).forEach((it, idx) => {
    const col = idx % 2;
    const row = Math.floor(idx / 2);
    const bx = 8 + col * 74;
    const by = 64 + row * 30;
    const affordable = canAfford(pState.resources, it.cost);
    const enabled = it.unlocked && affordable;

    ctx.fillStyle = !it.unlocked ? '#0F172A' : enabled ? '#2563EB' : '#334155';
    ctx.fillRect(bx, by, 71, 27);
    ctx.strokeStyle = enabled ? '#93C5FD' : '#475569';
    ctx.strokeRect(bx + 0.5, by + 0.5, 70, 26);

    ctx.font = 'bold 7px monospace';
    ctx.fillStyle = it.unlocked ? '#F8FAFC' : '#64748B';
    ctx.fillText(it.label.slice(0, 11), bx + 3, by + 10);

    ctx.font = '6px monospace';
    ctx.fillStyle = affordable ? '#FDE047' : '#F87171';
    ctx.fillText(formatCostShort(it.cost).slice(0, 13), bx + 3, by + 21);

    buttons.push({
      id: `prod_${it.kind}_${it.id}`,
      x: bx,
      y: by,
      w: 71,
      h: 27,
      label: it.label,
      subLabel: `${it.label}: ${formatCostShort(it.cost)}`,
      enabled: it.unlocked,
      onClick: () => onQueueProduction(b.id, it.kind, it.id),
    });
  });
}

function drawUnitsPanel(
  ctx: CanvasRenderingContext2D,
  state: GameState,
  units: Unit[],
  perspective: FactionOwner,
  buttons: TopScreenButton[],
  onSelectBuildingBuildMode: (bType: BuildingType) => void,
  onSetStance: (stance: Stance) => void,
  onAssignGroup: (g: number) => void
) {
  const lead = units[0];
  const p = lead.owner === 'gaia' ? state.player : getPlayerState(state, lead.owner);
  const stats = getEffectiveUnitStats(lead.type, p.civ, p.age, p.techs);
  const ownP = getPlayerState(state, perspective);

  ctx.font = 'bold 8px monospace';
  ctx.fillStyle = lead.owner === perspective ? '#60A5FA' : '#F87171';
  const title = units.length > 1 ? `${units.length}x ${stats.shortName}` : stats.name;
  ctx.fillText(title.slice(0, 20), 9, 34);

  ctx.font = '7px monospace';
  ctx.fillStyle = '#E2E8F0';
  ctx.fillText(`HP:${Math.ceil(lead.hp)}/${lead.maxHp}  Atq:${stats.attack}`, 9, 45);
  ctx.fillText(`Arm:${stats.meleeArmor}/${stats.pierceArmor}  Alc:${stats.range.toFixed(1)}`, 9, 55);

  if (lead.type === 'villager' && lead.carryAmount > 0) {
    ctx.fillStyle = '#FACC15';
    ctx.fillText(`Carga: ${lead.carryAmount} ${lead.carryType || ''}`, 9, 65);
  } else {
    ctx.fillStyle = '#94A3B8';
    ctx.fillText(`Estado: ${lead.task}`, 9, 65);
  }

  if (lead.owner !== perspective) return;

  const stances: Array<{ id: Stance; lbl: string }> = [
    { id: 'aggressive', lbl: 'AGR' },
    { id: 'defensive', lbl: 'DEF' },
    { id: 'stand', lbl: 'FIJ' },
  ];
  stances.forEach((st, idx) => {
    const sx = 8 + idx * 27;
    const active = lead.stance === st.id;
    ctx.fillStyle = active ? '#2563EB' : '#334155';
    ctx.fillRect(sx, 70, 25, 14);
    ctx.strokeStyle = active ? '#93C5FD' : '#475569';
    ctx.strokeRect(sx + 0.5, 70.5, 24, 13);
    ctx.font = 'bold 7px monospace';
    ctx.fillStyle = '#F8FAFC';
    ctx.fillText(st.lbl, sx + 4, 80);
    buttons.push({
      id: `stance_${st.id}`,
      x: sx,
      y: 70,
      w: 25,
      h: 14,
      label: `Postura ${st.lbl}`,
      enabled: true,
      onClick: () => onSetStance(st.id),
    });
  });

  [1, 2, 3].forEach((g, idx) => {
    const gx = 95 + idx * 20;
    const active = lead.controlGroup === g;
    ctx.fillStyle = active ? '#D97706' : '#334155';
    ctx.fillRect(gx, 70, 18, 14);
    ctx.strokeStyle = active ? '#FDE047' : '#475569';
    ctx.strokeRect(gx + 0.5, 70.5, 17, 13);
    ctx.font = 'bold 7px monospace';
    ctx.fillStyle = '#F8FAFC';
    ctx.fillText(`G${g}`, gx + 3, 80);
    buttons.push({
      id: `grp_${g}`,
      x: gx,
      y: 70,
      w: 18,
      h: 14,
      label: `Grupo ${g}`,
      enabled: true,
      onClick: () => onAssignGroup(g),
    });
  });

  if (units.some((u) => u.type === 'villager')) {
    ctx.font = '7px monospace';
    ctx.fillStyle = '#93C5FD';
    ctx.fillText('CONSTRUIR:', 9, 95);

    BUILD_MENU_ORDER.forEach((bType, idx) => {
      const col = idx % 4;
      const row = Math.floor(idx / 4);
      const bx = 8 + col * 36;
      const by = 98 + row * 22;
      const bStats = BUILDING_DATA[bType];
      const cost = getAdjustedBuildingCost(bType, ownP.civ);
      const unlocked = ownP.age >= bStats.minAge;
      const affordable = canAfford(ownP.resources, cost);

      ctx.fillStyle = !unlocked ? '#0F172A' : affordable ? '#334155' : '#292524';
      ctx.fillRect(bx, by, 35, 20);
      ctx.strokeStyle = unlocked && affordable ? '#64748B' : '#334155';
      ctx.strokeRect(bx + 0.5, by + 0.5, 34, 19);
      ctx.font = '6px monospace';
      ctx.fillStyle = unlocked ? '#F8FAFC' : '#64748B';
      ctx.fillText(bStats.shortName.slice(0, 6), bx + 2, by + 8);
      ctx.fillStyle = affordable ? '#FDE047' : '#F87171';
      ctx.fillText(formatCostShort(cost).slice(0, 7), bx + 2, by + 17);

      buttons.push({
        id: `build_${bType}`,
        x: bx,
        y: by,
        w: 35,
        h: 20,
        label: bStats.name,
        subLabel: `${bStats.name}: ${formatCostShort(cost)}`,
        enabled: unlocked && affordable,
        onClick: () => onSelectBuildingBuildMode(bType),
      });
    });
  } else {
    units.slice(0, 12).forEach((u, idx) => {
      const col = idx % 6;
      const row = Math.floor(idx / 6);
      const ux = 10 + col * 24;
      const uy = 94 + row * 24;
      ctx.fillStyle = '#0F172A';
      ctx.fillRect(ux, uy, 21, 21);
      ctx.strokeStyle = '#475569';
      ctx.strokeRect(ux + 0.5, uy + 0.5, 20, 20);
      ctx.fillStyle = '#60A5FA';
      ctx.font = 'bold 7px monospace';
      ctx.fillText(UNIT_DATA[u.type].shortName.slice(0, 3), ux + 2, uy + 11);
      ctx.fillStyle = '#22C55E';
      ctx.fillRect(ux + 2, uy + 16, Math.max(1, Math.round((17 * u.hp) / u.maxHp)), 2);
    });
  }
}

function drawOverviewPanel(ctx: CanvasRenderingContext2D, state: GameState, perspective: FactionOwner) {
  const pState = getPlayerState(state, perspective);
  const civ = CIVILIZATIONS[pState.civ];
  ctx.font = 'bold 8px monospace';
  ctx.fillStyle = '#FBBF24';
  ctx.fillText(civ.name.toUpperCase(), 9, 35);

  ctx.font = '7px monospace';
  ctx.fillStyle = '#93C5FD';
  ctx.fillText(`U. Única: ${civ.uniqueUnitName}`, 9, 47);

  ctx.fillStyle = '#CBD5E1';
  let yCursor = 60;
  for (const bonus of civ.bonuses) {
    const lines = wrapText('• ' + bonus, 23);
    for (const ln of lines) {
      ctx.fillText(ln, 9, yCursor);
      yCursor += 9;
    }
    yCursor += 3;
  }

  ctx.fillStyle = '#64748B';
  ctx.fillText('Arrastra para seleccionar', 9, 152);
  ctx.fillText('Clic der. / [ORDEN] para actuar', 9, 162);
  ctx.fillText('Cruceta / Flechas: Cámara', 9, 172);
  ctx.fillText('1-3: Grupos · R: Centro Urb.', 9, 182);
}
