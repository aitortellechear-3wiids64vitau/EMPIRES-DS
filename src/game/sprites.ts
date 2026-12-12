import { Building, FactionOwner, Owner, ResourceNode, TerrainType, Unit } from './types';

export const TILE_W = 32;
export const TILE_H = 16;

export function worldToIso(wx: number, wy: number): { sx: number; sy: number } {
  return {
    sx: (wx - wy) * (TILE_W * 0.5),
    sy: (wx + wy) * (TILE_H * 0.5),
  };
}

export function isoToWorld(sx: number, sy: number): { wx: number; wy: number } {
  const halfW = TILE_W * 0.5;
  const halfH = TILE_H * 0.5;
  return {
    wx: (sx / halfW + sy / halfH) * 0.5,
    wy: (sy / halfH - sx / halfW) * 0.5,
  };
}

export function getTeamPalette(owner: Owner, perspectiveOwner: FactionOwner = 'player') {
  if (owner === 'gaia') {
    return { main: '#A16207', light: '#FACC15', dark: '#713F12', trim: '#FEF08A' };
  }
  if (owner === perspectiveOwner) {
    return { main: '#2563EB', light: '#60A5FA', dark: '#1E3A8A', trim: '#DBEAFE' };
  }
  if (owner === 'ai2') {
    return { main: '#9333EA', light: '#C084FC', dark: '#581C87', trim: '#F3E8FF' };
  }
  return { main: '#DC2626', light: '#F87171', dark: '#7F1D1D', trim: '#FEE2E2' };
}

export function drawIsoDiamond(
  ctx: CanvasRenderingContext2D,
  cx: number,
  topY: number,
  w: number,
  h: number,
  fill: string,
  stroke?: string
) {
  ctx.beginPath();
  ctx.moveTo(cx, topY);
  ctx.lineTo(cx + w * 0.5, topY + h * 0.5);
  ctx.lineTo(cx, topY + h);
  ctx.lineTo(cx - w * 0.5, topY + h * 0.5);
  ctx.closePath();
  ctx.fillStyle = fill;
  ctx.fill();
  if (stroke) {
    ctx.strokeStyle = stroke;
    ctx.lineWidth = 1;
    ctx.stroke();
  }
}

export function drawTerrainTile(
  ctx: CanvasRenderingContext2D,
  sx: number,
  sy: number,
  terrain: TerrainType,
  variant: number,
  time: number
) {
  const x = Math.round(sx);
  const y = Math.round(sy);

  if (terrain === 'grass') {
    const shades = ['#4E8237', '#497A33', '#54893B', '#44722F'];
    drawIsoDiamond(ctx, x, y, TILE_W, TILE_H, shades[variant % 4], '#3B6329');
    // Subtle pixel grass dithering
    ctx.fillStyle = '#68A44B';
    if (variant === 0) {
      ctx.fillRect(x - 4, y + 6, 2, 1);
      ctx.fillRect(x + 3, y + 9, 2, 1);
      ctx.fillRect(x - 1, y + 11, 1, 1);
    } else if (variant === 1) {
      ctx.fillRect(x - 2, y + 8, 1, 2);
      ctx.fillRect(x + 5, y + 7, 1, 1);
    } else if (variant === 2) {
      ctx.fillStyle = '#FDE047';
      ctx.fillRect(x + 2, y + 6, 1, 1);
      ctx.fillStyle = '#F8FAFC';
      ctx.fillRect(x - 5, y + 9, 1, 1);
    } else {
      ctx.fillStyle = '#365B25';
      ctx.fillRect(x - 3, y + 7, 3, 1);
      ctx.fillRect(x + 1, y + 10, 2, 1);
    }
  } else if (terrain === 'dirt') {
    drawIsoDiamond(ctx, x, y, TILE_W, TILE_H, '#8D6E49', '#755A3B');
    ctx.fillStyle = '#A6865E';
    ctx.fillRect(x - 4, y + 6, 3, 1);
    ctx.fillStyle = '#654C31';
    ctx.fillRect(x + 2, y + 8, 2, 1);
    ctx.fillRect(x - 1, y + 10, 2, 1);
  } else if (terrain === 'sand') {
    drawIsoDiamond(ctx, x, y, TILE_W, TILE_H, '#D9BC7E', '#BD9F64');
    ctx.fillStyle = '#EBD39D';
    ctx.fillRect(x - 5, y + 7, 3, 1);
    ctx.fillRect(x + 2, y + 9, 2, 1);
    ctx.fillStyle = '#B4955A';
    ctx.fillRect(x, y + 6, 1, 1);
  } else if (terrain === 'snow') {
    const snowShades = ['#E2EDF8', '#D7E5F4', '#E9F2FB', '#CFE0F0'];
    drawIsoDiamond(ctx, x, y, TILE_W, TILE_H, snowShades[variant % 4], '#AFC6DE');
    ctx.fillStyle = '#FFFFFF';
    ctx.fillRect(x - 4, y + 6, 3, 1);
    ctx.fillRect(x + 2, y + 9, 2, 1);
    ctx.fillStyle = '#9BB6D3';
    ctx.fillRect(x - 1, y + 10, 2, 1);
  } else if (terrain === 'water') {
    const wave = Math.sin(time * 2.2 + variant * 1.7) > 0;
    drawIsoDiamond(ctx, x, y, TILE_W, TILE_H, '#1B5A91', '#154978');
    ctx.fillStyle = '#14446E';
    ctx.fillRect(x - 6, y + 9, 5, 1);
    ctx.fillStyle = wave ? '#60A5FA' : '#3B82C4';
    ctx.fillRect(x - 5 + (wave ? 1 : 0), y + 6, 4, 1);
    ctx.fillRect(x + 1 - (wave ? 1 : 0), y + 10, 4, 1);
  } else if (terrain === 'shallow') {
    const wave = Math.sin(time * 2.6 + variant) > 0.2;
    drawIsoDiamond(ctx, x, y, TILE_W, TILE_H, '#3E92A6', '#2F798B');
    ctx.fillStyle = wave ? '#BAE6FD' : '#7DD3FC';
    ctx.fillRect(x - 4, y + 7, 6, 1);
    ctx.fillRect(x - 1, y + 10, 4, 1);
  } else if (terrain === 'rock') {
    // Stepped isometric mountain cliff
    drawIsoDiamond(ctx, x, y - 7, TILE_W, TILE_H, '#857E78', '#57534E');
    ctx.fillStyle = '#57534E';
    ctx.beginPath();
    ctx.moveTo(x - 16, y + 1);
    ctx.lineTo(x, y + 9);
    ctx.lineTo(x, y + 16);
    ctx.lineTo(x - 16, y + 8);
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = '#3F3A36';
    ctx.beginPath();
    ctx.moveTo(x + 16, y + 1);
    ctx.lineTo(x, y + 9);
    ctx.lineTo(x, y + 16);
    ctx.lineTo(x + 16, y + 8);
    ctx.closePath();
    ctx.fill();
    // Ridge & highlight facets
    ctx.fillStyle = '#D6D3D1';
    ctx.fillRect(x - 5, y - 2, 10, 2);
    ctx.fillStyle = '#A8A29E';
    ctx.fillRect(x - 8, y, 6, 2);
    ctx.fillStyle = '#292524';
    ctx.fillRect(x + 3, y + 5, 4, 2);
  }
}

export function drawResourceNode(
  ctx: CanvasRenderingContext2D,
  node: ResourceNode,
  sx: number,
  sy: number,
  time: number,
  perspectiveOwner: FactionOwner = 'player'
) {
  const x = Math.round(sx);
  const y = Math.round(sy);

  if (node.type === 'tree') {
    ctx.fillStyle = 'rgba(0,0,0,0.3)';
    ctx.fillRect(x - 6, y - 2, 12, 3);
    // Trunk with bark shading
    ctx.fillStyle = '#4A2C16';
    ctx.fillRect(x - 2, y - 11, 4, 11);
    ctx.fillStyle = '#6E4423';
    ctx.fillRect(x - 2, y - 11, 2, 10);

    const sway = Math.round(Math.sin(time * 1.4 + node.animSeed) * 0.6);
    if (node.id % 2 === 0) {
      // Broadleaf Oak
      ctx.fillStyle = '#143D1E';
      ctx.fillRect(x - 8 + sway, y - 21, 16, 11);
      ctx.fillRect(x - 6 + sway, y - 24, 12, 4);
      ctx.fillStyle = '#246B30';
      ctx.fillRect(x - 7 + sway, y - 22, 13, 9);
      ctx.fillStyle = '#3E9643';
      ctx.fillRect(x - 5 + sway, y - 23, 8, 5);
      ctx.fillStyle = '#65B85A';
      ctx.fillRect(x - 4 + sway, y - 22, 4, 2);
    } else {
      // Conifer Pine
      ctx.fillStyle = '#143A22';
      ctx.fillRect(x - 7 + sway, y - 14, 14, 5);
      ctx.fillRect(x - 5 + sway, y - 19, 10, 5);
      ctx.fillRect(x - 3 + sway, y - 24, 6, 5);
      ctx.fillStyle = '#1E5933';
      ctx.fillRect(x - 6 + sway, y - 14, 10, 4);
      ctx.fillRect(x - 4 + sway, y - 19, 7, 4);
      ctx.fillRect(x - 2 + sway, y - 24, 4, 4);
      ctx.fillStyle = '#39854D';
      ctx.fillRect(x - 2 + sway, y - 23, 2, 3);
      ctx.fillRect(x - 4 + sway, y - 18, 3, 2);
    }
  } else if (node.type === 'berry') {
    ctx.fillStyle = 'rgba(0,0,0,0.25)';
    ctx.fillRect(x - 6, y - 2, 12, 3);
    ctx.fillStyle = '#184A22';
    ctx.fillRect(x - 7, y - 8, 14, 7);
    ctx.fillStyle = '#2B7A3B';
    ctx.fillRect(x - 6, y - 9, 12, 5);
    ctx.fillStyle = '#47A353';
    ctx.fillRect(x - 4, y - 9, 7, 3);
    // Berries
    ctx.fillStyle = '#E11D48';
    ctx.fillRect(x - 4, y - 7, 2, 2);
    ctx.fillRect(x + 1, y - 8, 2, 2);
    ctx.fillRect(x - 1, y - 4, 2, 2);
    ctx.fillRect(x + 3, y - 5, 2, 2);
    ctx.fillStyle = '#FDA4AF';
    ctx.fillRect(x - 4, y - 7, 1, 1);
    ctx.fillRect(x + 1, y - 8, 1, 1);
  } else if (node.type === 'gold') {
    ctx.fillStyle = 'rgba(0,0,0,0.3)';
    ctx.fillRect(x - 8, y - 2, 16, 4);
    ctx.fillStyle = '#45320C';
    ctx.fillRect(x - 8, y - 8, 16, 7);
    ctx.fillStyle = '#9A6F15';
    ctx.fillRect(x - 7, y - 9, 14, 7);
    ctx.fillStyle = '#EAB308';
    ctx.fillRect(x - 5, y - 11, 10, 6);
    ctx.fillStyle = '#FDE047';
    ctx.fillRect(x - 4, y - 10, 4, 3);
    ctx.fillRect(x + 1, y - 8, 3, 2);
    if (Math.sin(time * 3.5 + node.animSeed) > 0.6) {
      ctx.fillStyle = '#FFFFFF';
      ctx.fillRect(x - 3, y - 10, 2, 1);
    }
  } else if (node.type === 'stone') {
    ctx.fillStyle = 'rgba(0,0,0,0.3)';
    ctx.fillRect(x - 8, y - 2, 16, 4);
    ctx.fillStyle = '#334155';
    ctx.fillRect(x - 8, y - 8, 16, 7);
    ctx.fillStyle = '#64748B';
    ctx.fillRect(x - 7, y - 9, 14, 7);
    ctx.fillStyle = '#94A3B8';
    ctx.fillRect(x - 5, y - 11, 10, 6);
    ctx.fillStyle = '#E2E8F0';
    ctx.fillRect(x - 4, y - 10, 5, 3);
  } else if (node.type === 'sheep') {
    const pal = getTeamPalette(node.owner, perspectiveOwner);
    ctx.fillStyle = 'rgba(0,0,0,0.25)';
    ctx.fillRect(x - 4, y - 1, 8, 2);
    ctx.fillStyle = '#1E293B';
    ctx.fillRect(x - 3, y - 3, 1, 3);
    ctx.fillRect(x + 2, y - 3, 1, 3);
    ctx.fillStyle = '#CBD5E1';
    ctx.fillRect(x - 4, y - 7, 8, 4);
    ctx.fillStyle = '#FFFFFF';
    ctx.fillRect(x - 3, y - 8, 6, 4);
    ctx.fillStyle = '#334155';
    ctx.fillRect(x + 3, y - 7, 3, 3);
    if (node.owner !== 'gaia') {
      ctx.fillStyle = pal.main;
      ctx.fillRect(x - 1, y - 8, 2, 2);
    }
  } else if (node.type === 'deer') {
    ctx.fillStyle = 'rgba(0,0,0,0.25)';
    ctx.fillRect(x - 4, y - 1, 8, 2);
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 3, y - 4, 1, 4);
    ctx.fillRect(x + 2, y - 4, 1, 4);
    ctx.fillStyle = '#B45309';
    ctx.fillRect(x - 4, y - 8, 7, 4);
    ctx.fillRect(x + 2, y - 11, 2, 4);
    ctx.fillStyle = '#F59E0B';
    ctx.fillRect(x + 2, y - 12, 3, 2);
    ctx.fillStyle = '#FDE68A';
    ctx.fillRect(x + 1, y - 14, 1, 2);
    ctx.fillRect(x + 3, y - 14, 1, 2);
  } else if (node.type === 'fish') {
    const bob = Math.round(Math.sin(time * 3 + node.animSeed) * 1.2);
    ctx.fillStyle = '#BAE6FD';
    ctx.fillRect(x - 5, y - 1, 10, 1);
    ctx.fillStyle = '#F8FAFC';
    ctx.fillRect(x - 2, y - 4 + bob, 4, 2);
    ctx.fillStyle = '#38BDF8';
    ctx.fillRect(x + 2, y - 4 + bob, 2, 2);
  }
}

export function drawBuildingSprite(
  ctx: CanvasRenderingContext2D,
  b: Building,
  sx: number,
  sy: number,
  time: number,
  perspectiveOwner: FactionOwner = 'player'
) {
  const x = Math.round(sx);
  const y = Math.round(sy);
  const pal = getTeamPalette(b.owner, perspectiveOwner);

  if (b.type === 'farm') {
    drawIsoDiamond(ctx, x, y, TILE_W - 2, TILE_H - 1, b.built ? '#6E502B' : '#574126', '#3E2D17');
    if (b.built) {
      ctx.fillStyle = b.farmFood > 60 ? '#84CC16' : '#CA8A04';
      for (let i = -2; i <= 2; i++) {
        ctx.fillRect(x - 6 + Math.abs(i) * 2, y + 6 + i, 8 - Math.abs(i) * 2, 1);
      }
      ctx.fillStyle = '#BEF264';
      ctx.fillRect(x - 3, y + 5, 5, 1);
      ctx.fillRect(x - 1, y + 8, 4, 1);
    }
    return;
  }

  const footprintW = b.size * TILE_W;
  const footprintH = b.size * TILE_H;

  if (!b.built) {
    drawIsoDiamond(ctx, x, y, footprintW, footprintH, 'rgba(120, 90, 50, 0.55)', '#D97706');
    const h = Math.max(4, Math.round(15 * b.buildProgress));
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - footprintW * 0.26, y + footprintH * 0.5 - h, 2, h);
    ctx.fillRect(x + footprintW * 0.26 - 2, y + footprintH * 0.5 - h, 2, h);
    ctx.fillStyle = '#D97706';
    ctx.fillRect(x - footprintW * 0.26, y + footprintH * 0.5 - h, footprintW * 0.52, 2);
    return;
  }

  const baseCY = y + footprintH * 0.5;

  if (b.type === 'palisade' || b.type === 'stone_wall') {
    const isStone = b.type === 'stone_wall';
    drawIsoDiamond(ctx, x, y + 2, TILE_W - 4, TILE_H - 2, isStone ? '#475569' : '#5C2D0C');
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 9, y - 5, 18, 14);
    ctx.fillStyle = isStone ? '#94A3B8' : '#92400E';
    ctx.fillRect(x - 8, y - 4, 8, 12);
    ctx.fillStyle = isStone ? '#64748B' : '#78350F';
    ctx.fillRect(x, y - 4, 8, 12);
    ctx.fillStyle = isStone ? '#CBD5E1' : '#B45309';
    ctx.fillRect(x - 8, y - 8, 4, 4);
    ctx.fillRect(x - 1, y - 8, 3, 4);
    ctx.fillRect(x + 4, y - 8, 4, 4);
    return;
  }

  if (b.type === 'house') {
    drawIsoDiamond(ctx, x, y + 1, TILE_W - 2, TILE_H - 1, '#57534E', '#292524');
    ctx.fillStyle = '#1E293B';
    ctx.fillRect(x - 10, y - 5, 20, 12);
    ctx.fillStyle = '#F5F5F4';
    ctx.fillRect(x - 9, y - 4, 9, 10);
    ctx.fillStyle = '#D6D3D1';
    ctx.fillRect(x, y - 4, 9, 10);
    // Timber beam
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 9, y - 4, 18, 1);
    ctx.fillRect(x - 5, y + 1, 3, 5);
    // Roof
    ctx.fillStyle = pal.dark;
    ctx.fillRect(x - 11, y - 9, 22, 5);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 10, y - 10, 20, 5);
    ctx.fillStyle = pal.light;
    ctx.fillRect(x - 7, y - 13, 14, 3);
    return;
  }

  if (b.type === 'watch_tower') {
    drawIsoDiamond(ctx, x, y + 1, TILE_W - 2, TILE_H - 1, '#334155', '#1E293B');
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 7, y - 19, 14, 26);
    ctx.fillStyle = '#CBD5E1';
    ctx.fillRect(x - 6, y - 18, 6, 24);
    ctx.fillStyle = '#94A3B8';
    ctx.fillRect(x, y - 18, 6, 24);
    ctx.fillStyle = '#E2E8F0';
    ctx.fillRect(x - 8, y - 23, 16, 5);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 7, y - 25, 14, 2);
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 1, y - 14, 2, 4);
    ctx.fillRect(x - 7, y - 25, 3, 2);
    ctx.fillRect(x + 4, y - 25, 3, 2);
    return;
  }

  // 2x2 Buildings Foundation Courtyard
  drawIsoDiamond(ctx, x, y + 2, footprintW - 2, footprintH - 1, '#57534E', '#292524');

  if (b.type === 'town_center') {
    // Outline
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 21, baseCY - 22, 42, 24);
    // Left Wing & Right Wing Masonry
    ctx.fillStyle = '#E7E5E4';
    ctx.fillRect(x - 19, baseCY - 15, 19, 15);
    ctx.fillStyle = '#A8A29E';
    ctx.fillRect(x, baseCY - 15, 19, 15);
    // Timber beams
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 19, baseCY - 15, 38, 2);
    // Pitched Shingled Roof
    ctx.fillStyle = pal.dark;
    ctx.fillRect(x - 22, baseCY - 22, 44, 7);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 20, baseCY - 23, 40, 6);
    ctx.fillStyle = pal.light;
    ctx.fillRect(x - 15, baseCY - 28, 30, 5);
    // Central Keep Bell Tower
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 6, baseCY - 36, 12, 14);
    ctx.fillStyle = '#F5F5F4';
    ctx.fillRect(x - 5, baseCY - 35, 10, 12);
    ctx.fillStyle = '#D97706';
    ctx.fillRect(x - 2, baseCY - 31, 4, 4); // Golden bell
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 7, baseCY - 39, 14, 4);
    // Animated Banner
    const wave = Math.round(Math.sin(time * 4) * 1);
    ctx.fillStyle = '#F8FAFC';
    ctx.fillRect(x, baseCY - 46, 1, 7);
    ctx.fillStyle = pal.light;
    ctx.fillRect(x + 1, baseCY - 46 + wave, 6, 3);
    // Grand Arch Gate
    ctx.fillStyle = '#451A03';
    ctx.fillRect(x - 5, baseCY - 9, 10, 11);
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 4, baseCY - 8, 8, 10);
  } else if (b.type === 'barracks') {
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 20, baseCY - 20, 40, 22);
    ctx.fillStyle = '#92400E';
    ctx.fillRect(x - 18, baseCY - 14, 18, 14);
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x, baseCY - 14, 18, 14);
    ctx.fillStyle = pal.dark;
    ctx.fillRect(x - 20, baseCY - 20, 40, 6);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 17, baseCY - 23, 34, 4);
    // Shield emblem & weapon rack
    ctx.fillStyle = '#E2E8F0';
    ctx.fillRect(x - 4, baseCY - 12, 8, 8);
    ctx.fillStyle = pal.light;
    ctx.fillRect(x - 3, baseCY - 11, 6, 6);
    ctx.fillStyle = '#94A3B8';
    ctx.fillRect(x + 10, baseCY - 8, 2, 8);
    ctx.fillRect(x + 13, baseCY - 8, 2, 8);
  } else if (b.type === 'archery_range') {
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 19, baseCY - 18, 38, 20);
    ctx.fillStyle = '#B45309';
    ctx.fillRect(x - 17, baseCY - 13, 34, 13);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 19, baseCY - 19, 38, 6);
    ctx.fillStyle = pal.light;
    ctx.fillRect(x - 14, baseCY - 21, 28, 3);
    // Bullseye target
    ctx.fillStyle = '#F8FAFC';
    ctx.fillRect(x + 9, baseCY - 8, 7, 7);
    ctx.fillStyle = '#EF4444';
    ctx.fillRect(x + 11, baseCY - 6, 3, 3);
  } else if (b.type === 'stable') {
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 20, baseCY - 19, 40, 21);
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 18, baseCY - 13, 36, 13);
    ctx.fillStyle = '#EAB308';
    ctx.fillRect(x - 20, baseCY - 19, 40, 6);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 13, baseCY - 22, 26, 3);
    ctx.fillStyle = '#292524';
    ctx.fillRect(x - 11, baseCY - 8, 7, 8);
    ctx.fillRect(x + 4, baseCY - 8, 7, 8);
    // Hay bale
    ctx.fillStyle = '#FACC15';
    ctx.fillRect(x - 3, baseCY - 4, 5, 4);
  } else if (b.type === 'blacksmith') {
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 19, baseCY - 19, 38, 21);
    ctx.fillStyle = '#57534E';
    ctx.fillRect(x - 17, baseCY - 14, 34, 14);
    ctx.fillStyle = '#334155';
    ctx.fillRect(x - 19, baseCY - 19, 38, 6);
    ctx.fillStyle = '#44403C';
    ctx.fillRect(x - 13, baseCY - 27, 6, 9);
    // Glowing forge hearth
    ctx.fillStyle = Math.sin(time * 9) > 0 ? '#F97316' : '#EF4444';
    ctx.fillRect(x - 5, baseCY - 7, 7, 6);
    ctx.fillStyle = '#FDE047';
    ctx.fillRect(x - 3, baseCY - 5, 3, 3);
  } else if (b.type === 'siege_workshop') {
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 20, baseCY - 20, 40, 22);
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 18, baseCY - 15, 36, 15);
    ctx.fillStyle = '#475569';
    ctx.fillRect(x - 20, baseCY - 20, 40, 6);
    ctx.fillStyle = '#CBD5E1';
    ctx.fillRect(x - 9, baseCY - 9, 18, 9);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 12, baseCY - 23, 24, 3);
  } else if (b.type === 'dock') {
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 21, baseCY - 6, 42, 11);
    ctx.fillStyle = '#92400E';
    ctx.fillRect(x - 20, baseCY - 5, 40, 8);
    ctx.fillStyle = '#451A03';
    ctx.fillRect(x - 17, baseCY + 5, 4, 6);
    ctx.fillRect(x + 13, baseCY + 5, 4, 6);
    ctx.fillStyle = '#B45309';
    ctx.fillRect(x - 13, baseCY - 17, 20, 12);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 15, baseCY - 21, 24, 5);
    ctx.fillStyle = '#D97706';
    ctx.fillRect(x + 10, baseCY - 24, 2, 19);
    ctx.fillRect(x + 10, baseCY - 24, 9, 2);
  } else if (b.type === 'castle') {
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 23, baseCY - 31, 46, 33);
    // Stone keep walls
    ctx.fillStyle = '#CBD5E1';
    ctx.fillRect(x - 21, baseCY - 21, 21, 23);
    ctx.fillStyle = '#94A3B8';
    ctx.fillRect(x, baseCY - 21, 21, 23);
    // Corner Towers
    ctx.fillStyle = '#E2E8F0';
    ctx.fillRect(x - 23, baseCY - 29, 8, 30);
    ctx.fillRect(x + 15, baseCY - 29, 8, 30);
    ctx.fillRect(x - 8, baseCY - 35, 16, 17);
    // Battlements & team roofs
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 24, baseCY - 32, 10, 4);
    ctx.fillRect(x + 14, baseCY - 32, 10, 4);
    ctx.fillRect(x - 9, baseCY - 39, 18, 5);
    ctx.fillStyle = pal.light;
    ctx.fillRect(x - 6, baseCY - 41, 12, 2);
    // Portcullis Gate
    ctx.fillStyle = '#1E293B';
    ctx.fillRect(x - 5, baseCY - 10, 10, 12);
    ctx.fillStyle = '#64748B';
    ctx.fillRect(x - 3, baseCY - 9, 1, 10);
    ctx.fillRect(x + 2, baseCY - 9, 1, 10);
    // Royal Flag
    ctx.fillStyle = '#F8FAFC';
    ctx.fillRect(x - 1, baseCY - 47, 1, 7);
    ctx.fillStyle = pal.light;
    ctx.fillRect(x, baseCY - 47, 7, 4);
  }

  if (b.hp < b.maxHp * 0.5) {
    const f = Math.round(Math.sin(time * 12 + b.id) * 2);
    ctx.fillStyle = '#EF4444';
    ctx.fillRect(x - 6, baseCY - 18 + f, 5, 6);
    ctx.fillStyle = '#FACC15';
    ctx.fillRect(x - 5, baseCY - 16 + f, 3, 4);
    if (b.hp < b.maxHp * 0.3) {
      ctx.fillStyle = '#F97316';
      ctx.fillRect(x + 4, baseCY - 15 - f, 4, 5);
    }
  }
}

export function drawUnitSprite(
  ctx: CanvasRenderingContext2D,
  u: Unit,
  sx: number,
  sy: number,
  time: number,
  perspectiveOwner: FactionOwner = 'player'
) {
  const x = Math.round(sx);
  const y = Math.round(sy);
  const pal = getTeamPalette(u.owner, perspectiveOwner);
  const bob = u.path.length > 0 ? Math.round(Math.abs(Math.sin(u.animTime)) * 1.6) : 0;
  const swing =
    u.task.startsWith('attack') || u.task === 'gather' || u.task === 'build'
      ? Math.round(Math.sin(u.animTime * 2) * 2)
      : 0;
  const dir = u.facing >= 0 ? 1 : -1;

  if (u.type === 'fishing_ship' || u.type === 'galley' || u.type === 'caravel') {
    const waveBob = Math.round(Math.sin(time * 3 + u.id) * 1);
    const wy = y + waveBob;
    ctx.save();
    ctx.translate(x, 0);
    if (dir < 0) ctx.scale(-1, 1);
    ctx.fillStyle = '#93C5FD';
    ctx.fillRect(-9, wy + 2, 18, 1);
    ctx.fillStyle = '#451A03';
    ctx.fillRect(-9, wy - 5, 18, 6);
    ctx.fillStyle = '#92400E';
    ctx.fillRect(-8, wy - 4, 16, 4);
    ctx.fillStyle = '#B45309';
    ctx.fillRect(-10, wy - 5, 20, 2);
    ctx.fillRect(9, wy - 7, 3, 2); // Prow pointing right (flipped when dir < 0)
    ctx.fillStyle = '#451A03';
    ctx.fillRect(-1, wy - 17, 2, 13);
    if (u.type === 'fishing_ship') {
      ctx.fillStyle = '#F8FAFC';
      ctx.fillRect(-4, wy - 15, 7, 8);
      ctx.fillStyle = pal.main;
      ctx.fillRect(-4, wy - 15, 7, 2);
    } else if (u.type === 'galley') {
      ctx.fillStyle = pal.main;
      ctx.fillRect(-6, wy - 16, 12, 9);
      ctx.fillStyle = pal.trim;
      ctx.fillRect(-2, wy - 14, 4, 5);
    } else {
      ctx.fillStyle = '#F8FAFC';
      ctx.fillRect(-7, wy - 16, 13, 9);
      ctx.fillStyle = pal.main;
      ctx.fillRect(-2, wy - 15, 4, 7);
    }
    ctx.restore();
    return;
  }

  if (u.type === 'ram') {
    ctx.fillStyle = 'rgba(0,0,0,0.32)';
    ctx.fillRect(x - 8, y - 1, 16, 3);
    ctx.fillStyle = '#0F172A';
    ctx.fillRect(x - 9, y - 11 - bob, 18, 9);
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x - 8, y - 10 - bob, 16, 7);
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 6, y - 11 - bob, 12, 3);
    ctx.fillStyle = '#CBD5E1';
    ctx.fillRect(x + (dir > 0 ? 7 : -11), y - 6 - bob, 4, 3);
    ctx.fillStyle = '#1E293B';
    ctx.fillRect(x - 6, y - 3, 3, 3);
    ctx.fillRect(x + 3, y - 3, 3, 3);
    return;
  }

  if (u.type === 'mangonel' || u.type === 'organ_gun') {
    ctx.save();
    ctx.translate(x, 0);
    if (dir < 0) ctx.scale(-1, 1);
    ctx.fillStyle = 'rgba(0,0,0,0.32)';
    ctx.fillRect(-7, y - 1, 14, 3);
    ctx.fillStyle = '#78350F';
    ctx.fillRect(-6, y - 7 - bob, 12, 5);
    ctx.fillStyle = '#1E293B';
    ctx.fillRect(-6, y - 3, 3, 3);
    ctx.fillRect(3, y - 3, 3, 3);
    if (u.type === 'mangonel') {
      ctx.fillStyle = '#B45309';
      ctx.fillRect(-2, y - 13 - bob, 3, 7);
      ctx.fillStyle = '#CBD5E1';
      ctx.fillRect(-4, y - 14 - bob, 4, 2);
    } else {
      ctx.fillStyle = '#F59E0B';
      ctx.fillRect(-2, y - 10 - bob, 9, 4);
      ctx.fillStyle = pal.main;
      ctx.fillRect(-5, y - 9 - bob, 4, 3);
    }
    ctx.restore();
    return;
  }

  const isMounted =
    u.type === 'scout' ||
    u.type === 'knight' ||
    u.type === 'coustillier' ||
    u.type === 'boyar' ||
    u.type === 'war_chariot';

  if (isMounted) {
    ctx.fillStyle = 'rgba(0,0,0,0.3)';
    ctx.fillRect(x - 6, y - 1, 12, 3);
    const horseColor = u.type === 'knight' ? '#451A03' : u.type === 'boyar' ? '#E2E8F0' : '#78350F';
    ctx.fillStyle = horseColor;
    ctx.fillRect(x - 5, y - 4 + (bob ? -1 : 0), 2, 4);
    ctx.fillRect(x + 3, y - 4 + (bob ? 0 : -1), 2, 4);
    ctx.fillRect(x - 6, y - 8 - bob, 12, 5);
    ctx.fillRect(x + (dir > 0 ? 4 : -7), y - 12 - bob, 3, 5);

    if (u.type === 'war_chariot') {
      ctx.fillStyle = '#F59E0B';
      ctx.fillRect(x + (dir > 0 ? -8 : 1), y - 9 - bob, 7, 5);
      ctx.fillStyle = '#FDE047';
      ctx.fillRect(x + (dir > 0 ? -7 : 3), y - 4, 4, 4);
    }

    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 3, y - 14 - bob, 6, 6);
    ctx.fillStyle = u.type === 'scout' ? '#FDE68A' : '#E2E8F0';
    ctx.fillRect(x - 2, y - 17 - bob, 4, 3);
    if (u.type === 'coustillier') {
      ctx.fillStyle = '#F43F5E';
      ctx.fillRect(x + (dir > 0 ? -3 : 1), y - 18 - bob, 2, 2);
    }
    ctx.fillStyle = u.type === 'war_chariot' ? '#D97706' : '#F8FAFC';
    ctx.fillRect(x + dir * (4 + swing), y - 16 - bob, 2, 9);
    return;
  }

  // Foot units with subtle dark outline & crisp gear
  ctx.fillStyle = 'rgba(0,0,0,0.28)';
  ctx.fillRect(x - 4, y - 1, 8, 2);

  ctx.fillStyle = '#0F172A';
  ctx.fillRect(x - 3, y - 11 - bob, 6, 7);

  ctx.fillStyle = '#1E293B';
  ctx.fillRect(x - 2, y - 4 + (bob ? -1 : 0), 2, 4);
  ctx.fillRect(x + 1, y - 4 + (bob ? 0 : -1), 2, 4);

  let tunic = pal.main;
  if (u.type === 'villager') tunic = pal.dark;
  if (u.type === 'teutonic_knight') tunic = '#F8FAFC';
  ctx.fillStyle = tunic;
  ctx.fillRect(x - 3, y - 10 - bob, 6, 6);

  if (u.type === 'teutonic_knight') {
    ctx.fillStyle = pal.main;
    ctx.fillRect(x - 1, y - 9 - bob, 2, 4);
  } else {
    ctx.fillStyle = pal.light;
    ctx.fillRect(x - 2, y - 9 - bob, 4, 2);
  }

  let headColor = '#FDBA74';
  if (u.type === 'militia' || u.type === 'spearman' || u.type === 'samurai' || u.type === 'teutonic_knight') {
    headColor = '#E2E8F0';
  } else if (u.type === 'janissary') {
    headColor = '#F8FAFC';
  } else if (u.type === 'plumed_archer') {
    headColor = '#10B981';
  }
  ctx.fillStyle = headColor;
  ctx.fillRect(x - 2, y - 14 - bob, 4, 4);
  if (u.type === 'janissary') {
    ctx.fillRect(x - 1, y - 17 - bob, 2, 3);
  } else if (u.type === 'samurai') {
    ctx.fillStyle = '#FACC15';
    ctx.fillRect(x - 3, y - 15 - bob, 6, 1);
  } else if (u.type === 'plumed_archer') {
    ctx.fillStyle = '#34D399';
    ctx.fillRect(x - 2, y - 16 - bob, 4, 2);
  }

  if (u.type === 'villager') {
    ctx.fillStyle = u.carryAmount > 0 ? '#FBBF24' : '#CBD5E1';
    ctx.fillRect(x + dir * 3, y - 9 - bob + swing, 2, 5);
  } else if (u.type === 'spearman') {
    ctx.fillStyle = '#78350F';
    ctx.fillRect(x + dir * 3, y - 16 - bob + swing, 1, 13);
    ctx.fillStyle = '#F8FAFC';
    ctx.fillRect(x + dir * 3, y - 18 - bob + swing, 2, 3);
  } else if (
    u.type === 'archer' ||
    u.type === 'plumed_archer' ||
    u.type === 'genoese_xbow' ||
    u.type === 'skirmisher'
  ) {
    ctx.fillStyle = '#B45309';
    ctx.fillRect(x + dir * 3, y - 12 - bob, 2, 6);
    if (u.type === 'genoese_xbow' || u.type === 'skirmisher') {
      ctx.fillStyle = pal.main;
      ctx.fillRect(x - dir * 4, y - 10 - bob, 2, 6);
    }
  } else if (u.type === 'janissary') {
    ctx.fillStyle = '#64748B';
    ctx.fillRect(x + dir * 2, y - 10 - bob, 6 * dir, 2);
  } else {
    ctx.fillStyle = '#F8FAFC';
    ctx.fillRect(x + dir * 3, y - 12 - bob + swing, 2, 6);
  }
}
