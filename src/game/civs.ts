import { CivId, UnitType } from './types';

export interface CivBonusModifiers {
  ecoTechEarlyAge: boolean; // Borgoña
  ecoTechFoodDiscount: number;
  cavalryHpMult: number; // Francos
  berrySpeedMult: number; // Francos
  freeFarmUpgrade: boolean; // Francos
  buildSpeedMult: number; // Egipcios
  shipHpMult: number; // Egipcios, Portugueses
  shipSpeedMult: number; // Egipcios
  resourceLongevityMult: number; // Mayas
  archerCostMult: number; // Mayas, Italianos
  goldGatherMult: number; // Turcos
  gunpowderHpMult: number; // Turcos
  infantryAttackSpeedMult: number; // Japoneses
  fishingShipWorkMult: number; // Japoneses
  infantryArmorBonus: number; // Germánicos
  villagerCarryBonus: number; // Germánicos
  unitGoldDiscount: number; // Portugueses
  ageUpCostMult: number; // Italianos
  dockCostMult: number; // Italianos
  huntWoodGatherMult: number; // Rusos
  scoutFoodMult: number; // Rusos
}

export interface CivDefinition {
  id: CivId;
  name: string;
  emblemColor: string;
  emblemChar: string;
  styleTag: string;
  bonuses: string[];
  uniqueUnit: UnitType;
  uniqueUnitName: string;
  uniqueUnitDesc: string;
  modifiers: CivBonusModifiers;
}

const DEFAULT_MODS: CivBonusModifiers = {
  ecoTechEarlyAge: false,
  ecoTechFoodDiscount: 1,
  cavalryHpMult: 1,
  berrySpeedMult: 1,
  freeFarmUpgrade: false,
  buildSpeedMult: 1,
  shipHpMult: 1,
  shipSpeedMult: 1,
  resourceLongevityMult: 1,
  archerCostMult: 1,
  goldGatherMult: 1,
  gunpowderHpMult: 1,
  infantryAttackSpeedMult: 1,
  fishingShipWorkMult: 1,
  infantryArmorBonus: 0,
  villagerCarryBonus: 0,
  unitGoldDiscount: 1,
  ageUpCostMult: 1,
  dockCostMult: 1,
  huntWoodGatherMult: 1,
  scoutFoodMult: 1,
};

export const CIVILIZATIONS: Record<CivId, CivDefinition> = {
  burgundians: {
    id: 'burgundians',
    name: 'Borgoña',
    emblemColor: '#881337',
    emblemChar: 'B',
    styleTag: 'Economía y Caballería',
    bonuses: [
      'Mejoras económicas disponibles 1 edad antes (-25% comida)',
      'Caballería de carga devastadora en el Castillo',
    ],
    uniqueUnit: 'coustillier',
    uniqueUnitName: 'Coustillier',
    uniqueUnitDesc: 'Caballería rápida con ataque de carga recargable cada 15s.',
    modifiers: {
      ...DEFAULT_MODS,
      ecoTechEarlyAge: true,
      ecoTechFoodDiscount: 0.75,
    },
  },
  franks: {
    id: 'franks',
    name: 'Francos',
    emblemColor: '#1D4ED8',
    emblemChar: 'F',
    styleTag: 'Caballería Pesada',
    bonuses: [
      'Caballería con +20% de puntos de vida',
      'Granjas mejoradas gratis y recolectores de bayas +15% rápido',
    ],
    uniqueUnit: 'throwing_axeman',
    uniqueUnitName: 'Lanzador de hachas',
    uniqueUnitDesc: 'Infantería a distancia que inflige daño cuerpo a cuerpo.',
    modifiers: {
      ...DEFAULT_MODS,
      cavalryHpMult: 1.2,
      berrySpeedMult: 1.15,
      freeFarmUpgrade: true,
    },
  },
  egyptians: {
    id: 'egyptians',
    name: 'Egipcios',
    emblemColor: '#D97706',
    emblemChar: 'E',
    styleTag: 'Arquitectura y Carros',
    bonuses: [
      'Construcción de edificios un 25% más rápida',
      'Barcos con +15% HP y +10% velocidad de navegación',
    ],
    uniqueUnit: 'war_chariot',
    uniqueUnitName: 'Carro de guerra',
    uniqueUnitDesc: 'Unidad montada a distancia rápida y resistente.',
    modifiers: {
      ...DEFAULT_MODS,
      buildSpeedMult: 1.25,
      shipHpMult: 1.15,
      shipSpeedMult: 1.1,
    },
  },
  mayans: {
    id: 'mayans',
    name: 'Mayas',
    emblemColor: '#047857',
    emblemChar: 'M',
    styleTag: 'Arqueros y Recursos',
    bonuses: [
      'Todos los recursos naturales duran un 15% más',
      'Arqueros y guerrilleros cuestan un 18% menos',
    ],
    uniqueUnit: 'plumed_archer',
    uniqueUnitName: 'Arquero de plumas',
    uniqueUnitDesc: 'Arquero muy veloz con gran vitalidad y cadencia.',
    modifiers: {
      ...DEFAULT_MODS,
      resourceLongevityMult: 1.15,
      archerCostMult: 0.82,
    },
  },
  turks: {
    id: 'turks',
    name: 'Turcos',
    emblemColor: '#B91C1C',
    emblemChar: 'T',
    styleTag: 'Pólvora y Oro',
    bonuses: [
      'Mineros de oro recolectan un 20% más rápido',
      'Unidades de pólvora y asedio con +25% de vida',
    ],
    uniqueUnit: 'janissary',
    uniqueUnitName: 'Jenízaro',
    uniqueUnitDesc: 'Infantería con arcabuz de altísimo daño a distancia.',
    modifiers: {
      ...DEFAULT_MODS,
      goldGatherMult: 1.2,
      gunpowderHpMult: 1.25,
    },
  },
  japanese: {
    id: 'japanese',
    name: 'Japoneses',
    emblemColor: '#BE123C',
    emblemChar: 'J',
    styleTag: 'Infantería y Pesca',
    bonuses: [
      'Infantería ataca un 25% más rápido',
      'Barcos pesqueros con +20% HP y +25% eficiencia',
    ],
    uniqueUnit: 'samurai',
    uniqueUnitName: 'Samurái',
    uniqueUnitDesc: 'Espadachín veloz con bonificación contra unidades únicas.',
    modifiers: {
      ...DEFAULT_MODS,
      infantryAttackSpeedMult: 1.25,
      fishingShipWorkMult: 1.25,
      shipHpMult: 1.2,
    },
  },
  teutons: {
    id: 'teutons',
    name: 'Germánicos',
    emblemColor: '#475569',
    emblemChar: 'G',
    styleTag: 'Blindaje e Infantería',
    bonuses: [
      'Infantería recibe +1/+2 de armadura adicional',
      'Aldeanos cargan +5 recursos extra por viaje',
    ],
    uniqueUnit: 'teutonic_knight',
    uniqueUnitName: 'Caballero Teutónico',
    uniqueUnitDesc: 'Infantería pesada acorazada imparable en combate cercano.',
    modifiers: {
      ...DEFAULT_MODS,
      infantryArmorBonus: 2,
      villagerCarryBonus: 5,
    },
  },
  portuguese: {
    id: 'portuguese',
    name: 'Portugueses',
    emblemColor: '#0369A1',
    emblemChar: 'P',
    styleTag: 'Armada y Pólvora',
    bonuses: [
      'Todas las unidades cuestan un 15% menos de oro',
      'Barcos con +15% HP y Carabela disponible en el Muelle',
    ],
    uniqueUnit: 'organ_gun',
    uniqueUnitName: 'Cañón de salva / Carabela',
    uniqueUnitDesc: 'Cañón múltiple en Castillo y Carabela naval en Muelle.',
    modifiers: {
      ...DEFAULT_MODS,
      unitGoldDiscount: 0.85,
      shipHpMult: 1.15,
    },
  },
  italians: {
    id: 'italians',
    name: 'Italianos',
    emblemColor: '#0F766E',
    emblemChar: 'I',
    styleTag: 'Comercio y Ballesteros',
    bonuses: [
      'Avanzar de edad cuesta un 15% menos de recursos',
      'Arqueros y Muelles cuestan un 15% menos',
    ],
    uniqueUnit: 'genoese_xbow',
    uniqueUnitName: 'Ballestero genovés',
    uniqueUnitDesc: 'Ballestero especializado en derribar caballería pesada.',
    modifiers: {
      ...DEFAULT_MODS,
      ageUpCostMult: 0.85,
      archerCostMult: 0.85,
      dockCostMult: 0.85,
    },
  },
  rus: {
    id: 'rus',
    name: 'Rusos',
    emblemColor: '#991B1B',
    emblemChar: 'R',
    styleTag: 'Caza, Madera y Caballería',
    bonuses: [
      'Cazadores y leñadores trabajan un 20% más rápido',
      'Caballería de exploración cuesta un 20% menos de comida',
    ],
    uniqueUnit: 'boyar',
    uniqueUnitName: 'Boyardo',
    uniqueUnitDesc: 'Caballero de élite con enorme armadura cuerpo a cuerpo.',
    modifiers: {
      ...DEFAULT_MODS,
      huntWoodGatherMult: 1.2,
      scoutFoodMult: 0.8,
    },
  },
};

export const CIV_LIST: CivDefinition[] = Object.values(CIVILIZATIONS);
