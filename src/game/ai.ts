import { CIVILIZATIONS } from './civs';
import {
  BUILDING_DATA,
  getAdjustedBuildingCost,
  getAdjustedTechCost,
  getTechMinAge,
} from './data';
import {
  canAfford,
  canPlaceBuilding,
  getPlayerState,
  issueAttackBuildingCommand,
  issueAttackUnitCommand,
  issueGatherCommand,
  issueMoveCommand,
  placeBuildingOrder,
  queueProduction,
} from './engine';
import { getTile } from './mapGen';
import { findPathAStar, isTreatyBlockedTile } from './pathfinding';
import { AIBrainState, BuildingType, FactionOwner, GameState, ResourceNode, TechId, Unit, UnitType } from './types';

function findNearestResourceForAI(
  state: GameState,
  owner: FactionOwner,
  x: number,
  y: number,
  types: ResourceNode['type'][]
): ResourceNode | null {
  let best: ResourceNode | null = null;
  let bestDist = Infinity;
  for (const r of state.resources) {
    if (r.amount <= 0 || !types.includes(r.type)) continue;
    if (isTreatyBlockedTile(state, owner, r.tx, r.ty)) continue;
    if (r.type === 'sheep' && r.owner !== 'gaia' && r.owner !== owner) continue;
    const d = Math.hypot(r.x - x, r.y - y);
    if (d < bestDist) {
      bestDist = d;
      best = r;
    }
  }
  return best;
}

function findBuildSpotNear(
  state: GameState,
  owner: FactionOwner,
  type: BuildingType,
  cx: number,
  cy: number,
  minR = 3,
  maxR = 11
): { tx: number; ty: number } | null {
  const isCoastal = !!BUILDING_DATA[type].isCoastal;
  const searchMax = isCoastal ? 22 : maxR;
  let best: { tx: number; ty: number } | null = null;
  let bestScore = Infinity;

  for (let r = minR; r <= searchMax; r++) {
    for (let dy = -r; dy <= r; dy++) {
      for (let dx = -r; dx <= r; dx++) {
        if (Math.abs(dx) !== r && Math.abs(dy) !== r) continue;
        const tx = Math.round(cx + dx);
        const ty = Math.round(cy + dy);
        if (canPlaceBuilding(state, owner, type, tx, ty)) {
          const score = Math.hypot(dx, dy) + Math.random() * 0.5;
          if (score < bestScore) {
            bestScore = score;
            best = { tx, ty };
          }
        }
      }
    }
    if (best) return best;
  }
  return null;
}

function hasWaterNearby(state: GameState, owner: FactionOwner, cx: number, cy: number): boolean {
  for (let ty = Math.max(1, cy - 18); ty < Math.min(state.mapSize - 1, cy + 18); ty++) {
    for (let tx = Math.max(1, cx - 18); tx < Math.min(state.mapSize - 1, cx + 18); tx++) {
      if (isTreatyBlockedTile(state, owner, tx, ty)) continue;
      const t = getTile(state, tx, ty);
      if (t && t.terrain === 'water') return true;
    }
  }
  return false;
}

function updateSingleAIBrain(state: GameState, brain: AIBrainState, dt: number): void {
  const owner = brain.owner;
  brain.decisionTimer -= dt;
  brain.attackTimer = Math.max(0, brain.attackTimer - dt);
  if (brain.decisionTimer > 0) return;

  const diff = state.config.difficulty;
  brain.decisionTimer = diff === 'easy' ? 3.2 : diff === 'normal' ? 1.8 : diff === 'hard' ? 1.15 : 0.75;

  const ai = getPlayerState(state, owner);
  const aiBuildings = state.buildings.filter((b) => b.owner === owner && b.hp > 0);
  const aiUnits = state.units.filter((u) => u.owner === owner && u.hp > 0);
  if (aiBuildings.length === 0 && aiUnits.length === 0) return;

  const villagers = aiUnits.filter((u) => u.type === 'villager');
  const military = aiUnits.filter(
    (u) => u.type !== 'villager' && u.type !== 'fishing_ship' && u.type !== 'galley' && u.type !== 'caravel'
  );
  const warships = aiUnits.filter((u) => u.type === 'galley' || u.type === 'caravel');

  const tc = aiBuildings.find((b) => b.type === 'town_center');
  const baseX = tc ? tc.tx + 1 : owner === 'ai' ? 10 : 24;
  const baseY = tc ? tc.ty + 1 : owner === 'ai' ? 10 : 10;

  if (brain.underAttackTimer > 0) {
    brain.phase = 'defend';
  } else if (ai.age === 0) {
    brain.phase = 'dark_boom';
  } else if (ai.age === 1) {
    brain.phase = 'feudal_develop';
  } else if (ai.age === 2) {
    brain.phase = 'castle_army';
  } else {
    brain.phase = 'imperial_push';
  }

  // Base Defense
  const enemyAttackers = state.units.filter(
    (u) => u.owner !== owner && u.owner !== 'gaia' && u.hp > 0 && Math.hypot(u.x - baseX, u.y - baseY) < 13
  );
  if (enemyAttackers.length > 0 && state.treatyRemaining <= 0) {
    brain.underAttackTimer = 8;
    const targetAttacker = enemyAttackers[0];
    for (const v of villagers) {
      if (Math.hypot(v.x - targetAttacker.x, v.y - targetAttacker.y) < 5.5 && tc) {
        issueMoveCommand(state, [v], tc.tx + 1, tc.ty + 1, false);
      }
    }
    const defenders = military.filter((m) => m.task === 'idle' || m.task === 'move' || m.task === 'attack_move');
    if (defenders.length > 0) {
      issueAttackUnitCommand(state, defenders, targetAttacker, owner);
    }
  }

  // Train Villagers
  if (tc && tc.built && tc.queue.length < 2 && villagers.length < brain.desiredVillagers) {
    if (ai.popUsed < ai.popCap) {
      queueProduction(state, tc.id, 'unit', 'villager');
    }
  }

  // Age Up
  if (tc && tc.built && tc.queue.length === 0) {
    const nextAgeTech: TechId | null = ai.age === 0 ? 'age_1' : ai.age === 1 ? 'age_2' : ai.age === 2 ? 'age_3' : null;
    if (nextAgeTech) {
      const minVills = ai.age === 0 ? 6 : ai.age === 1 ? 9 : 12;
      if (villagers.length >= Math.min(minVills, brain.desiredVillagers)) {
        const cost = getAdjustedTechCost(nextAgeTech, ai.civ);
        if (canAfford(ai.resources, cost)) {
          queueProduction(state, tc.id, 'tech', nextAgeTech);
        }
      }
    }
  }

  // Eco & Blacksmith Techs
  if (diff !== 'easy') {
    for (const b of aiBuildings) {
      if (!b.built || b.queue.length > 0) continue;
      if (b.type === 'town_center') {
        const ecoTechs: TechId[] = ['double_bit_axe', 'horse_collar', 'gold_mining', 'loom'];
        for (const tid of ecoTechs) {
          if (!ai.techs.includes(tid) && ai.age >= getTechMinAge(tid, ai.civ)) {
            if (queueProduction(state, b.id, 'tech', tid)) break;
          }
        }
      } else if (b.type === 'blacksmith') {
        const milTechs: TechId[] = ['forging', 'scale_mail', 'fletching', 'padded_armor'];
        for (const tid of milTechs) {
          if (!ai.techs.includes(tid) && ai.age >= getTechMinAge(tid, ai.civ)) {
            if (queueProduction(state, b.id, 'tech', tid)) break;
          }
        }
      }
    }
  }

  // Physical Base Building
  const unfinished = aiBuildings.find((b) => !b.built);
  const idleVillagers = villagers.filter((v) => v.task === 'idle');

  if (unfinished && idleVillagers.length > 0) {
    const v = idleVillagers[0];
    const adj = findPathAStar(state, v.x, v.y, unfinished.tx, unfinished.ty, false, owner, 150);
    if (adj.length > 0 || Math.hypot(v.x - unfinished.tx, v.y - unfinished.ty) < 2) {
      v.task = 'build';
      v.targetBuildingId = unfinished.id;
    }
  }

  const pickBuilder = (): Unit | null => idleVillagers[0] || villagers.find((v) => v.task === 'gather') || null;
  const countBuilding = (t: BuildingType) => aiBuildings.filter((b) => b.type === t).length;
  const builder = pickBuilder();

  if (builder && !unfinished) {
    if (ai.popCap - ai.popUsed <= 2 && ai.popCap < 75) {
      const spot = findBuildSpotNear(state, owner, 'house', baseX, baseY, 3, 9);
      if (spot && canAfford(ai.resources, getAdjustedBuildingCost('house', ai.civ))) {
        placeBuildingOrder(state, owner, 'house', spot.tx, spot.ty, [builder]);
      }
    } else if (countBuilding('barracks') === 0 && ai.resources.wood >= 140) {
      const spot = findBuildSpotNear(state, owner, 'barracks', baseX, baseY, 4, 10);
      if (spot) placeBuildingOrder(state, owner, 'barracks', spot.tx, spot.ty, [builder]);
    } else if (ai.age >= 1 && countBuilding('archery_range') === 0) {
      const spot = findBuildSpotNear(state, owner, 'archery_range', baseX, baseY, 4, 11);
      if (spot && canAfford(ai.resources, getAdjustedBuildingCost('archery_range', ai.civ))) {
        placeBuildingOrder(state, owner, 'archery_range', spot.tx, spot.ty, [builder]);
      }
    } else if (ai.age >= 1 && countBuilding('stable') === 0) {
      const spot = findBuildSpotNear(state, owner, 'stable', baseX, baseY, 4, 11);
      if (spot && canAfford(ai.resources, getAdjustedBuildingCost('stable', ai.civ))) {
        placeBuildingOrder(state, owner, 'stable', spot.tx, spot.ty, [builder]);
      }
    } else if (ai.age >= 1 && countBuilding('blacksmith') === 0 && diff !== 'easy') {
      const spot = findBuildSpotNear(state, owner, 'blacksmith', baseX, baseY, 3, 9);
      if (spot && canAfford(ai.resources, getAdjustedBuildingCost('blacksmith', ai.civ))) {
        placeBuildingOrder(state, owner, 'blacksmith', spot.tx, spot.ty, [builder]);
      }
    } else if (
      countBuilding('dock') === 0 &&
      hasWaterNearby(state, owner, baseX, baseY) &&
      canAfford(ai.resources, getAdjustedBuildingCost('dock', ai.civ))
    ) {
      const spot = findBuildSpotNear(state, owner, 'dock', baseX, baseY, 3, 20);
      if (spot) placeBuildingOrder(state, owner, 'dock', spot.tx, spot.ty, [builder]);
    } else if (ai.age >= 2 && countBuilding('castle') === 0 && canAfford(ai.resources, getAdjustedBuildingCost('castle', ai.civ))) {
      const spot = findBuildSpotNear(state, owner, 'castle', baseX + 3, baseY + 3, 4, 11);
      if (spot) placeBuildingOrder(state, owner, 'castle', spot.tx, spot.ty, [builder]);
    } else if (ai.age >= 2 && countBuilding('siege_workshop') === 0 && diff !== 'easy') {
      const spot = findBuildSpotNear(state, owner, 'siege_workshop', baseX, baseY, 4, 11);
      if (spot && canAfford(ai.resources, getAdjustedBuildingCost('siege_workshop', ai.civ))) {
        placeBuildingOrder(state, owner, 'siege_workshop', spot.tx, spot.ty, [builder]);
      }
    } else if (
      ai.age >= 1 &&
      countBuilding('watch_tower') < (diff === 'hard' || diff === 'extreme' ? 3 : 1) &&
      canAfford(ai.resources, getAdjustedBuildingCost('watch_tower', ai.civ))
    ) {
      const spot = findBuildSpotNear(state, owner, 'watch_tower', baseX + 5, baseY + 5, 2, 7);
      if (spot) placeBuildingOrder(state, owner, 'watch_tower', spot.tx, spot.ty, [builder]);
    } else if (
      countBuilding('farm') < Math.max(2, Math.floor(villagers.length / 2)) &&
      ai.resources.food < 280 &&
      canAfford(ai.resources, getAdjustedBuildingCost('farm', ai.civ))
    ) {
      const spot = findBuildSpotNear(state, owner, 'farm', baseX, baseY, 2, 7);
      if (spot) placeBuildingOrder(state, owner, 'farm', spot.tx, spot.ty, [builder]);
    }
  }

  // Villager Resource Assignment
  const woodWorkers = villagers.filter((v) => {
    if (v.task !== 'gather') return false;
    const node = state.resources.find((r) => r.id === v.targetResourceId);
    return node?.type === 'tree';
  }).length;
  const foodWorkers = villagers.filter((v) => {
    if (v.task !== 'gather') return false;
    if (v.targetBuildingId) return true;
    const node = state.resources.find((r) => r.id === v.targetResourceId);
    return node && (node.type === 'berry' || node.type === 'sheep' || node.type === 'deer');
  }).length;
  const goldWorkers = villagers.filter((v) => {
    if (v.task !== 'gather') return false;
    const node = state.resources.find((r) => r.id === v.targetResourceId);
    return node?.type === 'gold';
  }).length;
  const stoneWorkers = villagers.filter((v) => {
    if (v.task !== 'gather') return false;
    const node = state.resources.find((r) => r.id === v.targetResourceId);
    return node?.type === 'stone';
  }).length;

  for (const v of idleVillagers) {
    if (foodWorkers < Math.max(2, Math.ceil(villagers.length * 0.4)) || ai.resources.food < 160) {
      const farm = aiBuildings.find(
        (b) =>
          b.type === 'farm' &&
          b.built &&
          b.farmFood > 0 &&
          !villagers.some((o) => o.id !== v.id && o.targetBuildingId === b.id)
      );
      if (farm) {
        v.task = 'gather';
        v.targetBuildingId = farm.id;
        continue;
      }
      const foodNode = findNearestResourceForAI(state, owner, v.x, v.y, ['sheep', 'berry', 'deer']);
      if (foodNode) {
        issueGatherCommand(state, [v], foodNode);
        continue;
      }
    }

    if (woodWorkers < Math.max(2, Math.ceil(villagers.length * 0.3)) || ai.resources.wood < 180) {
      const tree = findNearestResourceForAI(state, owner, v.x, v.y, ['tree']);
      if (tree) {
        issueGatherCommand(state, [v], tree);
        continue;
      }
    }

    if (ai.age >= 1 && (goldWorkers < 3 || ai.resources.gold < 200)) {
      const gold = findNearestResourceForAI(state, owner, v.x, v.y, ['gold']);
      if (gold) {
        issueGatherCommand(state, [v], gold);
        continue;
      }
    }

    if (ai.age >= 1 && stoneWorkers < 2 && ai.resources.stone < 480) {
      const stone = findNearestResourceForAI(state, owner, v.x, v.y, ['stone']);
      if (stone) {
        issueGatherCommand(state, [v], stone);
        continue;
      }
    }

    const anyNode = findNearestResourceForAI(state, owner, v.x, v.y, ['tree', 'berry', 'gold']);
    if (anyNode) issueGatherCommand(state, [v], anyNode);
  }

  // Train Military & Naval
  if (ai.popUsed < ai.popCap) {
    const uniqueUnit = CIVILIZATIONS[ai.civ].uniqueUnit;
    for (const b of aiBuildings) {
      if (!b.built || b.queue.length >= 2) continue;
      if (b.type === 'castle') {
        queueProduction(state, b.id, 'unit', uniqueUnit);
      } else if (b.type === 'barracks') {
        const uType: UnitType = ai.age >= 1 && Math.random() < 0.45 ? 'spearman' : 'militia';
        queueProduction(state, b.id, 'unit', uType);
      } else if (b.type === 'archery_range' && ai.age >= 1) {
        const uType: UnitType = Math.random() < 0.72 ? 'archer' : 'skirmisher';
        queueProduction(state, b.id, 'unit', uType);
      } else if (b.type === 'stable' && ai.age >= 1) {
        const uType: UnitType = ai.age >= 2 ? 'knight' : 'scout';
        queueProduction(state, b.id, 'unit', uType);
      } else if (b.type === 'siege_workshop' && ai.age >= 2 && military.length >= 5) {
        const uType: UnitType = Math.random() < 0.55 ? 'ram' : 'mangonel';
        queueProduction(state, b.id, 'unit', uType);
      } else if (b.type === 'dock') {
        const fishingCount = aiUnits.filter((u) => u.type === 'fishing_ship').length;
        if (fishingCount < 2) {
          queueProduction(state, b.id, 'unit', 'fishing_ship');
        } else if (ai.age >= 1 && warships.length < 3) {
          const shipType: UnitType = ai.civ === 'portuguese' && ai.age >= 2 ? 'caravel' : 'galley';
          queueProduction(state, b.id, 'unit', shipType);
        }
      }
    }
  }

  for (const fs of aiUnits.filter((u) => u.type === 'fishing_ship' && u.task === 'idle')) {
    const fish = findNearestResourceForAI(state, owner, fs.x, fs.y, ['fish']);
    if (fish) issueGatherCommand(state, [fs], fish);
  }

  // Rally & Attack Waves
  const idleMilitary = military.filter((m) => m.task === 'idle');
  if (idleMilitary.length > 0 && brain.underAttackTimer <= 0) {
    const rx = Math.min(state.mapSize - 4, baseX + 5);
    const ry = Math.min(state.mapSize - 4, baseY + 5);
    for (const m of idleMilitary) {
      if (Math.hypot(m.x - rx, m.y - ry) > 4.5 && !isTreatyBlockedTile(state, owner, rx, ry)) {
        issueMoveCommand(state, [m], rx, ry, false);
      }
    }
  }

  const minWaveSize = diff === 'easy' ? 5 : diff === 'normal' ? 7 : diff === 'hard' ? 10 : 12;

  if (state.treatyRemaining <= 0 && brain.underAttackTimer <= 0 && brain.attackTimer <= 0) {
    const readyArmy = military.filter((m) => m.task === 'idle' || m.task === 'move');
    if (readyArmy.length >= minWaveSize + Math.min(6, brain.waveNumber * 2)) {
      brain.waveNumber++;
      brain.attackTimer = diff === 'easy' ? 85 : diff === 'normal' ? 65 : 50;

      // Pick nearest enemy building (supports 3-way battles!)
      const enemyBuildings = state.buildings
        .filter((b) => b.owner !== owner && b.owner !== 'gaia' && b.hp > 0)
        .sort((a, b) => Math.hypot(a.tx - baseX, a.ty - baseY) - Math.hypot(b.tx - baseX, b.ty - baseY));

      if (enemyBuildings.length > 0) {
        const target =
          enemyBuildings.find((b) => b.type === 'town_center') || enemyBuildings[0];
        issueMoveCommand(state, readyArmy, target.tx + 1, target.ty + 1, true);
        if (warships.length > 0) {
          const enemyDock = enemyBuildings.find((b) => b.type === 'dock');
          if (enemyDock) issueAttackBuildingCommand(state, warships, enemyDock, owner);
        }
      }
    }
  }
}

export function updateAI(state: GameState, dt: number): void {
  if (state.winner || state.config.isMultiplayer) return;
  if (state.aiBrain) updateSingleAIBrain(state, state.aiBrain, dt);
  if (state.ai2Brain) updateSingleAIBrain(state, state.ai2Brain, dt);
}
