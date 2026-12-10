import { Age, BuildingType, CivId, ResourceCost, TechId, UnitType } from './types';
import { CIVILIZATIONS } from './civs';

export const AGE_NAMES: Record<Age, string> = {
  0: 'Alta Edad Media',
  1: 'Edad Feudal',
  2: 'Edad de Castillos',
  3: 'Edad Imperial',
};

export const AGE_SHORT: Record<Age, string> = {
  0: 'A. Media',
  1: 'Feudal',
  2: 'Castillos',
  3: 'Imperial',
};

export interface UnitStats {
  type: UnitType;
  name: string;
  shortName: string;
  category: 'villager' | 'infantry' | 'archer' | 'cavalry' | 'siege' | 'ship' | 'gunpowder';
  cost: ResourceCost;
  trainTime: number; // seconds
  minAge: Age;
  hp: number;
  attack: number;
  meleeArmor: number;
  pierceArmor: number;
  range: number; // in tiles (0.85 = melee)
  minRange?: number;
  speed: number; // tiles per second
  reloadTime: number; // seconds
  los: number; // line of sight in tiles
  bonusVsCavalry?: number;
  bonusVsArcher?: number;
  bonusVsBuilding?: number;
  bonusVsUnique?: number;
  splashRadius?: number;
  projectile?: 'arrow' | 'bolt' | 'bullet' | 'stone' | 'axe';
  isNaval?: boolean;
  isUnique?: boolean;
}

export const UNIT_DATA: Record<UnitType, UnitStats> = {
  villager: {
    type: 'villager',
    name: 'Aldeano',
    shortName: 'Aldeano',
    category: 'villager',
    cost: { wood: 0, food: 50, gold: 0, stone: 0 },
    trainTime: 14,
    minAge: 0,
    hp: 30,
    attack: 4,
    meleeArmor: 0,
    pierceArmor: 0,
    range: 0.75,
    speed: 1.95,
    reloadTime: 1.6,
    los: 5,
  },
  militia: {
    type: 'militia',
    name: 'Espadachín',
    shortName: 'Milicia',
    category: 'infantry',
    cost: { wood: 0, food: 60, gold: 20, stone: 0 },
    trainTime: 13,
    minAge: 0,
    hp: 52,
    attack: 7,
    meleeArmor: 1,
    pierceArmor: 1,
    range: 0.85,
    speed: 1.9,
    reloadTime: 1.5,
    los: 5,
    bonusVsBuilding: 2,
  },
  spearman: {
    type: 'spearman',
    name: 'Lancero',
    shortName: 'Lancero',
    category: 'infantry',
    cost: { wood: 25, food: 35, gold: 0, stone: 0 },
    trainTime: 12,
    minAge: 1,
    hp: 50,
    attack: 5,
    meleeArmor: 0,
    pierceArmor: 0,
    range: 0.95,
    speed: 2.0,
    reloadTime: 1.7,
    los: 5,
    bonusVsCavalry: 16,
  },
  archer: {
    type: 'archer',
    name: 'Arquero',
    shortName: 'Arquero',
    category: 'archer',
    cost: { wood: 25, food: 0, gold: 45, stone: 0 },
    trainTime: 14,
    minAge: 1,
    hp: 35,
    attack: 5,
    meleeArmor: 0,
    pierceArmor: 0,
    range: 4.8,
    speed: 1.85,
    reloadTime: 1.65,
    los: 6,
    projectile: 'arrow',
  },
  skirmisher: {
    type: 'skirmisher',
    name: 'Guerrillero',
    shortName: 'Guerr.',
    category: 'archer',
    cost: { wood: 35, food: 25, gold: 0, stone: 0 },
    trainTime: 13,
    minAge: 1,
    hp: 35,
    attack: 3,
    meleeArmor: 0,
    pierceArmor: 4,
    range: 4.4,
    minRange: 1.1,
    speed: 1.9,
    reloadTime: 2.0,
    los: 6,
    bonusVsArcher: 6,
    projectile: 'arrow',
  },
  scout: {
    type: 'scout',
    name: 'Cab. Exploración',
    shortName: 'Explor.',
    category: 'cavalry',
    cost: { wood: 0, food: 80, gold: 0, stone: 0 },
    trainTime: 16,
    minAge: 1,
    hp: 65,
    attack: 6,
    meleeArmor: 0,
    pierceArmor: 2,
    range: 0.9,
    speed: 2.95,
    reloadTime: 1.5,
    los: 7,
  },
  knight: {
    type: 'knight',
    name: 'Caballero',
    shortName: 'Caball.',
    category: 'cavalry',
    cost: { wood: 0, food: 60, gold: 75, stone: 0 },
    trainTime: 18,
    minAge: 2,
    hp: 115,
    attack: 11,
    meleeArmor: 2,
    pierceArmor: 2,
    range: 0.9,
    speed: 2.7,
    reloadTime: 1.5,
    los: 6,
  },
  ram: {
    type: 'ram',
    name: 'Ariete',
    shortName: 'Ariete',
    category: 'siege',
    cost: { wood: 140, food: 0, gold: 70, stone: 0 },
    trainTime: 22,
    minAge: 2,
    hp: 190,
    attack: 6,
    meleeArmor: 0,
    pierceArmor: 25,
    range: 1.0,
    speed: 1.25,
    reloadTime: 2.5,
    los: 4,
    bonusVsBuilding: 85,
  },
  mangonel: {
    type: 'mangonel',
    name: 'Mangonel',
    shortName: 'Mangonel',
    category: 'siege',
    cost: { wood: 140, food: 0, gold: 120, stone: 0 },
    trainTime: 26,
    minAge: 2,
    hp: 75,
    attack: 34,
    meleeArmor: 0,
    pierceArmor: 6,
    range: 6.2,
    minRange: 2.0,
    speed: 1.15,
    reloadTime: 3.6,
    los: 7,
    splashRadius: 1.35,
    bonusVsBuilding: 24,
    projectile: 'stone',
  },
  fishing_ship: {
    type: 'fishing_ship',
    name: 'Barco Pesquero',
    shortName: 'Pesquero',
    category: 'ship',
    cost: { wood: 75, food: 0, gold: 0, stone: 0 },
    trainTime: 18,
    minAge: 0,
    hp: 65,
    attack: 0,
    meleeArmor: 0,
    pierceArmor: 2,
    range: 0.8,
    speed: 2.3,
    reloadTime: 2.0,
    los: 6,
    isNaval: true,
  },
  galley: {
    type: 'galley',
    name: 'Galera de Guerra',
    shortName: 'Galera',
    category: 'ship',
    cost: { wood: 90, food: 0, gold: 30, stone: 0 },
    trainTime: 22,
    minAge: 1,
    hp: 125,
    attack: 9,
    meleeArmor: 0,
    pierceArmor: 5,
    range: 5.5,
    speed: 2.45,
    reloadTime: 2.0,
    los: 7,
    projectile: 'bolt',
    isNaval: true,
  },
  coustillier: {
    type: 'coustillier',
    name: 'Coustillier',
    shortName: 'Coustill.',
    category: 'cavalry',
    cost: { wood: 0, food: 55, gold: 55, stone: 0 },
    trainTime: 16,
    minAge: 2,
    hp: 125,
    attack: 10,
    meleeArmor: 2,
    pierceArmor: 2,
    range: 0.9,
    speed: 2.85,
    reloadTime: 1.5,
    los: 6,
    isUnique: true,
  },
  throwing_axeman: {
    type: 'throwing_axeman',
    name: 'Lanzador de hachas',
    shortName: 'L. Hachas',
    category: 'infantry',
    cost: { wood: 0, food: 55, gold: 25, stone: 0 },
    trainTime: 14,
    minAge: 2,
    hp: 65,
    attack: 9,
    meleeArmor: 1,
    pierceArmor: 0,
    range: 3.6,
    speed: 2.0,
    reloadTime: 1.6,
    los: 6,
    bonusVsBuilding: 3,
    projectile: 'axe',
    isUnique: true,
  },
  war_chariot: {
    type: 'war_chariot',
    name: 'Carro de guerra',
    shortName: 'Carro G.',
    category: 'archer',
    cost: { wood: 85, food: 0, gold: 60, stone: 0 },
    trainTime: 18,
    minAge: 2,
    hp: 140,
    attack: 10,
    meleeArmor: 1,
    pierceArmor: 3,
    range: 5.0,
    speed: 2.55,
    reloadTime: 1.75,
    los: 6,
    projectile: 'arrow',
    isUnique: true,
  },
  plumed_archer: {
    type: 'plumed_archer',
    name: 'Arquero de plumas',
    shortName: 'A. Plumas',
    category: 'archer',
    cost: { wood: 45, food: 0, gold: 45, stone: 0 },
    trainTime: 13,
    minAge: 2,
    hp: 60,
    attack: 7,
    meleeArmor: 0,
    pierceArmor: 2,
    range: 5.2,
    speed: 2.35,
    reloadTime: 1.45,
    los: 6,
    projectile: 'arrow',
    isUnique: true,
  },
  janissary: {
    type: 'janissary',
    name: 'Jenízaro',
    shortName: 'Jenízaro',
    category: 'gunpowder',
    cost: { wood: 0, food: 60, gold: 55, stone: 0 },
    trainTime: 17,
    minAge: 2,
    hp: 55,
    attack: 19,
    meleeArmor: 1,
    pierceArmor: 0,
    range: 5.6,
    speed: 1.85,
    reloadTime: 2.3,
    los: 7,
    projectile: 'bullet',
    isUnique: true,
  },
  samurai: {
    type: 'samurai',
    name: 'Samurái',
    shortName: 'Samurái',
    category: 'infantry',
    cost: { wood: 0, food: 60, gold: 30, stone: 0 },
    trainTime: 13,
    minAge: 2,
    hp: 78,
    attack: 10,
    meleeArmor: 1,
    pierceArmor: 1,
    range: 0.9,
    speed: 2.15,
    reloadTime: 1.35,
    los: 5,
    bonusVsUnique: 12,
    isUnique: true,
  },
  teutonic_knight: {
    type: 'teutonic_knight',
    name: 'Caballero Teutónico',
    shortName: 'C. Teutón',
    category: 'infantry',
    cost: { wood: 0, food: 85, gold: 40, stone: 0 },
    trainTime: 17,
    minAge: 2,
    hp: 105,
    attack: 15,
    meleeArmor: 6,
    pierceArmor: 2,
    range: 0.9,
    speed: 1.55,
    reloadTime: 1.6,
    los: 5,
    isUnique: true,
  },
  organ_gun: {
    type: 'organ_gun',
    name: 'Cañón de salva',
    shortName: 'C. Salva',
    category: 'gunpowder',
    cost: { wood: 80, food: 0, gold: 70, stone: 0 },
    trainTime: 19,
    minAge: 2,
    hp: 75,
    attack: 18,
    meleeArmor: 2,
    pierceArmor: 5,
    range: 5.5,
    minRange: 1.0,
    speed: 1.55,
    reloadTime: 2.4,
    los: 7,
    splashRadius: 0.85,
    projectile: 'bullet',
    isUnique: true,
  },
  caravel: {
    type: 'caravel',
    name: 'Carabela',
    shortName: 'Carabela',
    category: 'ship',
    cost: { wood: 90, food: 0, gold: 40, stone: 0 },
    trainTime: 22,
    minAge: 2,
    hp: 155,
    attack: 12,
    meleeArmor: 0,
    pierceArmor: 7,
    range: 5.8,
    speed: 2.6,
    reloadTime: 1.9,
    los: 7,
    splashRadius: 0.7,
    projectile: 'bolt',
    isNaval: true,
    isUnique: true,
  },
  genoese_xbow: {
    type: 'genoese_xbow',
    name: 'Ballestero genovés',
    shortName: 'Ballest.',
    category: 'archer',
    cost: { wood: 45, food: 0, gold: 40, stone: 0 },
    trainTime: 15,
    minAge: 2,
    hp: 55,
    attack: 7,
    meleeArmor: 1,
    pierceArmor: 1,
    range: 4.9,
    speed: 1.9,
    reloadTime: 1.6,
    los: 6,
    bonusVsCavalry: 10,
    projectile: 'bolt',
    isUnique: true,
  },
  boyar: {
    type: 'boyar',
    name: 'Boyardo',
    shortName: 'Boyardo',
    category: 'cavalry',
    cost: { wood: 0, food: 50, gold: 80, stone: 0 },
    trainTime: 17,
    minAge: 2,
    hp: 130,
    attack: 13,
    meleeArmor: 5,
    pierceArmor: 2,
    range: 0.9,
    speed: 2.65,
    reloadTime: 1.5,
    los: 6,
    isUnique: true,
  },
};

export interface BuildingStats {
  type: BuildingType;
  name: string;
  shortName: string;
  size: number; // 1, 2, or 3 tiles
  cost: ResourceCost;
  buildTime: number; // seconds for 1 villager
  minAge: Age;
  hp: number;
  los: number;
  popBonus: number;
  isDropoff?: boolean;
  isCoastal?: boolean;
  isWalkable?: boolean;
  attack?: number;
  range?: number;
  reloadTime?: number;
  trains: UnitType[];
  techs: TechId[];
}

export const BUILDING_DATA: Record<BuildingType, BuildingStats> = {
  town_center: {
    type: 'town_center',
    name: 'Centro Urbano',
    shortName: 'Centro U.',
    size: 2,
    cost: { wood: 250, food: 0, gold: 0, stone: 100 },
    buildTime: 45,
    minAge: 2,
    hp: 1400,
    los: 7,
    popBonus: 5,
    isDropoff: true,
    attack: 8,
    range: 5.5,
    reloadTime: 1.8,
    trains: ['villager'],
    techs: ['loom', 'age_1', 'age_2', 'age_3', 'double_bit_axe', 'horse_collar', 'gold_mining', 'stone_mining'],
  },
  house: {
    type: 'house',
    name: 'Casa',
    shortName: 'Casa',
    size: 1,
    cost: { wood: 25, food: 0, gold: 0, stone: 0 },
    buildTime: 10,
    minAge: 0,
    hp: 350,
    los: 4,
    popBonus: 5,
    trains: [],
    techs: [],
  },
  farm: {
    type: 'farm',
    name: 'Granja',
    shortName: 'Granja',
    size: 1,
    cost: { wood: 55, food: 0, gold: 0, stone: 0 },
    buildTime: 9,
    minAge: 0,
    hp: 250,
    los: 3,
    popBonus: 0,
    isWalkable: true,
    trains: [],
    techs: [],
  },
  barracks: {
    type: 'barracks',
    name: 'Cuartel',
    shortName: 'Cuartel',
    size: 2,
    cost: { wood: 140, food: 0, gold: 0, stone: 0 },
    buildTime: 22,
    minAge: 0,
    hp: 850,
    los: 5,
    popBonus: 0,
    trains: ['militia', 'spearman'],
    techs: [],
  },
  archery_range: {
    type: 'archery_range',
    name: 'Galería de Tiro',
    shortName: 'Galería',
    size: 2,
    cost: { wood: 145, food: 0, gold: 0, stone: 0 },
    buildTime: 24,
    minAge: 1,
    hp: 800,
    los: 5,
    popBonus: 0,
    trains: ['archer', 'skirmisher'],
    techs: [],
  },
  stable: {
    type: 'stable',
    name: 'Establo',
    shortName: 'Establo',
    size: 2,
    cost: { wood: 150, food: 0, gold: 0, stone: 0 },
    buildTime: 24,
    minAge: 1,
    hp: 900,
    los: 5,
    popBonus: 0,
    trains: ['scout', 'knight'],
    techs: [],
  },
  siege_workshop: {
    type: 'siege_workshop',
    name: 'Taller de Asedio',
    shortName: 'T. Asedio',
    size: 2,
    cost: { wood: 180, food: 0, gold: 0, stone: 0 },
    buildTime: 28,
    minAge: 2,
    hp: 950,
    los: 5,
    popBonus: 0,
    trains: ['ram', 'mangonel'],
    techs: [],
  },
  blacksmith: {
    type: 'blacksmith',
    name: 'Herrería',
    shortName: 'Herrería',
    size: 2,
    cost: { wood: 130, food: 0, gold: 0, stone: 0 },
    buildTime: 20,
    minAge: 1,
    hp: 800,
    los: 4,
    popBonus: 0,
    trains: [],
    techs: ['forging', 'scale_mail', 'fletching', 'padded_armor'],
  },
  dock: {
    type: 'dock',
    name: 'Muelle',
    shortName: 'Muelle',
    size: 2,
    cost: { wood: 135, food: 0, gold: 0, stone: 0 },
    buildTime: 22,
    minAge: 0,
    hp: 950,
    los: 6,
    popBonus: 0,
    isCoastal: true,
    isDropoff: true,
    trains: ['fishing_ship', 'galley', 'caravel'],
    techs: [],
  },
  castle: {
    type: 'castle',
    name: 'Castillo',
    shortName: 'Castillo',
    size: 2,
    cost: { wood: 0, food: 0, gold: 0, stone: 480 },
    buildTime: 55,
    minAge: 2,
    hp: 2800,
    los: 8,
    popBonus: 20,
    isDropoff: true,
    attack: 12,
    range: 7.2,
    reloadTime: 1.3,
    trains: [], // dynamically populated with civ unique unit!
    techs: [],
  },
  palisade: {
    type: 'palisade',
    name: 'Empalizada',
    shortName: 'Empal.',
    size: 1,
    cost: { wood: 5, food: 0, gold: 0, stone: 0 },
    buildTime: 4,
    minAge: 0,
    hp: 220,
    los: 3,
    popBonus: 0,
    trains: [],
    techs: [],
  },
  stone_wall: {
    type: 'stone_wall',
    name: 'Muro de Piedra',
    shortName: 'Muro P.',
    size: 1,
    cost: { wood: 0, food: 0, gold: 0, stone: 6 },
    buildTime: 6,
    minAge: 1,
    hp: 650,
    los: 3,
    popBonus: 0,
    trains: [],
    techs: [],
  },
  watch_tower: {
    type: 'watch_tower',
    name: 'Torre de Vigilancia',
    shortName: 'Torre',
    size: 1,
    cost: { wood: 40, food: 0, gold: 0, stone: 100 },
    buildTime: 22,
    minAge: 1,
    hp: 750,
    los: 8,
    popBonus: 0,
    attack: 7,
    range: 6.5,
    reloadTime: 1.65,
    trains: [],
    techs: [],
  },
};

export const BUILD_MENU_ORDER: BuildingType[] = [
  'house',
  'farm',
  'barracks',
  'archery_range',
  'stable',
  'blacksmith',
  'dock',
  'watch_tower',
  'palisade',
  'stone_wall',
  'siege_workshop',
  'castle',
  'town_center',
];

export interface TechStats {
  id: TechId;
  name: string;
  shortName: string;
  desc: string;
  cost: ResourceCost;
  researchTime: number;
  minAge: Age;
  isEco?: boolean;
}

export const TECH_DATA: Record<TechId, TechStats> = {
  loom: {
    id: 'loom',
    name: 'Telar',
    shortName: 'Telar',
    desc: 'Aldeanos +15 HP y +1 armadura.',
    cost: { wood: 0, food: 0, gold: 50, stone: 0 },
    researchTime: 14,
    minAge: 0,
  },
  double_bit_axe: {
    id: 'double_bit_axe',
    name: 'Hacha doble filo',
    shortName: 'Hacha +20%',
    desc: 'Leñadores talan 20% más rápido.',
    cost: { wood: 50, food: 100, gold: 0, stone: 0 },
    researchTime: 16,
    minAge: 1,
    isEco: true,
  },
  horse_collar: {
    id: 'horse_collar',
    name: 'Collera',
    shortName: 'Granjas +75',
    desc: 'Granjas +100 comida y cosecha +15%.',
    cost: { wood: 75, food: 75, gold: 0, stone: 0 },
    researchTime: 15,
    minAge: 1,
    isEco: true,
  },
  gold_mining: {
    id: 'gold_mining',
    name: 'Minería de oro',
    shortName: 'Oro +20%',
    desc: 'Mineros de oro 20% más rápido.',
    cost: { wood: 75, food: 100, gold: 0, stone: 0 },
    researchTime: 16,
    minAge: 1,
    isEco: true,
  },
  stone_mining: {
    id: 'stone_mining',
    name: 'Cantería',
    shortName: 'Piedra +20%',
    desc: 'Mineros de piedra 20% más rápido.',
    cost: { wood: 75, food: 100, gold: 0, stone: 0 },
    researchTime: 16,
    minAge: 1,
    isEco: true,
  },
  forging: {
    id: 'forging',
    name: 'Forja',
    shortName: 'Ataque +2',
    desc: 'Infantería y caballería +2 ataque.',
    cost: { wood: 0, food: 150, gold: 0, stone: 0 },
    researchTime: 20,
    minAge: 1,
  },
  scale_mail: {
    id: 'scale_mail',
    name: 'Cota de escamas',
    shortName: 'Armad. +1',
    desc: 'Infantería y caballería +1/+1 armadura.',
    cost: { wood: 0, food: 120, gold: 0, stone: 0 },
    researchTime: 18,
    minAge: 1,
  },
  fletching: {
    id: 'fletching',
    name: 'Emplumado',
    shortName: 'Arcos +1/+1',
    desc: 'Arqueros, barcos y torres +1 ataque y +0.5 alcance.',
    cost: { wood: 0, food: 100, gold: 50, stone: 0 },
    researchTime: 18,
    minAge: 1,
  },
  padded_armor: {
    id: 'padded_armor',
    name: 'Armadura acolchada',
    shortName: 'Arm. Arq +1',
    desc: 'Arqueros +1/+1 armadura.',
    cost: { wood: 0, food: 100, gold: 0, stone: 0 },
    researchTime: 18,
    minAge: 1,
  },
  age_1: {
    id: 'age_1',
    name: 'Edad Feudal',
    shortName: 'E. Feudal',
    desc: 'Avanza a la Edad Feudal.',
    cost: { wood: 0, food: 350, gold: 0, stone: 0 },
    researchTime: 28,
    minAge: 0,
  },
  age_2: {
    id: 'age_2',
    name: 'Edad de Castillos',
    shortName: 'Castillos',
    desc: 'Avanza a la Edad de los Castillos.',
    cost: { wood: 0, food: 550, gold: 180, stone: 0 },
    researchTime: 34,
    minAge: 1,
  },
  age_3: {
    id: 'age_3',
    name: 'Edad Imperial',
    shortName: 'Imperial',
    desc: 'Avanza a la Edad Imperial.',
    cost: { wood: 0, food: 800, gold: 500, stone: 0 },
    researchTime: 40,
    minAge: 2,
  },
};

export function getAdjustedUnitCost(type: UnitType, civId: CivId): ResourceCost {
  const base = UNIT_DATA[type].cost;
  const mods = CIVILIZATIONS[civId].modifiers;
  const cat = UNIT_DATA[type].category;
  let wood = base.wood;
  let food = base.food;
  let gold = base.gold;
  const stone = base.stone;

  if (cat === 'archer') {
    wood = Math.round(wood * mods.archerCostMult);
    gold = Math.round(gold * mods.archerCostMult);
  }
  if (type === 'scout') {
    food = Math.round(food * mods.scoutFoodMult);
  }
  gold = Math.round(gold * mods.unitGoldDiscount);

  return { wood, food, gold, stone };
}

export function getAdjustedBuildingCost(type: BuildingType, civId: CivId): ResourceCost {
  const base = BUILDING_DATA[type].cost;
  const mods = CIVILIZATIONS[civId].modifiers;
  if (type === 'dock') {
    return {
      wood: Math.round(base.wood * mods.dockCostMult),
      food: base.food,
      gold: base.gold,
      stone: base.stone,
    };
  }
  return { ...base };
}

export function getAdjustedTechCost(id: TechId, civId: CivId): ResourceCost {
  const base = TECH_DATA[id].cost;
  const mods = CIVILIZATIONS[civId].modifiers;
  if (id === 'age_1' || id === 'age_2' || id === 'age_3') {
    return {
      wood: Math.round(base.wood * mods.ageUpCostMult),
      food: Math.round(base.food * mods.ageUpCostMult),
      gold: Math.round(base.gold * mods.ageUpCostMult),
      stone: Math.round(base.stone * mods.ageUpCostMult),
    };
  }
  if (TECH_DATA[id].isEco) {
    return {
      wood: base.wood,
      food: Math.round(base.food * mods.ecoTechFoodDiscount),
      gold: base.gold,
      stone: base.stone,
    };
  }
  return { ...base };
}

export function getTechMinAge(id: TechId, civId: CivId): Age {
  const base = TECH_DATA[id].minAge;
  const mods = CIVILIZATIONS[civId].modifiers;
  if (TECH_DATA[id].isEco && mods.ecoTechEarlyAge && base > 0) {
    return (base - 1) as Age;
  }
  return base;
}

export function getEffectiveUnitStats(type: UnitType, civId: CivId, age: Age, techs: TechId[]) {
  const base = UNIT_DATA[type];
  const mods = CIVILIZATIONS[civId].modifiers;

  let hp = base.hp;
  let attack = base.attack;
  let meleeArmor = base.meleeArmor;
  let pierceArmor = base.pierceArmor;
  let range = base.range;
  let speed = base.speed;
  let reloadTime = base.reloadTime;

  // Age upgrades for standard lines
  if (type === 'militia') {
    if (age >= 1) { hp += 12; attack += 2; }
    if (age >= 2) { hp += 16; attack += 3; meleeArmor += 1; }
    if (age >= 3) { hp += 20; attack += 4; }
  } else if (type === 'spearman') {
    if (age >= 2) { hp += 12; attack += 2; }
    if (age >= 3) { hp += 15; attack += 2; }
  } else if (type === 'archer') {
    if (age >= 2) { hp += 8; attack += 2; range += 0.4; }
    if (age >= 3) { hp += 10; attack += 2; range += 0.3; }
  } else if (type === 'scout') {
    if (age >= 2) { hp += 15; attack += 2; }
    if (age >= 3) { hp += 20; attack += 2; }
  } else if (type === 'knight') {
    if (age >= 3) { hp += 35; attack += 3; meleeArmor += 1; pierceArmor += 1; }
  } else if (type === 'ram' && age >= 3) {
    hp += 80; attack += 4;
  } else if (type === 'mangonel' && age >= 3) {
    hp += 20; attack += 10;
  } else if (type === 'galley') {
    if (age >= 2) { hp += 25; attack += 3; }
    if (age >= 3) { hp += 35; attack += 3; }
  }

  // Civ passives
  if (base.category === 'cavalry') {
    hp = Math.round(hp * mods.cavalryHpMult);
  }
  if (base.category === 'ship') {
    hp = Math.round(hp * mods.shipHpMult);
    speed *= mods.shipSpeedMult;
  }
  if (base.category === 'gunpowder' || base.category === 'siege') {
    hp = Math.round(hp * mods.gunpowderHpMult);
  }
  if (base.category === 'infantry') {
    reloadTime /= mods.infantryAttackSpeedMult;
    if (age >= 1) {
      const bonus = age >= 2 ? mods.infantryArmorBonus : Math.min(1, mods.infantryArmorBonus);
      meleeArmor += bonus;
      pierceArmor += bonus;
    }
  }

  // Researched techs
  if (type === 'villager' && techs.includes('loom')) {
    hp += 15;
    meleeArmor += 1;
    pierceArmor += 1;
  }
  if ((base.category === 'infantry' || base.category === 'cavalry') && techs.includes('forging')) {
    attack += 2;
  }
  if ((base.category === 'infantry' || base.category === 'cavalry') && techs.includes('scale_mail')) {
    meleeArmor += 1;
    pierceArmor += 1;
  }
  if ((base.category === 'archer' || type === 'galley' || type === 'caravel') && techs.includes('fletching')) {
    attack += 1;
    range += 0.5;
  }
  if (base.category === 'archer' && techs.includes('padded_armor')) {
    meleeArmor += 1;
    pierceArmor += 1;
  }

  return {
    ...base,
    hp,
    attack,
    meleeArmor,
    pierceArmor,
    range,
    speed,
    reloadTime,
  };
}
