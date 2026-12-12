export type FactionOwner = 'player' | 'ai' | 'ai2';
export type Owner = FactionOwner | 'gaia';

export type Age = 0 | 1 | 2 | 3; // 0: Alta Edad Media, 1: Feudal, 2: Castillos, 3: Imperial

export type CivId =
  | 'burgundians'
  | 'franks'
  | 'egyptians'
  | 'mayans'
  | 'turks'
  | 'japanese'
  | 'teutons'
  | 'portuguese'
  | 'italians'
  | 'rus';

export type Difficulty = 'easy' | 'normal' | 'hard' | 'extreme';

export type MapType = 'continental' | 'islands' | 'mountain_pass' | 'snow';

export type TreatyDuration = 0 | 120 | 600 | 1800 | 3600;

export type TerrainType = 'grass' | 'dirt' | 'sand' | 'snow' | 'water' | 'shallow' | 'rock';

export type ResourceNodeType = 'tree' | 'berry' | 'gold' | 'stone' | 'fish' | 'deer' | 'sheep';

export type BuildingType =
  | 'town_center'
  | 'house'
  | 'farm'
  | 'barracks'
  | 'archery_range'
  | 'stable'
  | 'siege_workshop'
  | 'blacksmith'
  | 'dock'
  | 'castle'
  | 'palisade'
  | 'stone_wall'
  | 'watch_tower';

export type UnitType =
  | 'villager'
  | 'militia'
  | 'spearman'
  | 'archer'
  | 'skirmisher'
  | 'scout'
  | 'knight'
  | 'ram'
  | 'mangonel'
  | 'fishing_ship'
  | 'galley'
  | 'coustillier'
  | 'throwing_axeman'
  | 'war_chariot'
  | 'plumed_archer'
  | 'janissary'
  | 'samurai'
  | 'teutonic_knight'
  | 'organ_gun'
  | 'caravel'
  | 'genoese_xbow'
  | 'boyar';

export type TechId =
  | 'double_bit_axe'
  | 'horse_collar'
  | 'gold_mining'
  | 'stone_mining'
  | 'forging'
  | 'scale_mail'
  | 'fletching'
  | 'padded_armor'
  | 'loom'
  | 'age_1'
  | 'age_2'
  | 'age_3';

export type Stance = 'aggressive' | 'defensive' | 'stand';

export type UnitTask =
  | 'idle'
  | 'move'
  | 'gather'
  | 'return_resource'
  | 'build'
  | 'repair'
  | 'attack_unit'
  | 'attack_building'
  | 'attack_move';

export interface ResourceCost {
  wood: number;
  food: number;
  gold: number;
  stone: number;
}

export interface Resources {
  wood: number;
  food: number;
  gold: number;
  stone: number;
}

export interface Tile {
  tx: number;
  ty: number;
  terrain: TerrainType;
  elevation: number;
  variant: number;
  // Fog of war: 0 = unexplored, 1 = explored (memory), 2 = visible
  fogPlayer: number;
  fogAI: number;
  fogAI2: number;
}

export interface ResourceNode {
  id: number;
  type: ResourceNodeType;
  tx: number;
  ty: number;
  x: number;
  y: number;
  amount: number;
  maxAmount: number;
  owner: Owner;
  hp: number;
  maxHp: number;
  vx: number;
  vy: number;
  wanderTimer: number;
  animSeed: number;
}

export interface ProductionItem {
  kind: 'unit' | 'tech';
  id: UnitType | TechId;
  progress: number;
  totalTime: number;
  cost: ResourceCost;
}

export interface Building {
  id: number;
  type: BuildingType;
  owner: Owner;
  tx: number;
  ty: number;
  size: number;
  hp: number;
  maxHp: number;
  built: boolean;
  buildProgress: number;
  queue: ProductionItem[];
  rallyX: number;
  rallyY: number;
  attackCooldown: number;
  garrisonIds: number[];
  farmFood: number;
}

export interface Unit {
  id: number;
  type: UnitType;
  owner: Owner;
  x: number;
  y: number;
  vx: number;
  vy: number;
  hp: number;
  maxHp: number;
  stance: Stance;
  task: UnitTask;
  targetX: number;
  targetY: number;
  targetUnitId: number | null;
  targetBuildingId: number | null;
  targetResourceId: number | null;
  path: Array<{ tx: number; ty: number }>;
  pathIndex: number;
  repathTimer: number;
  carryType: keyof Resources | null;
  carryAmount: number;
  gatherTimer: number;
  attackCooldown: number;
  chargeCooldown: number;
  animTime: number;
  facing: number;
  controlGroup: number | null;
  garrisonedInId: number | null;
  lastDamagedTime: number;
}

export interface Projectile {
  id: number;
  owner: Owner;
  kind: 'arrow' | 'bolt' | 'bullet' | 'stone' | 'axe' | 'fire';
  x: number;
  y: number;
  startX: number;
  startY: number;
  targetX: number;
  targetY: number;
  targetUnitId: number | null;
  targetBuildingId: number | null;
  progress: number;
  speed: number;
  damage: number;
  pierce: boolean;
  splashRadius: number;
  bonusBuilding: number;
}

export interface Particle {
  id: number;
  kind: 'smoke' | 'spark' | 'hit' | 'dust' | 'heal' | 'ripple';
  x: number;
  y: number;
  z: number;
  vx: number;
  vy: number;
  vz: number;
  life: number;
  maxLife: number;
  color: string;
}

export interface FloatingText {
  id: number;
  x: number;
  y: number;
  text: string;
  color: string;
  life: number;
  maxLife: number;
}

export interface PlayerState {
  owner: FactionOwner;
  civ: CivId;
  age: Age;
  resources: Resources;
  techs: TechId[];
  popCap: number;
  popUsed: number;
  score: number;
  kills: number;
  losses: number;
  buildingsBuilt: number;
  resourcesGathered: number;
  attackAlertTimer: number;
  attackAlertX: number;
  attackAlertY: number;
}

export interface AIBrainState {
  owner: 'ai' | 'ai2';
  phase: 'dark_boom' | 'feudal_develop' | 'castle_army' | 'imperial_push' | 'defend';
  decisionTimer: number;
  attackTimer: number;
  waveNumber: number;
  underAttackTimer: number;
  rallyX: number;
  rallyY: number;
  desiredVillagers: number;
  scoutedEnemyBase: boolean;
}

export interface GameConfig {
  rivalCount: 0 | 1 | 2;
  playerCiv: CivId;
  aiCiv: CivId;
  ai2Civ: CivId;
  difficulty: Difficulty;
  mapType: MapType;
  treatySeconds: TreatyDuration;
  isMultiplayer?: boolean;
}

export interface GameNotification {
  id: number;
  text: string;
  color: string;
  ttl: number;
}

export interface GameState {
  version: number;
  config: GameConfig;
  mapSize: number;
  tiles: Tile[];
  resources: ResourceNode[];
  buildings: Building[];
  units: Unit[];
  projectiles: Projectile[];
  particles: Particle[];
  floatingTexts: FloatingText[];
  notifications: GameNotification[];
  player: PlayerState;
  ai: PlayerState | null;
  ai2: PlayerState | null;
  aiBrain: AIBrainState | null;
  ai2Brain: AIBrainState | null;
  elapsedTime: number;
  treatyRemaining: number;
  treatyWarned5Min: boolean;
  treatyEndedNotified: boolean;
  nextId: number;
  winner: Owner | null;
  winReason: string | null;
  cameraX: number;
  cameraY: number;
}

export type TouchActionMode = 'smart' | 'move' | 'attack_move' | 'build';

export interface TopScreenButton {
  id: string;
  x: number;
  y: number;
  w: number;
  h: number;
  label: string;
  subLabel?: string;
  enabled: boolean;
  active?: boolean;
  onClick: () => void;
}

export type RemoteCommand =
  | { type: 'smart_right_click'; unitIds: number[]; wx: number; wy: number }
  | { type: 'move'; unitIds: number[]; wx: number; wy: number; attackMove: boolean }
  | { type: 'place_building'; bType: BuildingType; tx: number; ty: number; builderIds: number[] }
  | { type: 'queue_prod'; buildingId: number; kind: 'unit' | 'tech'; id: UnitType | TechId }
  | { type: 'cancel_prod'; buildingId: number; idx: number }
  | { type: 'set_stance'; unitIds: number[]; stance: Stance }
  | { type: 'set_rally'; buildingId: number; wx: number; wy: number };
