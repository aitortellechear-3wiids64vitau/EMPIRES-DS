import { sfx } from './audio';
import { CIVILIZATIONS } from './civs';
import {
  AGE_NAMES,
  BUILDING_DATA,
  TECH_DATA,
  UNIT_DATA,
  getAdjustedBuildingCost,
  getAdjustedTechCost,
  getAdjustedUnitCost,
  getEffectiveUnitStats,
  getTechMinAge,
} from './data';
import { getTile, isShipPassableTerrain, isTileOccupiedByBlockingResource, isTileOccupiedByBuilding } from './mapGen';
import {
  findAdjacentTileToRect,
  findNearestWalkableTile,
  findPathAStar,
  isTreatyBlockedTile,
  isTileWalkable,
} from './pathfinding';
import {
  Building,
  BuildingType,
  FactionOwner,
  GameState,
  Owner,
  PlayerState,
  RemoteCommand,
  ResourceCost,
  ResourceNode,
  Resources,
  TechId,
  Tile,
  Unit,
  UnitType,
} from './types';

export function getPlayerState(state: GameState, owner: FactionOwner): PlayerState {
  if (owner === 'player') return state.player;
  if (owner === 'ai' && state.ai) return state.ai;
  if (owner === 'ai2' && state.ai2) return state.ai2;
  return state.player;
}

export function getFogLevel(tile: Tile, owner: FactionOwner): number {
  if (owner === 'player') return tile.fogPlayer;
  if (owner === 'ai') return tile.fogAI;
  return tile.fogAI2;
}

export function canAfford(res: Resources, cost: ResourceCost): boolean {
  return (
    res.wood >= cost.wood &&
    res.food >= cost.food &&
    res.gold >= cost.gold &&
    res.stone >= cost.stone
  );
}

export function spendResources(res: Resources, cost: ResourceCost): void {
  res.wood -= cost.wood;
  res.food -= cost.food;
  res.gold -= cost.gold;
  res.stone -= cost.stone;
}

export function refundResources(res: Resources, cost: ResourceCost): void {
  res.wood += cost.wood;
  res.food += cost.food;
  res.gold += cost.gold;
  res.stone += cost.stone;
}

export function addNotification(state: GameState, text: string, color = '#FBBF24', ttl = 4.5): void {
  state.notifications.unshift({
    id: state.nextId++,
    text,
    color,
    ttl,
  });
  if (state.notifications.length > 4) {
    state.notifications.length = 4;
  }
}

export function recomputePopulation(state: GameState): void {
  const activeOwners: FactionOwner[] = ['player'];
  if (state.ai) activeOwners.push('ai');
  if (state.ai2) activeOwners.push('ai2');

  for (const owner of activeOwners) {
    const p = getPlayerState(state, owner);
    let cap = 0;
    for (const b of state.buildings) {
      if (b.owner === owner && b.built && b.hp > 0) {
        cap += BUILDING_DATA[b.type].popBonus;
      }
    }
    p.popCap = Math.min(80, cap);
    let used = 0;
    for (const u of state.units) {
      if (u.owner === owner && u.hp > 0) used++;
    }
    p.popUsed = used;
  }
}

export function canPlaceBuilding(
  state: GameState,
  owner: FactionOwner,
  type: BuildingType,
  tx: number,
  ty: number,
  checkFog = false
): boolean {
  const stats = BUILDING_DATA[type];
  const p = getPlayerState(state, owner);
  if (p.age < stats.minAge) return false;

  if (tx < 1 || ty < 1 || tx + stats.size >= state.mapSize - 1 || ty + stats.size >= state.mapSize - 1) {
    return false;
  }

  let hasWaterAdjacent = false;
  for (let dy = 0; dy < stats.size; dy++) {
    for (let dx = 0; dx < stats.size; dx++) {
      const cx = tx + dx;
      const cy = ty + dy;
      if (isTreatyBlockedTile(state, owner, cx, cy)) return false;
      const tile = getTile(state, cx, cy);
      if (!tile) return false;
      if (checkFog && getFogLevel(tile, owner) === 0) return false;

      if (stats.isCoastal) {
        if (tile.terrain === 'rock') return false;
        if (tile.terrain === 'water' || tile.terrain === 'shallow') hasWaterAdjacent = true;
      } else {
        if (tile.terrain === 'water' || tile.terrain === 'rock' || tile.terrain === 'shallow') {
          return false;
        }
      }

      if (isTileOccupiedByBuilding(state, cx, cy)) return false;
      if (isTileOccupiedByBlockingResource(state, cx, cy)) return false;
    }
  }

  if (stats.isCoastal) {
    let hasLand = false;
    for (let dy = -1; dy <= stats.size; dy++) {
      for (let dx = -1; dx <= stats.size; dx++) {
        const t = getTile(state, tx + dx, ty + dy);
        if (!t) continue;
        if (t.terrain === 'water' || t.terrain === 'shallow') hasWaterAdjacent = true;
        if (t.terrain === 'grass' || t.terrain === 'sand' || t.terrain === 'dirt') hasLand = true;
      }
    }
    if (!hasWaterAdjacent || !hasLand) return false;
  }

  return true;
}

export function placeBuildingOrder(
  state: GameState,
  owner: FactionOwner,
  type: BuildingType,
  tx: number,
  ty: number,
  builders: Unit[],
  checkFog = false
): Building | null {
  const p = getPlayerState(state, owner);
  const cost = getAdjustedBuildingCost(type, p.civ);
  if (!canAfford(p.resources, cost)) return null;
  if (!canPlaceBuilding(state, owner, type, tx, ty, checkFog)) return null;

  spendResources(p.resources, cost);
  const stats = BUILDING_DATA[type];
  const mods = CIVILIZATIONS[p.civ].modifiers;
  let farmFood = 0;
  if (type === 'farm') {
    farmFood = 180 + (mods.freeFarmUpgrade || p.techs.includes('horse_collar') ? 100 : 0);
  }

  const building: Building = {
    id: state.nextId++,
    type,
    owner,
    tx,
    ty,
    size: stats.size,
    hp: Math.max(10, Math.round(stats.hp * 0.1)),
    maxHp: stats.hp,
    built: false,
    buildProgress: 0.05,
    queue: [],
    rallyX: tx + (owner === 'player' ? -1 : stats.size),
    rallyY: ty + (owner === 'player' ? -1 : stats.size),
    attackCooldown: 0,
    garrisonIds: [],
    farmFood,
  };
  state.buildings.push(building);

  for (const v of builders) {
    if (v.owner !== owner || v.type !== 'villager') continue;
    orderUnitToBuild(state, v, building);
  }
  return building;
}

export function orderUnitToBuild(state: GameState, unit: Unit, building: Building): void {
  unit.task = 'build';
  unit.targetBuildingId = building.id;
  unit.targetUnitId = null;
  unit.targetResourceId = null;
  const adj = findAdjacentTileToRect(state, unit.x, unit.y, building.tx, building.ty, building.size, false, unit.owner);
  if (adj) {
    unit.targetX = adj.tx + 0.5;
    unit.targetY = adj.ty + 0.5;
    unit.path = findPathAStar(state, unit.x, unit.y, adj.tx, adj.ty, false, unit.owner);
    unit.pathIndex = 0;
  }
}

export function getAvailableUnitsForBuilding(state: GameState, building: Building): UnitType[] {
  if (building.owner === 'gaia') return [];
  const p = getPlayerState(state, building.owner);
  if (building.type === 'castle') {
    return [CIVILIZATIONS[p.civ].uniqueUnit];
  }
  const base = [...BUILDING_DATA[building.type].trains];
  if (building.type === 'dock') {
    return base.filter((u) => u !== 'caravel' || (p.civ === 'portuguese' && p.age >= 2));
  }
  return base;
}

export function getAvailableTechsForBuilding(state: GameState, building: Building): TechId[] {
  if (building.owner === 'gaia') return [];
  const p = getPlayerState(state, building.owner);
  return BUILDING_DATA[building.type].techs.filter((tid) => {
    if (p.techs.includes(tid)) return false;
    for (const b of state.buildings) {
      if (b.owner === building.owner && b.queue.some((q) => q.kind === 'tech' && q.id === tid)) {
        return false;
      }
    }
    if (tid === 'age_1' && p.age !== 0) return false;
    if (tid === 'age_2' && p.age !== 1) return false;
    if (tid === 'age_3' && p.age !== 2) return false;
    if (tid === 'horse_collar' && CIVILIZATIONS[p.civ].modifiers.freeFarmUpgrade) return false;
    return true;
  });
}

export function queueProduction(
  state: GameState,
  buildingId: number,
  kind: 'unit' | 'tech',
  id: UnitType | TechId
): boolean {
  const b = state.buildings.find((item) => item.id === buildingId);
  if (!b || !b.built || b.hp <= 0 || b.owner === 'gaia') return false;
  if (b.queue.length >= 5) return false;

  const p = getPlayerState(state, b.owner);
  if (kind === 'unit') {
    const uType = id as UnitType;
    const stats = UNIT_DATA[uType];
    if (p.age < stats.minAge) return false;
    const cost = getAdjustedUnitCost(uType, p.civ);
    if (!canAfford(p.resources, cost)) return false;
    spendResources(p.resources, cost);
    b.queue.push({
      kind: 'unit',
      id: uType,
      progress: 0,
      totalTime: stats.trainTime,
      cost,
    });
    return true;
  } else {
    const tId = id as TechId;
    if (p.techs.includes(tId)) return false;
    const minAge = getTechMinAge(tId, p.civ);
    if (p.age < minAge) return false;
    if (tId === 'age_1' && p.age !== 0) return false;
    if (tId === 'age_2' && p.age !== 1) return false;
    if (tId === 'age_3' && p.age !== 2) return false;

    const cost = getAdjustedTechCost(tId, p.civ);
    if (!canAfford(p.resources, cost)) return false;
    spendResources(p.resources, cost);
    b.queue.push({
      kind: 'tech',
      id: tId,
      progress: 0,
      totalTime: TECH_DATA[tId].researchTime,
      cost,
    });
    return true;
  }
}

export function cancelProduction(state: GameState, buildingId: number, idx: number): void {
  const b = state.buildings.find((item) => item.id === buildingId);
  if (!b || b.owner === 'gaia') return;
  if (idx < 0 || idx >= b.queue.length) return;
  const item = b.queue.splice(idx, 1)[0];
  refundResources(getPlayerState(state, b.owner).resources, item.cost);
}

export function spawnTrainedUnit(state: GameState, b: Building, uType: UnitType): Unit | null {
  if (b.owner === 'gaia') return null;
  const p = getPlayerState(state, b.owner);
  const stats = getEffectiveUnitStats(uType, p.civ, p.age, p.techs);
  const isNaval = !!stats.isNaval;

  const spawnTile =
    findNearestWalkableTile(state, Math.round(b.rallyX), Math.round(b.rallyY), isNaval, b.owner, 4) ||
    findAdjacentTileToRect(state, b.tx + b.size / 2, b.ty + b.size / 2, b.tx, b.ty, b.size, isNaval, b.owner);

  if (!spawnTile) return null;

  const unit: Unit = {
    id: state.nextId++,
    type: uType,
    owner: b.owner,
    x: spawnTile.tx + 0.5,
    y: spawnTile.ty + 0.5,
    vx: 0,
    vy: 0,
    hp: stats.hp,
    maxHp: stats.hp,
    stance: uType === 'villager' ? 'defensive' : 'aggressive',
    task: 'idle',
    targetX: spawnTile.tx + 0.5,
    targetY: spawnTile.ty + 0.5,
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
    animTime: 0,
    facing: b.owner === 'player' ? -1 : 1,
    controlGroup: null,
    garrisonedInId: null,
    lastDamagedTime: -10,
  };
  state.units.push(unit);

  if (Math.hypot(b.rallyX - unit.x, b.rallyY - unit.y) > 1.2) {
    issueMoveCommand(state, [unit], b.rallyX, b.rallyY, false);
  }
  return unit;
}

export function issueMoveCommand(
  state: GameState,
  units: Unit[],
  destX: number,
  destY: number,
  attackMove = false
): void {
  if (units.length === 0) return;
  const cols = Math.ceil(Math.sqrt(units.length));
  const spacing = 0.85;

  units.forEach((u, idx) => {
    const row = Math.floor(idx / cols) - Math.floor(units.length / cols / 2);
    const col = (idx % cols) - Math.floor(cols / 2);
    const ox = Math.max(1, Math.min(state.mapSize - 2, destX + col * spacing));
    const oy = Math.max(1, Math.min(state.mapSize - 2, destY + row * spacing));

    const isNaval = !!UNIT_DATA[u.type].isNaval;
    const targetTile = findNearestWalkableTile(state, Math.floor(ox), Math.floor(oy), isNaval, u.owner, 5);
    if (!targetTile) return;

    u.task = attackMove ? 'attack_move' : 'move';
    u.targetX = targetTile.tx + 0.5;
    u.targetY = targetTile.ty + 0.5;
    u.targetUnitId = null;
    u.targetBuildingId = null;
    u.targetResourceId = null;
    u.path = findPathAStar(state, u.x, u.y, targetTile.tx, targetTile.ty, isNaval, u.owner);
    u.pathIndex = 0;
  });
}

export function issueGatherCommand(state: GameState, units: Unit[], node: ResourceNode): void {
  for (const u of units) {
    const isFishing = u.type === 'fishing_ship' && node.type === 'fish';
    const isVillager = u.type === 'villager' && node.type !== 'fish';
    if (!isFishing && !isVillager) {
      issueMoveCommand(state, [u], node.x, node.y, false);
      continue;
    }

    if (node.type === 'sheep' && node.owner === 'gaia') {
      node.owner = u.owner;
    }

    u.task = 'gather';
    u.targetResourceId = node.id;
    u.targetBuildingId = null;
    u.targetUnitId = null;

    const isNaval = !!UNIT_DATA[u.type].isNaval;
    const adj =
      node.type === 'sheep' || node.type === 'deer'
        ? findNearestWalkableTile(state, Math.floor(node.x), Math.floor(node.y), isNaval, u.owner, 3)
        : findAdjacentTileToRect(state, u.x, u.y, node.tx, node.ty, 1, isNaval, u.owner);

    if (adj) {
      u.targetX = adj.tx + 0.5;
      u.targetY = adj.ty + 0.5;
      u.path = findPathAStar(state, u.x, u.y, adj.tx, adj.ty, isNaval, u.owner);
      u.pathIndex = 0;
    }
  }
}

export function issueAttackUnitCommand(state: GameState, units: Unit[], target: Unit, localOwner: FactionOwner = 'player'): void {
  if (state.treatyRemaining > 0) {
    if (units.some((u) => u.owner === localOwner)) {
      addNotification(state, 'Tratado de Paz activo: no puedes atacar.', '#38BDF8', 2.5);
      sfx.error();
    }
    return;
  }
  for (const u of units) {
    if (u.type === 'fishing_ship') continue;
    u.task = 'attack_unit';
    u.targetUnitId = target.id;
    u.targetBuildingId = null;
    u.targetResourceId = null;
    const isNaval = !!UNIT_DATA[u.type].isNaval;
    u.path = findPathAStar(state, u.x, u.y, Math.floor(target.x), Math.floor(target.y), isNaval, u.owner);
    u.pathIndex = 0;
  }
}

export function issueAttackBuildingCommand(state: GameState, units: Unit[], target: Building, localOwner: FactionOwner = 'player'): void {
  if (state.treatyRemaining > 0) {
    if (units.some((u) => u.owner === localOwner)) {
      addNotification(state, 'Tratado de Paz activo: no puedes atacar.', '#38BDF8', 2.5);
      sfx.error();
    }
    return;
  }
  for (const u of units) {
    if (u.type === 'fishing_ship') continue;
    u.task = 'attack_building';
    u.targetBuildingId = target.id;
    u.targetUnitId = null;
    u.targetResourceId = null;
    const isNaval = !!UNIT_DATA[u.type].isNaval;
    const adj = findAdjacentTileToRect(state, u.x, u.y, target.tx, target.ty, target.size, isNaval, u.owner);
    if (adj) {
      u.targetX = adj.tx + 0.5;
      u.targetY = adj.ty + 0.5;
      u.path = findPathAStar(state, u.x, u.y, adj.tx, adj.ty, isNaval, u.owner);
      u.pathIndex = 0;
    }
  }
}

export function issueSmartRightClick(
  state: GameState,
  selectedUnits: Unit[],
  worldX: number,
  worldY: number,
  commanderOwner: FactionOwner = 'player'
): boolean {
  if (selectedUnits.length === 0) return false;

  // 1. Enemy unit near click
  let enemyUnit: Unit | null = null;
  let bestUDist = 1.05;
  for (const u of state.units) {
    if (u.owner === commanderOwner || u.owner === 'gaia' || u.hp <= 0) continue;
    const d = Math.hypot(u.x - worldX, u.y - worldY);
    if (d < bestUDist) {
      bestUDist = d;
      enemyUnit = u;
    }
  }
  if (enemyUnit) {
    issueAttackUnitCommand(state, selectedUnits, enemyUnit, commanderOwner);
    sfx.order();
    return true;
  }

  // 2. Building near click
  for (const b of state.buildings) {
    if (b.hp <= 0) continue;
    if (worldX >= b.tx - 0.3 && worldX <= b.tx + b.size + 0.3 && worldY >= b.ty - 0.3 && worldY <= b.ty + b.size + 0.3) {
      if (b.owner !== commanderOwner && b.owner !== 'gaia') {
        issueAttackBuildingCommand(state, selectedUnits, b, commanderOwner);
        sfx.order();
        return true;
      } else if (b.owner === commanderOwner) {
        const villagers = selectedUnits.filter((u) => u.type === 'villager');
        if (villagers.length > 0) {
          if (!b.built) {
            villagers.forEach((v) => orderUnitToBuild(state, v, b));
            sfx.order();
            return true;
          }
          if (b.type === 'farm' && b.farmFood > 0) {
            villagers.forEach((v) => {
              v.task = 'gather';
              v.targetBuildingId = b.id;
              v.targetResourceId = null;
              v.targetUnitId = null;
              v.targetX = b.tx + 0.5;
              v.targetY = b.ty + 0.5;
              v.path = findPathAStar(state, v.x, v.y, b.tx, b.ty, false, v.owner);
              v.pathIndex = 0;
            });
            sfx.order();
            return true;
          }
          if (b.hp < b.maxHp) {
            villagers.forEach((v) => {
              v.task = 'repair';
              v.targetBuildingId = b.id;
              const adj = findAdjacentTileToRect(state, v.x, v.y, b.tx, b.ty, b.size, false, v.owner);
              if (adj) {
                v.targetX = adj.tx + 0.5;
                v.targetY = adj.ty + 0.5;
                v.path = findPathAStar(state, v.x, v.y, adj.tx, adj.ty, false, v.owner);
                v.pathIndex = 0;
              }
            });
            sfx.order();
            return true;
          }
          if (BUILDING_DATA[b.type].isDropoff) {
            villagers.forEach((v) => {
              if (v.carryAmount > 0 && v.carryType) {
                v.task = 'return_resource';
                v.targetBuildingId = b.id;
                const adj = findAdjacentTileToRect(state, v.x, v.y, b.tx, b.ty, b.size, false, v.owner);
                if (adj) {
                  v.path = findPathAStar(state, v.x, v.y, adj.tx, adj.ty, false, v.owner);
                  v.pathIndex = 0;
                }
              }
            });
            sfx.order();
            return true;
          }
        }
      }
    }
  }

  // 3. Resource node near click
  let bestNode: ResourceNode | null = null;
  let bestRDist = 1.15;
  for (const r of state.resources) {
    if (r.amount <= 0) continue;
    const d = Math.hypot(r.x - worldX, r.y - worldY);
    if (d < bestRDist) {
      bestRDist = d;
      bestNode = r;
    }
  }
  if (bestNode) {
    issueGatherCommand(state, selectedUnits, bestNode);
    sfx.order();
    return true;
  }

  // 4. Move to terrain
  issueMoveCommand(state, selectedUnits, worldX, worldY, false);
  sfx.order();
  return true;
}

export function applyRemoteCommand(state: GameState, owner: FactionOwner, cmd: RemoteCommand): void {
  if (cmd.type === 'smart_right_click') {
    const units = state.units.filter((u) => cmd.unitIds.includes(u.id) && u.owner === owner && u.hp > 0);
    issueSmartRightClick(state, units, cmd.wx, cmd.wy, owner);
  } else if (cmd.type === 'move') {
    const units = state.units.filter((u) => cmd.unitIds.includes(u.id) && u.owner === owner && u.hp > 0);
    issueMoveCommand(state, units, cmd.wx, cmd.wy, cmd.attackMove);
  } else if (cmd.type === 'place_building') {
    const builders = state.units.filter((u) => cmd.builderIds.includes(u.id) && u.owner === owner && u.hp > 0);
    placeBuildingOrder(state, owner, cmd.bType, cmd.tx, cmd.ty, builders, false);
  } else if (cmd.type === 'queue_prod') {
    const b = state.buildings.find((item) => item.id === cmd.buildingId && item.owner === owner);
    if (b) queueProduction(state, b.id, cmd.kind, cmd.id);
  } else if (cmd.type === 'cancel_prod') {
    const b = state.buildings.find((item) => item.id === cmd.buildingId && item.owner === owner);
    if (b) cancelProduction(state, b.id, cmd.idx);
  } else if (cmd.type === 'set_stance') {
    for (const u of state.units) {
      if (u.owner === owner && cmd.unitIds.includes(u.id)) u.stance = cmd.stance;
    }
  } else if (cmd.type === 'set_rally') {
    const b = state.buildings.find((item) => item.id === cmd.buildingId && item.owner === owner);
    if (b) {
      b.rallyX = Math.max(1, Math.min(state.mapSize - 2, cmd.wx));
      b.rallyY = Math.max(1, Math.min(state.mapSize - 2, cmd.wy));
    }
  }
}

function getDropoffBuilding(state: GameState, u: Unit): Building | null {
  let best: Building | null = null;
  let bestDist = Infinity;
  for (const b of state.buildings) {
    if (b.owner !== u.owner || !b.built || b.hp <= 0) continue;
    if (!BUILDING_DATA[b.type].isDropoff) continue;
    if (u.type === 'fishing_ship' && b.type !== 'dock') continue;
    const cx = b.tx + b.size / 2;
    const cy = b.ty + b.size / 2;
    const d = Math.hypot(cx - u.x, cy - u.y);
    if (d < bestDist) {
      bestDist = d;
      best = b;
    }
  }
  return best;
}

function findNextSimilarResource(state: GameState, u: Unit, type: ResourceNode['type'], ox: number, oy: number): ResourceNode | null {
  let best: ResourceNode | null = null;
  let bestDist = 11;
  for (const r of state.resources) {
    if (r.amount <= 0 || r.type !== type) continue;
    if (isTreatyBlockedTile(state, u.owner, r.tx, r.ty)) continue;
    const d = Math.hypot(r.x - ox, r.y - oy);
    if (d < bestDist) {
      bestDist = d;
      best = r;
    }
  }
  return best;
}

function updateFogOfWar(state: GameState): void {
  const N = state.mapSize;
  for (let i = 0; i < state.tiles.length; i++) {
    if (state.tiles[i].fogPlayer === 2) state.tiles[i].fogPlayer = 1;
    if (state.tiles[i].fogAI === 2) state.tiles[i].fogAI = 1;
    if (state.tiles[i].fogAI2 === 2) state.tiles[i].fogAI2 = 1;
  }

  const reveal = (cx: number, cy: number, radius: number, owner: FactionOwner) => {
    const r2 = radius * radius;
    const minX = Math.max(0, Math.floor(cx - radius));
    const maxX = Math.min(N - 1, Math.ceil(cx + radius));
    const minY = Math.max(0, Math.floor(cy - radius));
    const maxY = Math.min(N - 1, Math.ceil(cy + radius));
    for (let ty = minY; ty <= maxY; ty++) {
      for (let tx = minX; tx <= maxX; tx++) {
        const dx = tx + 0.5 - cx;
        const dy = ty + 0.5 - cy;
        if (dx * dx + dy * dy <= r2) {
          const t = state.tiles[ty * N + tx];
          if (owner === 'player') t.fogPlayer = 2;
          else if (owner === 'ai') t.fogAI = 2;
          else t.fogAI2 = 2;
        }
      }
    }
  };

  for (const u of state.units) {
    if (u.hp <= 0 || u.owner === 'gaia') continue;
    reveal(u.x, u.y, UNIT_DATA[u.type].los, u.owner);
  }
  for (const b of state.buildings) {
    if (b.hp <= 0 || b.owner === 'gaia') continue;
    const los = b.built ? BUILDING_DATA[b.type].los : 3;
    reveal(b.tx + b.size / 2, b.ty + b.size / 2, los, b.owner);
  }
}

function spawnParticle(
  state: GameState,
  kind: GameState['particles'][0]['kind'],
  x: number,
  y: number,
  color: string,
  life = 0.7
) {
  if (state.particles.length > 140) return;
  state.particles.push({
    id: state.nextId++,
    kind,
    x,
    y,
    z: 0,
    vx: (Math.random() - 0.5) * 0.5,
    vy: (Math.random() - 0.5) * 0.5,
    vz: 0.7 + Math.random() * 0.6,
    life,
    maxLife: life,
    color,
  });
}

function addFloatingText(state: GameState, x: number, y: number, text: string, color: string) {
  if (state.floatingTexts.length > 25) return;
  state.floatingTexts.push({
    id: state.nextId++,
    x,
    y,
    text,
    color,
    life: 1.1,
    maxLife: 1.1,
  });
}

function applyDamageToUnit(
  state: GameState,
  attackerOwner: Owner,
  attackerType: UnitType | 'tower',
  target: Unit,
  rawDamage: number,
  isPierce: boolean
) {
  if (target.hp <= 0 || target.owner === 'gaia') return;
  const tOwner = target.owner as FactionOwner;
  const tp = getPlayerState(state, tOwner);
  const tStats = getEffectiveUnitStats(target.type, tp.civ, tp.age, tp.techs);

  let dmg = rawDamage;
  if (attackerType !== 'tower') {
    const aStats = UNIT_DATA[attackerType];
    if (aStats.bonusVsCavalry && tStats.category === 'cavalry') dmg += aStats.bonusVsCavalry;
    if (aStats.bonusVsArcher && tStats.category === 'archer') dmg += aStats.bonusVsArcher;
    if (aStats.bonusVsUnique && tStats.isUnique) dmg += aStats.bonusVsUnique;
  }

  const armor = isPierce ? tStats.pierceArmor : tStats.meleeArmor;
  const finalDmg = Math.max(1, dmg - armor);
  target.hp -= finalDmg;
  target.lastDamagedTime = state.elapsedTime;
  spawnParticle(state, 'hit', target.x, target.y, '#EF4444', 0.35);

  if (tp.attackAlertTimer <= 0) {
    tp.attackAlertTimer = 6;
    tp.attackAlertX = target.x;
    tp.attackAlertY = target.y;
    if (tOwner === 'player') sfx.alert();
  }
  if (tOwner === 'ai' && state.aiBrain) {
    state.aiBrain.underAttackTimer = 10;
  } else if (tOwner === 'ai2' && state.ai2Brain) {
    state.ai2Brain.underAttackTimer = 10;
  }

  if (target.hp <= 0) {
    target.hp = 0;
    tp.losses++;
    if (attackerOwner !== 'gaia') {
      const ap = getPlayerState(state, attackerOwner);
      ap.kills++;
      ap.score += 25;
    }
  }
}

function applyDamageToBuilding(
  state: GameState,
  attackerOwner: Owner,
  attackerType: UnitType | 'tower',
  target: Building,
  rawDamage: number,
  isPierce: boolean
) {
  if (target.hp <= 0 || target.owner === 'gaia') return;
  const tOwner = target.owner as FactionOwner;
  const tp = getPlayerState(state, tOwner);

  let dmg = rawDamage;
  if (attackerType !== 'tower') {
    const aStats = UNIT_DATA[attackerType];
    if (aStats.bonusVsBuilding) dmg += aStats.bonusVsBuilding;
  }
  const armor = isPierce ? 4 : 1;
  const finalDmg = Math.max(1, dmg - armor);
  target.hp -= finalDmg;
  spawnParticle(state, 'hit', target.tx + target.size / 2, target.ty + target.size / 2, '#F97316', 0.4);

  if (tp.attackAlertTimer <= 0) {
    tp.attackAlertTimer = 6;
    tp.attackAlertX = target.tx + target.size / 2;
    tp.attackAlertY = target.ty + target.size / 2;
    if (tOwner === 'player') sfx.alert();
  }
  if (tOwner === 'ai' && state.aiBrain) {
    state.aiBrain.underAttackTimer = 10;
  } else if (tOwner === 'ai2' && state.ai2Brain) {
    state.ai2Brain.underAttackTimer = 10;
  }

  if (target.hp <= 0) {
    target.hp = 0;
    spawnParticle(state, 'smoke', target.tx + target.size / 2, target.ty + target.size / 2, '#475569', 1.2);
    if (attackerOwner !== 'gaia') {
      getPlayerState(state, attackerOwner).score += 80;
    }
  }
}

let fogTimer = 0;

export function updateGameState(state: GameState, dt: number): void {
  if (state.winner) return;

  state.elapsedTime += dt;

  for (let i = state.notifications.length - 1; i >= 0; i--) {
    state.notifications[i].ttl -= dt;
    if (state.notifications[i].ttl <= 0) state.notifications.splice(i, 1);
  }

  for (const owner of ['player', 'ai', 'ai2'] as const) {
    const p = owner === 'player' ? state.player : owner === 'ai' ? state.ai : state.ai2;
    if (p && p.attackAlertTimer > 0) {
      p.attackAlertTimer = Math.max(0, p.attackAlertTimer - dt);
    }
  }
  if (state.aiBrain && state.aiBrain.underAttackTimer > 0) {
    state.aiBrain.underAttackTimer = Math.max(0, state.aiBrain.underAttackTimer - dt);
  }
  if (state.ai2Brain && state.ai2Brain.underAttackTimer > 0) {
    state.ai2Brain.underAttackTimer = Math.max(0, state.ai2Brain.underAttackTimer - dt);
  }

  // Peace Treaty Countdown
  if (state.treatyRemaining > 0) {
    state.treatyRemaining = Math.max(0, state.treatyRemaining - dt);
    const warnThreshold = state.config.treatySeconds <= 180 ? 30 : 300;
    if (!state.treatyWarned5Min && state.treatyRemaining > 0 && state.treatyRemaining <= warnThreshold) {
      state.treatyWarned5Min = true;
      const msg =
        warnThreshold === 30
          ? 'Atención: ¡El Tratado termina en 30 seg!'
          : 'Atención: ¡Quedan 5 min de Tratado de Paz!';
      addNotification(state, msg, '#F59E0B', 7);
      sfx.treatyWarning();
    }
    if (state.treatyRemaining === 0 && !state.treatyEndedNotified) {
      state.treatyEndedNotified = true;
      addNotification(state, '¡El Tratado de Paz ha terminado! ¡A las armas!', '#EF4444', 7);
      sfx.alert();
    }
  }

  fogTimer += dt;
  if (fogTimer >= 0.25) {
    fogTimer = 0;
    updateFogOfWar(state);
  }

  // Wildlife wandering + sheep claiming
  for (const r of state.resources) {
    if (r.amount <= 0) continue;
    if (r.type === 'sheep' || r.type === 'deer') {
      r.wanderTimer -= dt;
      if (r.wanderTimer <= 0) {
        r.wanderTimer = 3.5 + Math.random() * 4;
        const angle = Math.random() * Math.PI * 2;
        const nx = r.x + Math.cos(angle) * 0.9;
        const ny = r.y + Math.sin(angle) * 0.9;
        const ntx = Math.floor(nx);
        const nty = Math.floor(ny);
        if (isTileWalkable(state, ntx, nty, false, r.owner === 'gaia' ? 'gaia' : r.owner)) {
          r.vx = (nx - r.x) * 0.6;
          r.vy = (ny - r.y) * 0.6;
        }
      }
      r.x += r.vx * dt;
      r.y += r.vy * dt;
      r.vx *= 0.92;
      r.vy *= 0.92;
      r.tx = Math.floor(r.x);
      r.ty = Math.floor(r.y);

      if (r.type === 'sheep' && r.owner === 'gaia') {
        for (const u of state.units) {
          if (u.hp > 0 && u.owner !== 'gaia' && Math.hypot(u.x - r.x, u.y - r.y) < 3.0) {
            r.owner = u.owner;
            if (u.owner === 'player') {
              addFloatingText(state, r.x, r.y, '+Oveja', '#60A5FA');
            }
            break;
          }
        }
      }
    }
  }

  // Buildings update
  for (const b of state.buildings) {
    if (b.hp <= 0 || b.owner === 'gaia') continue;
    const p = getPlayerState(state, b.owner);

    if (b.built && b.hp < b.maxHp * 0.55 && Math.random() < dt * 2.5) {
      spawnParticle(
        state,
        'smoke',
        b.tx + b.size * (0.2 + Math.random() * 0.6),
        b.ty + b.size * (0.2 + Math.random() * 0.6),
        b.hp < b.maxHp * 0.3 ? '#F97316' : '#64748B',
        0.9
      );
    }

    if (b.built && b.queue.length > 0) {
      const item = b.queue[0];
      if (item.kind === 'unit') {
        if (p.popUsed < p.popCap) {
          item.progress += dt;
          if (item.progress >= item.totalTime) {
            b.queue.shift();
            spawnTrainedUnit(state, b, item.id as UnitType);
            recomputePopulation(state);
          }
        }
      } else {
        item.progress += dt;
        if (item.progress >= item.totalTime) {
          b.queue.shift();
          const tId = item.id as TechId;
          if (!p.techs.includes(tId)) {
            p.techs.push(tId);
            if (tId === 'age_1') p.age = 1;
            else if (tId === 'age_2') p.age = 2;
            else if (tId === 'age_3') p.age = 3;

            if (tId === 'loom') {
              for (const u of state.units) {
                if (u.owner === b.owner && u.type === 'villager') {
                  u.maxHp += 15;
                  u.hp += 15;
                }
              }
            }
            if (tId === 'horse_collar') {
              for (const fb of state.buildings) {
                if (fb.owner === b.owner && fb.type === 'farm') fb.farmFood += 100;
              }
            }

            if (b.owner === 'player') {
              if (tId === 'age_1' || tId === 'age_2' || tId === 'age_3') {
                addNotification(state, `¡Has avanzado a ${AGE_NAMES[p.age]}!`, '#FBBF24', 5);
                sfx.ageUp();
              } else {
                addNotification(state, `Tecnología completada: ${TECH_DATA[tId].name}`, '#34D399', 4);
                sfx.buildComplete();
              }
            } else if (tId === 'age_1' || tId === 'age_2' || tId === 'age_3') {
              addNotification(state, `${CIVILIZATIONS[p.civ].name} alcanzó ${AGE_NAMES[p.age]}`, '#F87171', 4.5);
            }
            p.score += 100;
          }
        }
      }
    }

    const bStats = BUILDING_DATA[b.type];
    if (b.built && bStats.attack && bStats.range && state.treatyRemaining <= 0) {
      b.attackCooldown = Math.max(0, b.attackCooldown - dt);
      if (b.attackCooldown <= 0) {
        const cx = b.tx + b.size / 2;
        const cy = b.ty + b.size / 2;
        const extraRange = p.techs.includes('fletching') ? 0.5 : 0;
        const extraAtk = p.techs.includes('fletching') ? 1 : 0;
        const maxRange = bStats.range + extraRange;

        let nearestEnemy: Unit | null = null;
        let bestDist = maxRange;
        for (const u of state.units) {
          if (u.hp <= 0 || u.owner === b.owner || u.owner === 'gaia') continue;
          const d = Math.hypot(u.x - cx, u.y - cy);
          if (d <= bestDist) {
            bestDist = d;
            nearestEnemy = u;
          }
        }

        if (nearestEnemy) {
          b.attackCooldown = bStats.reloadTime || 1.6;
          state.projectiles.push({
            id: state.nextId++,
            owner: b.owner,
            kind: 'arrow',
            x: cx,
            y: cy,
            startX: cx,
            startY: cy,
            targetX: nearestEnemy.x,
            targetY: nearestEnemy.y,
            targetUnitId: nearestEnemy.id,
            targetBuildingId: null,
            progress: 0,
            speed: 9.5,
            damage: bStats.attack + extraAtk,
            pierce: true,
            splashRadius: 0,
            bonusBuilding: 0,
          });
        }
      }
    }
  }

  // Units update
  for (const u of state.units) {
    if (u.hp <= 0 || u.owner === 'gaia') continue;
    const p = getPlayerState(state, u.owner);
    const mods = CIVILIZATIONS[p.civ].modifiers;
    const stats = getEffectiveUnitStats(u.type, p.civ, p.age, p.techs);
    const isNaval = !!stats.isNaval;

    u.attackCooldown = Math.max(0, u.attackCooldown - dt);
    u.chargeCooldown = Math.max(0, u.chargeCooldown - dt);
    u.repathTimer = Math.max(0, u.repathTimer - dt);

    if ((u.task === 'idle' || u.task === 'attack_move') && u.type !== 'villager' && u.type !== 'fishing_ship' && state.treatyRemaining <= 0) {
      const scanRange = u.stance === 'stand' ? stats.range : u.stance === 'defensive' ? Math.max(stats.range, 4.5) : Math.max(stats.range, 6.5);
      let targetEnemy: Unit | null = null;
      let bestDist = scanRange;
      for (const other of state.units) {
        if (other.hp <= 0 || other.owner === u.owner || other.owner === 'gaia') continue;
        const d = Math.hypot(other.x - u.x, other.y - u.y);
        if (d < bestDist) {
          bestDist = d;
          targetEnemy = other;
        }
      }
      if (targetEnemy) {
        u.task = 'attack_unit';
        u.targetUnitId = targetEnemy.id;
      } else if (u.task === 'attack_move' || u.stance === 'aggressive') {
        let targetB: Building | null = null;
        let bestBDist = u.task === 'attack_move' ? 6.5 : 4.5;
        for (const b of state.buildings) {
          if (b.hp <= 0 || b.owner === u.owner || b.owner === 'gaia') continue;
          const d = Math.hypot(b.tx + b.size / 2 - u.x, b.ty + b.size / 2 - u.y);
          if (d < bestBDist) {
            bestBDist = d;
            targetB = b;
          }
        }
        if (targetB) {
          u.task = 'attack_building';
          u.targetBuildingId = targetB.id;
        }
      }
    }

    if (u.task === 'attack_unit') {
      if (state.treatyRemaining > 0) {
        u.task = 'idle';
        u.path = [];
        continue;
      }
      const target = state.units.find((t) => t.id === u.targetUnitId && t.hp > 0);
      if (!target) {
        u.task = 'idle';
        u.targetUnitId = null;
        u.path = [];
        continue;
      }
      const dist = Math.hypot(target.x - u.x, target.y - u.y);
      u.facing = target.x - target.y >= u.x - u.y ? 1 : -1;

      if (dist <= stats.range + 0.25 && (!stats.minRange || dist >= stats.minRange)) {
        u.path = [];
        u.animTime += dt * 4;
        if (u.attackCooldown <= 0) {
          u.attackCooldown = stats.reloadTime;
          let atkDmg = stats.attack;
          if (u.type === 'coustillier' && u.chargeCooldown <= 0) {
            atkDmg += 16;
            u.chargeCooldown = 14;
            addFloatingText(state, target.x, target.y, '¡CARGA!', '#FDE047');
          }

          if (stats.projectile) {
            state.projectiles.push({
              id: state.nextId++,
              owner: u.owner,
              kind: stats.projectile,
              x: u.x,
              y: u.y,
              startX: u.x,
              startY: u.y,
              targetX: target.x,
              targetY: target.y,
              targetUnitId: target.id,
              targetBuildingId: null,
              progress: 0,
              speed: stats.projectile === 'bullet' ? 13 : stats.projectile === 'stone' ? 6.5 : 9,
              damage: atkDmg,
              pierce: u.type !== 'throwing_axeman',
              splashRadius: stats.splashRadius || 0,
              bonusBuilding: stats.bonusVsBuilding || 0,
            });
            if (u.owner === 'player') {
              if (stats.projectile === 'bullet') sfx.gunpowder();
              else sfx.arrow();
            }
          } else {
            applyDamageToUnit(state, u.owner, u.type, target, atkDmg, false);
            if (u.owner === 'player') sfx.sword();
          }
        }
        continue;
      } else if (u.stance !== 'stand') {
        if (u.repathTimer <= 0 || u.path.length === 0) {
          u.repathTimer = 0.65;
          u.path = findPathAStar(state, u.x, u.y, Math.floor(target.x), Math.floor(target.y), isNaval, u.owner, 260);
          u.pathIndex = 0;
        }
      }
    } else if (u.task === 'attack_building') {
      if (state.treatyRemaining > 0) {
        u.task = 'idle';
        u.path = [];
        continue;
      }
      const target = state.buildings.find((b) => b.id === u.targetBuildingId && b.hp > 0);
      if (!target) {
        u.task = 'idle';
        u.targetBuildingId = null;
        u.path = [];
        continue;
      }
      const cx = target.tx + target.size / 2;
      const cy = target.ty + target.size / 2;
      const edgeDist = Math.max(
        0,
        Math.hypot(
          Math.max(target.tx - u.x, 0, u.x - (target.tx + target.size)),
          Math.max(target.ty - u.y, 0, u.y - (target.ty + target.size))
        )
      );
      u.facing = cx - cy >= u.x - u.y ? 1 : -1;

      if (edgeDist <= stats.range + 0.35) {
        u.path = [];
        u.animTime += dt * 4;
        if (u.attackCooldown <= 0) {
          u.attackCooldown = stats.reloadTime;
          if (stats.projectile) {
            state.projectiles.push({
              id: state.nextId++,
              owner: u.owner,
              kind: stats.projectile,
              x: u.x,
              y: u.y,
              startX: u.x,
              startY: u.y,
              targetX: cx,
              targetY: cy,
              targetUnitId: null,
              targetBuildingId: target.id,
              progress: 0,
              speed: stats.projectile === 'bullet' ? 13 : stats.projectile === 'stone' ? 6.5 : 9,
              damage: stats.attack,
              pierce: u.type !== 'throwing_axeman',
              splashRadius: stats.splashRadius || 0,
              bonusBuilding: stats.bonusVsBuilding || 0,
            });
            if (u.owner === 'player') {
              if (stats.projectile === 'bullet') sfx.gunpowder();
              else sfx.arrow();
            }
          } else {
            applyDamageToBuilding(state, u.owner, u.type, target, stats.attack, false);
            if (u.owner === 'player') sfx.sword();
          }
        }
        continue;
      } else if (u.path.length === 0 && u.repathTimer <= 0) {
        u.repathTimer = 0.8;
        const adj = findAdjacentTileToRect(state, u.x, u.y, target.tx, target.ty, target.size, isNaval, u.owner);
        if (adj) {
          u.path = findPathAStar(state, u.x, u.y, adj.tx, adj.ty, isNaval, u.owner, 260);
          u.pathIndex = 0;
        }
      }
    } else if (u.task === 'build' || u.task === 'repair') {
      const target = state.buildings.find((b) => b.id === u.targetBuildingId && b.hp > 0);
      if (!target || (u.task === 'build' && target.built) || (u.task === 'repair' && target.hp >= target.maxHp)) {
        if (target && target.type === 'farm' && target.built) {
          u.task = 'gather';
        } else {
          u.task = 'idle';
          u.targetBuildingId = null;
        }
        u.path = [];
        continue;
      }
      const edgeDist = Math.hypot(
        Math.max(target.tx - u.x, 0, u.x - (target.tx + target.size)),
        Math.max(target.ty - u.y, 0, u.y - (target.ty + target.size))
      );
      if (edgeDist <= 1.25) {
        u.path = [];
        u.animTime += dt * 6;
        const bStats = BUILDING_DATA[target.type];
        const rate = (1 / bStats.buildTime) * mods.buildSpeedMult;
        if (u.task === 'build') {
          target.buildProgress = Math.min(1, target.buildProgress + rate * dt);
          target.hp = Math.min(target.maxHp, target.hp + target.maxHp * rate * dt);
          if (target.buildProgress >= 1) {
            target.built = true;
            target.hp = Math.round(target.hp);
            p.buildingsBuilt++;
            p.score += 35;
            recomputePopulation(state);
            if (u.owner === 'player') sfx.buildComplete();
            if (target.type === 'farm') {
              u.task = 'gather';
            } else {
              u.task = 'idle';
              u.targetBuildingId = null;
            }
          }
        } else {
          target.hp = Math.min(target.maxHp, target.hp + 18 * dt);
        }
        continue;
      } else if (u.path.length === 0 && u.repathTimer <= 0) {
        u.repathTimer = 0.7;
        orderUnitToBuild(state, u, target);
      }
    } else if (u.task === 'gather') {
      const maxCarry = 10 + mods.villagerCarryBonus;

      if (u.targetBuildingId) {
        const farm = state.buildings.find((b) => b.id === u.targetBuildingId && b.type === 'farm' && b.hp > 0);
        if (!farm || farm.farmFood <= 0) {
          u.task = 'idle';
          u.targetBuildingId = null;
          continue;
        }
        const d = Math.hypot(farm.tx + 0.5 - u.x, farm.ty + 0.5 - u.y);
        if (d <= 0.9) {
          u.path = [];
          u.animTime += dt * 5;
          const rate = 0.65 * (mods.freeFarmUpgrade || p.techs.includes('horse_collar') ? 1.15 : 1);
          u.gatherTimer += dt * rate;
          if (u.gatherTimer >= 1) {
            u.gatherTimer -= 1;
            const take = Math.min(1, farm.farmFood);
            farm.farmFood -= take;
            u.carryType = 'food';
            u.carryAmount += take;
            if (u.carryAmount >= maxCarry || farm.farmFood <= 0) {
              u.task = 'return_resource';
            }
          }
          continue;
        }
      } else if (u.targetResourceId) {
        const node = state.resources.find((r) => r.id === u.targetResourceId && r.amount > 0);
        if (!node) {
          if (u.carryAmount > 0 && u.carryType) {
            u.task = 'return_resource';
            u.targetResourceId = null;
          } else {
            u.task = 'idle';
            u.targetResourceId = null;
          }
          continue;
        }

        const d = Math.hypot(node.x - u.x, node.y - u.y);
        if (d <= 1.35) {
          u.path = [];
          u.facing = node.x - node.y >= u.x - u.y ? 1 : -1;
          u.animTime += dt * 6;

          let speedMult = 1;
          if (node.type === 'tree') {
            speedMult *= mods.huntWoodGatherMult;
            if (p.techs.includes('double_bit_axe')) speedMult *= 1.2;
          } else if (node.type === 'berry') {
            speedMult *= mods.berrySpeedMult;
          } else if (node.type === 'deer' || node.type === 'sheep') {
            speedMult *= mods.huntWoodGatherMult * 1.25;
          } else if (node.type === 'gold') {
            speedMult *= mods.goldGatherMult;
            if (p.techs.includes('gold_mining')) speedMult *= 1.2;
          } else if (node.type === 'stone') {
            if (p.techs.includes('stone_mining')) speedMult *= 1.2;
          } else if (node.type === 'fish') {
            speedMult *= mods.fishingShipWorkMult * 1.3;
          }

          if ((u.owner === 'ai' || u.owner === 'ai2') && !state.config.isMultiplayer) {
            if (state.config.difficulty === 'extreme') speedMult *= 1.25;
            else if (state.config.difficulty === 'easy') speedMult *= 0.85;
          }

          const resKey: keyof Resources =
            node.type === 'tree'
              ? 'wood'
              : node.type === 'gold'
                ? 'gold'
                : node.type === 'stone'
                  ? 'stone'
                  : 'food';

          if (u.carryType && u.carryType !== resKey) {
            u.carryAmount = 0;
          }
          u.carryType = resKey;

          u.gatherTimer += dt * 0.85 * speedMult;
          if (u.gatherTimer >= 1) {
            u.gatherTimer -= 1;
            const consume = 1 / mods.resourceLongevityMult;
            node.amount = Math.max(0, node.amount - consume);
            u.carryAmount += 1;

            if (u.owner === 'player') {
              if (node.type === 'tree') sfx.chop();
              else if (node.type === 'gold' || node.type === 'stone') sfx.mine();
            }

            if (node.amount <= 0) {
              const next = findNextSimilarResource(state, u, node.type, node.x, node.y);
              if (next) {
                u.targetResourceId = next.id;
              }
            }

            if (u.carryAmount >= maxCarry || node.amount <= 0) {
              u.task = 'return_resource';
              u.path = [];
            }
          }
          continue;
        } else if (u.path.length === 0 && u.repathTimer <= 0) {
          u.repathTimer = 0.7;
          const adj =
            node.type === 'sheep' || node.type === 'deer'
              ? findNearestWalkableTile(state, Math.floor(node.x), Math.floor(node.y), isNaval, u.owner, 3)
              : findAdjacentTileToRect(state, u.x, u.y, node.tx, node.ty, 1, isNaval, u.owner);
          if (adj) {
            u.path = findPathAStar(state, u.x, u.y, adj.tx, adj.ty, isNaval, u.owner, 260);
            u.pathIndex = 0;
          }
        }
      }
    } else if (u.task === 'return_resource') {
      const dropoff = getDropoffBuilding(state, u);
      if (!dropoff) {
        u.task = 'idle';
        continue;
      }
      const edgeDist = Math.hypot(
        Math.max(dropoff.tx - u.x, 0, u.x - (dropoff.tx + dropoff.size)),
        Math.max(dropoff.ty - u.y, 0, u.y - (dropoff.ty + dropoff.size))
      );
      if (edgeDist <= 1.25) {
        if (u.carryType && u.carryAmount > 0) {
          const amt = Math.round(u.carryAmount);
          p.resources[u.carryType] += amt;
          p.resourcesGathered += amt;
          p.score += amt;
          if (u.owner === 'player') {
            const colorMap: Record<keyof Resources, string> = {
              wood: '#4ADE80',
              food: '#FB7185',
              gold: '#FACC15',
              stone: '#CBD5E1',
            };
            addFloatingText(state, u.x, u.y, `+${amt}`, colorMap[u.carryType]);
          }
          u.carryAmount = 0;
        }
        u.path = [];
        if (u.targetResourceId) {
          const node = state.resources.find((r) => r.id === u.targetResourceId && r.amount > 0);
          if (node) {
            issueGatherCommand(state, [u], node);
          } else {
            u.task = 'idle';
            u.targetResourceId = null;
          }
        } else if (u.targetBuildingId) {
          const farm = state.buildings.find((b) => b.id === u.targetBuildingId && b.type === 'farm' && b.farmFood > 0);
          if (farm) {
            u.task = 'gather';
          } else {
            u.task = 'idle';
            u.targetBuildingId = null;
          }
        } else {
          u.task = 'idle';
        }
        continue;
      } else if (u.path.length === 0 && u.repathTimer <= 0) {
        u.repathTimer = 0.65;
        const adj = findAdjacentTileToRect(state, u.x, u.y, dropoff.tx, dropoff.ty, dropoff.size, isNaval, u.owner);
        if (adj) {
          u.path = findPathAStar(state, u.x, u.y, adj.tx, adj.ty, isNaval, u.owner, 260);
          u.pathIndex = 0;
        }
      }
    }

    if (u.path.length > 0 && u.pathIndex < u.path.length) {
      const wp = u.path[u.pathIndex];
      const wx = wp.tx + 0.5;
      const wy = wp.ty + 0.5;
      const dx = wx - u.x;
      const dy = wy - u.y;
      const dist = Math.hypot(dx, dy);

      if (dist < 0.22) {
        u.pathIndex++;
        if (u.pathIndex >= u.path.length) {
          u.path = [];
          if (u.task === 'move' || u.task === 'attack_move') {
            u.task = 'idle';
          }
        }
      } else {
        const step = stats.speed * dt;
        const nx = u.x + (dx / dist) * Math.min(step, dist);
        const ny = u.y + (dy / dist) * Math.min(step, dist);

        if (!isTreatyBlockedTile(state, u.owner, Math.floor(nx), Math.floor(ny))) {
          u.x = nx;
          u.y = ny;
          u.animTime += dt * stats.speed * 3.5;
          u.facing = dx - dy >= 0 ? 1 : -1;
        } else {
          u.path = [];
          u.task = 'idle';
        }
      }
    }

    for (const other of state.units) {
      if (other.id <= u.id || other.hp <= 0) continue;
      const dx = u.x - other.x;
      const dy = u.y - other.y;
      const d = Math.hypot(dx, dy);
      if (d > 0.001 && d < 0.42) {
        const push = (0.42 - d) * 0.35 * dt * 8;
        const px = (dx / d) * push;
        const py = (dy / d) * push;
        const ntx1 = Math.floor(u.x + px);
        const nty1 = Math.floor(u.y + py);
        const t1 = getTile(state, ntx1, nty1);
        if (t1 && (isNaval ? isShipPassableTerrain(t1.terrain) : t1.terrain !== 'water' && t1.terrain !== 'rock')) {
          if (!isTreatyBlockedTile(state, u.owner, ntx1, nty1)) {
            u.x += px;
            u.y += py;
          }
        }
      }
    }
  }

  // Projectiles
  for (let i = state.projectiles.length - 1; i >= 0; i--) {
    const pr = state.projectiles[i];
    if (pr.targetUnitId) {
      const tu = state.units.find((u) => u.id === pr.targetUnitId && u.hp > 0);
      if (tu) {
        pr.targetX = tu.x;
        pr.targetY = tu.y;
      }
    }
    const totalDist = Math.max(0.2, Math.hypot(pr.targetX - pr.startX, pr.targetY - pr.startY));
    pr.progress += (pr.speed * dt) / totalDist;
    pr.x = pr.startX + (pr.targetX - pr.startX) * Math.min(1, pr.progress);
    pr.y = pr.startY + (pr.targetY - pr.startY) * Math.min(1, pr.progress);

    if (pr.progress >= 1) {
      if (pr.splashRadius > 0) {
        for (const u of state.units) {
          if (u.hp <= 0 || u.owner === pr.owner || u.owner === 'gaia') continue;
          const d = Math.hypot(u.x - pr.targetX, u.y - pr.targetY);
          if (d <= pr.splashRadius) {
            applyDamageToUnit(state, pr.owner, 'tower', u, Math.round(pr.damage * (1 - d * 0.3)), pr.pierce);
          }
        }
        for (const b of state.buildings) {
          if (b.hp <= 0 || b.owner === pr.owner || b.owner === 'gaia') continue;
          const d = Math.hypot(b.tx + b.size / 2 - pr.targetX, b.ty + b.size / 2 - pr.targetY);
          if (d <= pr.splashRadius + b.size * 0.5) {
            applyDamageToBuilding(state, pr.owner, 'tower', b, pr.damage + pr.bonusBuilding, pr.pierce);
          }
        }
        spawnParticle(state, 'smoke', pr.targetX, pr.targetY, '#F59E0B', 0.6);
      } else if (pr.targetUnitId) {
        const tu = state.units.find((u) => u.id === pr.targetUnitId && u.hp > 0);
        if (tu) applyDamageToUnit(state, pr.owner, 'tower', tu, pr.damage, pr.pierce);
      } else if (pr.targetBuildingId) {
        const tb = state.buildings.find((b) => b.id === pr.targetBuildingId && b.hp > 0);
        if (tb) applyDamageToBuilding(state, pr.owner, 'tower', tb, pr.damage + pr.bonusBuilding, pr.pierce);
      }
      state.projectiles.splice(i, 1);
    }
  }

  for (let i = state.particles.length - 1; i >= 0; i--) {
    const pt = state.particles[i];
    pt.life -= dt;
    pt.x += pt.vx * dt;
    pt.y += pt.vy * dt;
    pt.z += pt.vz * dt;
    if (pt.life <= 0) state.particles.splice(i, 1);
  }
  for (let i = state.floatingTexts.length - 1; i >= 0; i--) {
    const ft = state.floatingTexts[i];
    ft.life -= dt;
    ft.y -= dt * 0.45;
    if (ft.life <= 0) state.floatingTexts.splice(i, 1);
  }

  const beforeCount = state.units.length + state.buildings.length;
  state.units = state.units.filter((u) => u.hp > 0);
  state.buildings = state.buildings.filter((b) => b.hp > 0);
  state.resources = state.resources.filter((r) => r.amount > 0);
  if (state.units.length + state.buildings.length !== beforeCount) {
    recomputePopulation(state);
  }

  // Victory / Defeat Check (skip in 0-rival Sandbox Mode!)
  if (state.config.rivalCount === 0 && !state.config.isMultiplayer) return;

  const isAlive = (owner: FactionOwner) => {
    const hasVital =
      state.buildings.some((b) => b.owner === owner && (b.type === 'town_center' || b.type === 'castle')) ||
      state.units.some((u) => u.owner === owner && u.type === 'villager');
    const hasMilitary = state.units.some((u) => u.owner === owner && u.type !== 'villager');
    return hasVital || hasMilitary;
  };

  const pAlive = isAlive('player');
  const aiAlive = state.ai ? isAlive('ai') : false;
  const ai2Alive = state.ai2 ? isAlive('ai2') : false;

  if (!pAlive) {
    state.winner = aiAlive ? 'ai' : 'ai2';
    state.winReason = 'Tu Centro Urbano y fuerzas han caído.';
    sfx.defeat();
  } else if (!aiAlive && !ai2Alive) {
    state.winner = 'player';
    state.winReason =
      state.config.rivalCount === 2
        ? 'Has vencido a ambos imperios rivales.'
        : 'Has derrotado por completo al imperio enemigo.';
    sfx.victory();
  }
}

export function serializeGameState(state: GameState): string {
  return JSON.stringify(state);
}

export function deserializeGameState(json: string): GameState | null {
  try {
    const parsed = JSON.parse(json) as GameState;
    if (!parsed || !parsed.tiles || !parsed.player || !parsed.config) {
      return null;
    }
    return parsed;
  } catch {
    return null;
  }
}
