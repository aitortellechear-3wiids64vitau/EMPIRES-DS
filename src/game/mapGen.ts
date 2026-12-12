import { BUILDING_DATA, getEffectiveUnitStats } from './data';
import {
  AIBrainState,
  Building,
  FactionOwner,
  GameConfig,
  GameState,
  Owner,
  PlayerState,
  ResourceNode,
  ResourceNodeType,
  TerrainType,
  Tile,
  Unit,
  UnitType,
} from './types';

export const MAP_SIZE = 56;

function seededRandom(seed: number) {
  let s = seed % 2147483647;
  if (s <= 0) s += 2147483646;
  return () => {
    s = (s * 16807) % 2147483647;
    return (s - 1) / 2147483646;
  };
}

export function isWaterTerrain(t: TerrainType): boolean {
  return t === 'water' || t === 'shallow';
}

export function isLandPassableTerrain(t: TerrainType): boolean {
  return t === 'grass' || t === 'dirt' || t === 'sand' || t === 'snow' || t === 'shallow';
}

export function isShipPassableTerrain(t: TerrainType): boolean {
  return t === 'water' || t === 'shallow';
}

export function getTile(state: GameState, tx: number, ty: number): Tile | null {
  if (tx < 0 || ty < 0 || tx >= state.mapSize || ty >= state.mapSize) return null;
  return state.tiles[ty * state.mapSize + tx];
}

export function isTileOccupiedByBuilding(state: GameState, tx: number, ty: number, ignoreId?: number): boolean {
  for (const b of state.buildings) {
    if (b.hp <= 0 || b.id === ignoreId) continue;
    if (BUILDING_DATA[b.type].isWalkable) continue;
    if (tx >= b.tx && tx < b.tx + b.size && ty >= b.ty && ty < b.ty + b.size) {
      return true;
    }
  }
  return false;
}

export function isTileOccupiedByBlockingResource(state: GameState, tx: number, ty: number): boolean {
  for (const r of state.resources) {
    if (r.amount <= 0) continue;
    if (r.type === 'sheep' || r.type === 'deer' || r.type === 'fish') continue;
    if (r.tx === tx && r.ty === ty) return true;
  }
  return false;
}

function makePlayerState(owner: FactionOwner, civ: GameConfig['playerCiv']): PlayerState {
  return {
    owner,
    civ,
    age: 0,
    resources: { wood: 220, food: 220, gold: 100, stone: 150 },
    techs: [],
    popCap: 5,
    popUsed: 4,
    score: 0,
    kills: 0,
    losses: 0,
    buildingsBuilt: 1,
    resourcesGathered: 0,
    attackAlertTimer: 0,
    attackAlertX: 28,
    attackAlertY: 28,
  };
}

function makeAIBrain(owner: 'ai' | 'ai2', bx: number, by: number, diff: GameConfig['difficulty']): AIBrainState {
  return {
    owner,
    phase: 'dark_boom',
    decisionTimer: owner === 'ai' ? 1.0 : 1.5,
    attackTimer: 55,
    waveNumber: 0,
    underAttackTimer: 0,
    rallyX: bx + 4,
    rallyY: by + 4,
    desiredVillagers: diff === 'easy' ? 8 : diff === 'normal' ? 12 : 16,
    scoutedEnemyBase: false,
  };
}

export function createInitialGameState(config: GameConfig): GameState {
  const rand = seededRandom(Date.now() ^ Math.floor(Math.random() * 999999));
  const mapSize = MAP_SIZE;
  const tiles: Tile[] = new Array(mapSize * mapSize);

  const rivalCount = config.isMultiplayer ? 1 : config.rivalCount;
  const playerBase = { tx: 44, ty: 44 };
  const aiBase = rivalCount === 2 ? { tx: 10, ty: 24 } : { tx: 10, ty: 10 };
  const ai2Base = { tx: 24, ty: 10 };

  // 1. Generate base terrain
  for (let ty = 0; ty < mapSize; ty++) {
    for (let tx = 0; tx < mapSize; tx++) {
      let terrain: TerrainType = 'grass';
      const distPlayer = Math.hypot(tx - playerBase.tx, ty - playerBase.ty);
      const distAI = rivalCount >= 1 ? Math.hypot(tx - aiBase.tx, ty - aiBase.ty) : 999;
      const distAI2 = rivalCount === 2 ? Math.hypot(tx - ai2Base.tx, ty - ai2Base.ty) : 999;
      const diagDist = Math.abs(tx - ty);
      const sumCoord = tx + ty;

      if (config.mapType === 'islands') {
        const inChannel = sumCoord >= 48 && sumCoord <= 62;
        const isCrossing1 = Math.abs(tx - ty - 14) <= 1.8;
        const isCrossing2 = Math.abs(tx - ty + 14) <= 1.8;
        const outerSea = tx <= 2 || ty <= 2 || tx >= mapSize - 3 || ty >= mapSize - 3;
        const bayNoise = Math.sin(tx * 0.35) * Math.cos(ty * 0.35);

        if (outerSea || (inChannel && !isCrossing1 && !isCrossing2 && bayNoise > -0.55)) {
          terrain = 'water';
        } else if (inChannel && (isCrossing1 || isCrossing2)) {
          terrain = 'shallow';
        }
      } else if (config.mapType === 'mountain_pass') {
        const onRidge = sumCoord >= 52 && sumCoord <= 59;
        const pass1 = Math.abs(tx - ty) <= 3.2;
        const pass2 = Math.abs(tx - ty - 22) <= 2.6 || Math.abs(tx - ty + 22) <= 2.6;
        if (onRidge && !pass1 && !pass2) {
          terrain = 'rock';
        } else if (
          (tx <= 4 && ty >= mapSize - 11) ||
          (ty <= 4 && tx >= mapSize - 11) ||
          (diagDist > 26 && Math.hypot(tx - 28, ty - 28) > 25)
        ) {
          terrain = 'water';
        }
      } else if (config.mapType === 'snow') {
        terrain = 'snow';
        const lakeC = Math.hypot(tx - 28, ty - 28) < 5.5;
        const lakeW = Math.hypot(tx - 12, ty - 42) < 4.5;
        const lakeE = Math.hypot(tx - 42, ty - 12) < 4.5;
        if (lakeC || lakeW || lakeE) {
          terrain = 'water';
        } else if (rand() < 0.05 && distPlayer > 9 && distAI > 9 && distAI2 > 9) {
          terrain = 'rock';
        }
      } else {
        const lakeWest = Math.hypot(tx - 11, ty - 44) < 6.2;
        const lakeEast = Math.hypot(tx - 44, ty - 11) < 6.2;
        if (lakeWest || lakeEast) {
          terrain = 'water';
        } else if (rand() < 0.08 && distPlayer > 8 && distAI > 8 && distAI2 > 8) {
          terrain = 'dirt';
        }
      }

      if (distPlayer < 9.5 || distAI < 9.5 || distAI2 < 9.5) {
        terrain = config.mapType === 'snow' ? 'snow' : 'grass';
      }

      tiles[ty * mapSize + tx] = {
        tx,
        ty,
        terrain,
        elevation: terrain === 'rock' ? 2 : 0,
        variant: Math.floor(rand() * 4),
        fogPlayer: 0,
        fogAI: 0,
        fogAI2: 0,
      };
    }
  }

  // Coastline sand
  for (let ty = 1; ty < mapSize - 1; ty++) {
    for (let tx = 1; tx < mapSize - 1; tx++) {
      const tile = tiles[ty * mapSize + tx];
      if (tile.terrain !== 'grass') continue;
      const adjWater =
        tiles[ty * mapSize + (tx + 1)].terrain === 'water' ||
        tiles[ty * mapSize + (tx - 1)].terrain === 'water' ||
        tiles[(ty + 1) * mapSize + tx].terrain === 'water' ||
        tiles[(ty - 1) * mapSize + tx].terrain === 'water';
      if (adjWater) {
        tile.terrain = 'sand';
      }
    }
  }

  let nextId = 1;
  const resources: ResourceNode[] = [];
  const occupied = new Set<string>();
  const key = (tx: number, ty: number) => `${tx},${ty}`;

  const reserveArea = (cx: number, cy: number, r: number) => {
    for (let dy = -r; dy <= r; dy++) {
      for (let dx = -r; dx <= r; dx++) {
        occupied.add(key(cx + dx, cy + dy));
      }
    }
  };

  reserveArea(playerBase.tx, playerBase.ty, 5);
  if (rivalCount >= 1) reserveArea(aiBase.tx, aiBase.ty, 5);
  if (rivalCount === 2) reserveArea(ai2Base.tx, ai2Base.ty, 5);

  const addResource = (
    type: ResourceNodeType,
    tx: number,
    ty: number,
    amount: number,
    owner: Owner = 'gaia'
  ) => {
    if (tx < 1 || ty < 1 || tx >= mapSize - 1 || ty >= mapSize - 1) return false;
    const t = tiles[ty * mapSize + tx];
    if (type === 'fish') {
      if (t.terrain !== 'water') return false;
    } else {
      if (t.terrain === 'water' || t.terrain === 'rock' || t.terrain === 'shallow') return false;
    }
    if (occupied.has(key(tx, ty))) return false;
    occupied.add(key(tx, ty));
    resources.push({
      id: nextId++,
      type,
      tx,
      ty,
      x: tx + 0.5,
      y: ty + 0.5,
      amount,
      maxAmount: amount,
      owner,
      hp: type === 'deer' ? 12 : type === 'sheep' ? 10 : 999,
      maxHp: type === 'deer' ? 12 : type === 'sheep' ? 10 : 999,
      vx: 0,
      vy: 0,
      wanderTimer: rand() * 5,
      animSeed: rand() * 10,
    });
    return true;
  };

  const addCluster = (
    type: ResourceNodeType,
    cx: number,
    cy: number,
    count: number,
    amountEach: number,
    radius = 2
  ) => {
    let placed = 0;
    for (let attempt = 0; attempt < count * 6 && placed < count; attempt++) {
      const ox = Math.round((rand() * 2 - 1) * radius);
      const oy = Math.round((rand() * 2 - 1) * radius);
      if (addResource(type, cx + ox, cy + oy, amountEach)) {
        placed++;
      }
    }
  };

  const populateBaseResources = (bx: number, by: number, dir: number, owner: FactionOwner) => {
    addCluster('berry', bx + dir * 4, by - dir * 3, 6, 135, 1.8);
    addCluster('gold', bx - dir * 5, by + dir * 2, 4, 700, 1.5);
    addCluster('gold', bx + dir * 2, by + dir * 5, 3, 700, 1.5);
    addCluster('stone', bx + dir * 5, by - dir * 1, 3, 550, 1.4);
    addCluster('stone', bx - dir * 2, by - dir * 5, 3, 550, 1.4);
    for (let i = 0; i < 4; i++) {
      addResource('sheep', bx + (i % 2 === 0 ? -3 : 3), by + (i < 2 ? -3 : 3), 100, owner);
    }
    addCluster('deer', bx + dir * 6, by + dir * 4, 4, 140, 2);
    addCluster('tree', bx - dir * 6, by - dir * 5, 11, 110, 2.5);
    addCluster('tree', bx + dir * 5, by - dir * 6, 9, 110, 2.3);
  };

  populateBaseResources(playerBase.tx, playerBase.ty, -1, 'player');
  if (rivalCount >= 1) populateBaseResources(aiBase.tx, aiBase.ty, 1, 'ai');
  if (rivalCount === 2) populateBaseResources(ai2Base.tx, ai2Base.ty, 1, 'ai2');

  // Neutral forests, gold, stone, deer
  for (let i = 0; i < 24; i++) {
    const cx = 4 + Math.floor(rand() * (mapSize - 8));
    const cy = 4 + Math.floor(rand() * (mapSize - 8));
    if (Math.hypot(cx - playerBase.tx, cy - playerBase.ty) < 10) continue;
    if (rivalCount >= 1 && Math.hypot(cx - aiBase.tx, cy - aiBase.ty) < 10) continue;
    if (rivalCount === 2 && Math.hypot(cx - ai2Base.tx, cy - ai2Base.ty) < 10) continue;
    addCluster('tree', cx, cy, 8 + Math.floor(rand() * 8), 110, 2.5);
  }

  for (let i = 0; i < 8; i++) {
    const cx = 6 + Math.floor(rand() * (mapSize - 12));
    const cy = 6 + Math.floor(rand() * (mapSize - 12));
    if (Math.hypot(cx - playerBase.tx, cy - playerBase.ty) < 11) continue;
    if (rivalCount >= 1 && Math.hypot(cx - aiBase.tx, cy - aiBase.ty) < 11) continue;
    if (rivalCount === 2 && Math.hypot(cx - ai2Base.tx, cy - ai2Base.ty) < 11) continue;
    addCluster('gold', cx, cy, 4, 750, 1.5);
  }

  for (let i = 0; i < 6; i++) {
    const cx = 6 + Math.floor(rand() * (mapSize - 12));
    const cy = 6 + Math.floor(rand() * (mapSize - 12));
    if (Math.hypot(cx - playerBase.tx, cy - playerBase.ty) < 11) continue;
    if (rivalCount >= 1 && Math.hypot(cx - aiBase.tx, cy - aiBase.ty) < 11) continue;
    if (rivalCount === 2 && Math.hypot(cx - ai2Base.tx, cy - ai2Base.ty) < 11) continue;
    addCluster('stone', cx, cy, 3, 600, 1.4);
  }

  for (let i = 0; i < 6; i++) {
    const cx = 8 + Math.floor(rand() * (mapSize - 16));
    const cy = 8 + Math.floor(rand() * (mapSize - 16));
    addCluster('deer', cx, cy, 3, 140, 2);
  }

  for (let ty = 2; ty < mapSize - 2; ty += 3) {
    for (let tx = 2; tx < mapSize - 2; tx += 3) {
      if (tiles[ty * mapSize + tx].terrain === 'water' && rand() < 0.36) {
        addResource('fish', tx, ty, 225, 'gaia');
      }
    }
  }

  const state: GameState = {
    version: 2,
    config: { ...config, rivalCount },
    mapSize,
    tiles,
    resources,
    buildings: [],
    units: [],
    projectiles: [],
    particles: [],
    floatingTexts: [],
    notifications: [],
    player: makePlayerState('player', config.playerCiv),
    ai: rivalCount >= 1 ? makePlayerState('ai', config.aiCiv) : null,
    ai2: rivalCount === 2 ? makePlayerState('ai2', config.ai2Civ) : null,
    aiBrain: rivalCount >= 1 && !config.isMultiplayer ? makeAIBrain('ai', aiBase.tx, aiBase.ty, config.difficulty) : null,
    ai2Brain: rivalCount === 2 && !config.isMultiplayer ? makeAIBrain('ai2', ai2Base.tx, ai2Base.ty, config.difficulty) : null,
    elapsedTime: 0,
    treatyRemaining: config.treatySeconds,
    treatyWarned5Min: false,
    treatyEndedNotified: false,
    nextId,
    winner: null,
    winReason: null,
    cameraX: playerBase.tx + 1,
    cameraY: playerBase.ty + 1,
  };

  const spawnBuilding = (owner: FactionOwner, type: Building['type'], tx: number, ty: number) => {
    const stats = BUILDING_DATA[type];
    state.buildings.push({
      id: state.nextId++,
      type,
      owner,
      tx,
      ty,
      size: stats.size,
      hp: stats.hp,
      maxHp: stats.hp,
      built: true,
      buildProgress: 1,
      queue: [],
      rallyX: tx + (owner === 'player' ? -1 : 3),
      rallyY: ty + (owner === 'player' ? -1 : 3),
      attackCooldown: 0,
      garrisonIds: [],
      farmFood: 0,
    });
  };

  const spawnUnit = (owner: FactionOwner, type: UnitType, x: number, y: number) => {
    const p = owner === 'player' ? state.player : owner === 'ai' ? state.ai! : state.ai2!;
    const stats = getEffectiveUnitStats(type, p.civ, p.age, p.techs);
    state.units.push({
      id: state.nextId++,
      type,
      owner,
      x,
      y,
      vx: 0,
      vy: 0,
      hp: stats.hp,
      maxHp: stats.hp,
      stance: type === 'villager' ? 'defensive' : 'aggressive',
      task: 'idle',
      targetX: x,
      targetY: y,
      targetUnitId: null,
      targetBuildingId: null,
      targetResourceId: null,
      path: [],
      pathIndex: 0,
      repathTimer: 0,
      carryType: null,
      carryAmount: 0,
      gatherTimer: 0,
      attackCooldown: 0,
      chargeCooldown: 0,
      animTime: rand() * 5,
      facing: owner === 'player' ? -1 : 1,
      controlGroup: null,
      garrisonedInId: null,
      lastDamagedTime: -10,
    });
  };

  const spawnStarterBase = (owner: FactionOwner, bx: number, by: number) => {
    spawnBuilding(owner, 'town_center', bx, by);
    spawnUnit(owner, 'villager', bx - 0.8, by + 1.2);
    spawnUnit(owner, 'villager', bx + 2.5, by + 0.8);
    spawnUnit(owner, 'villager', bx + 0.8, by + 2.6);
    spawnUnit(owner, 'scout', bx - 1.5, by - 1.2);
  };

  spawnStarterBase('player', playerBase.tx, playerBase.ty);
  if (rivalCount >= 1) spawnStarterBase('ai', aiBase.tx, aiBase.ty);
  if (rivalCount === 2) spawnStarterBase('ai2', ai2Base.tx, ai2Base.ty);

  if (rivalCount === 0) {
    state.notifications.push({
      id: state.nextId++,
      text: 'Modo Libre: sin rivales. Construye tu imperio.',
      color: '#34D399',
      ttl: 6,
    });
  } else if (config.treatySeconds > 0) {
    const mins = Math.round(config.treatySeconds / 60);
    state.notifications.push({
      id: state.nextId++,
      text: `Tratado de Paz activo: ${mins} min sin combates.`,
      color: '#38BDF8',
      ttl: 6,
    });
  }

  return state;
}
