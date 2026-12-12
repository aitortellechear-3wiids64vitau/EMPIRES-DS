import React, { useRef, useState } from 'react';
import { CIV_LIST, CIVILIZATIONS } from '../game/civs';
import { CivId, Difficulty, GameConfig, MapType, TreatyDuration } from '../game/types';
import { Cpu, FolderOpen, Monitor, Play, Shield, Swords, Upload, Users, Wifi } from 'lucide-react';

interface MainMenuProps {
  hasLocalSave: boolean;
  localSaveInfo: string | null;
  defaultGameScreen: 'top' | 'bottom';
  onChangeDefaultGameScreen: (screen: 'top' | 'bottom') => void;
  onStartGame: (config: GameConfig) => void;
  onLoadLocalSave: () => void;
  onImportJsonSave: (json: string) => void;
  onOpenLanLobby: () => void;
  onOpenDsiModal: () => void;
}

const DIFFICULTIES: Array<{ id: Difficulty; label: string; desc: string }> = [
  { id: 'easy', label: 'Fácil', desc: 'Ritmo pausado' },
  { id: 'normal', label: 'Normal', desc: 'Equilibrada' },
  { id: 'hard', label: 'Difícil', desc: 'Ejército mixto' },
  { id: 'extreme', label: 'Extremo', desc: '+25% recolec.' },
];

const MAPS: Array<{ id: MapType; label: string; desc: string }> = [
  { id: 'continental', label: 'Llanura Continental', desc: 'Praderas y lagos laterales' },
  { id: 'islands', label: 'Islas y Costa', desc: 'Canal naval y puertos' },
  { id: 'mountain_pass', label: 'Paso de Montaña', desc: 'Cordillera con dos pasos' },
  { id: 'snow', label: 'Tundra Nevada', desc: 'Lagos helados y nieve' },
];

const TREATIES: Array<{ value: TreatyDuration; label: string }> = [
  { value: 0, label: 'Sin tratado' },
  { value: 120, label: '2 min (Prueba)' },
  { value: 600, label: '10 min' },
  { value: 1800, label: '30 min' },
  { value: 3600, label: '60 min' },
];

export const MainMenu: React.FC<MainMenuProps> = ({
  hasLocalSave,
  localSaveInfo,
  defaultGameScreen,
  onChangeDefaultGameScreen,
  onStartGame,
  onLoadLocalSave,
  onImportJsonSave,
  onOpenLanLobby,
  onOpenDsiModal,
}) => {
  const [playerCiv, setPlayerCiv] = useState<CivId>('franks');
  const [rivalCount, setRivalCount] = useState<0 | 1 | 2>(1);
  const [aiCivMode, setAiCivMode] = useState<CivId | 'random'>('random');
  const [ai2CivMode, setAi2CivMode] = useState<CivId | 'random'>('random');
  const [difficulty, setDifficulty] = useState<Difficulty>('normal');
  const [mapType, setMapType] = useState<MapType>('continental');
  const [treatySeconds, setTreatySeconds] = useState<TreatyDuration>(0);
  const fileInputRef = useRef<HTMLInputElement>(null);

  const selectedCiv = CIVILIZATIONS[playerCiv];

  const pickRandomCiv = (exclude: CivId[]): CivId => {
    const pool = CIV_LIST.filter((c) => !exclude.includes(c.id));
    return (pool.length > 0 ? pool : CIV_LIST)[Math.floor(Math.random() * (pool.length || CIV_LIST.length))].id;
  };

  const handleStart = () => {
    const aiCiv = aiCivMode === 'random' ? pickRandomCiv([playerCiv]) : aiCivMode;
    const ai2Civ = ai2CivMode === 'random' ? pickRandomCiv([playerCiv, aiCiv]) : ai2CivMode;
    onStartGame({
      rivalCount,
      playerCiv,
      aiCiv,
      ai2Civ,
      difficulty,
      mapType,
      treatySeconds,
    });
  };

  const handleFileChange = (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = () => {
      if (typeof reader.result === 'string') {
        onImportJsonSave(reader.result);
      }
    };
    reader.readAsText(file);
    e.target.value = '';
  };

  return (
    <div className="min-h-screen bg-slate-950 text-slate-100 flex items-center justify-center p-4 sm:p-6">
      <div className="w-full max-w-5xl bg-slate-900 border border-slate-800 rounded-xl p-6 sm:p-8 shadow-2xl">
        {/* Header */}
        <div className="flex flex-col md:flex-row md:items-end justify-between gap-4 pb-5 border-b border-slate-800">
          <div>
            <p className="text-xs font-medium text-amber-400 tracking-wide">
              Estrategia Isométrica en Tiempo Real · Arquitectura Nintendo DS / DSi (256×192)
            </p>
            <h1 className="font-pixel text-2xl sm:text-3xl text-white mt-1">
              EMPIRES DS
            </h1>
          </div>

          <div className="flex flex-wrap items-center gap-2">
            <button
              onClick={onOpenLanLobby}
              className="px-3.5 py-2 text-xs font-semibold bg-emerald-700 hover:bg-emerald-600 text-white rounded-lg transition-colors flex items-center gap-1.5 whitespace-nowrap cursor-pointer"
            >
              <Wifi className="w-3.5 h-3.5" />
              <span>Multijugador LAN (DS)</span>
            </button>
            <button
              onClick={onOpenDsiModal}
              className="px-3.5 py-2 text-xs font-semibold bg-slate-800 hover:bg-slate-700 text-sky-300 border border-slate-700 rounded-lg transition-colors flex items-center gap-1.5 whitespace-nowrap cursor-pointer"
            >
              <Cpu className="w-3.5 h-3.5" />
              <span>Port DSi y GitHub</span>
            </button>
            {hasLocalSave && (
              <button
                onClick={onLoadLocalSave}
                className="px-3.5 py-2 text-xs font-semibold bg-slate-800 hover:bg-slate-700 text-slate-100 border border-slate-700 rounded-lg transition-colors flex items-center gap-1.5 whitespace-nowrap cursor-pointer"
                title={localSaveInfo || 'Cargar última partida guardada'}
              >
                <FolderOpen className="w-3.5 h-3.5 text-amber-400" />
                <span>Cargar</span>
              </button>
            )}
            <button
              onClick={() => fileInputRef.current?.click()}
              className="px-3.5 py-2 text-xs font-semibold bg-slate-800 hover:bg-slate-700 text-slate-200 border border-slate-700 rounded-lg transition-colors flex items-center gap-1.5 whitespace-nowrap cursor-pointer"
            >
              <Upload className="w-3.5 h-3.5 text-sky-400" />
              <span>Importar .json</span>
            </button>
            <input
              ref={fileInputRef}
              type="file"
              accept=".json,application/json"
              onChange={handleFileChange}
              className="hidden"
            />
          </div>
        </div>

        {/* Main Configuration Grid */}
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-6 mt-5">
          {/* Left: Player Civ & Screen Position */}
          <div className="lg:col-span-7 space-y-4">
            <div className="flex items-center justify-between">
              <h2 className="text-sm font-semibold text-slate-200">
                Tu Civilización (10 disponibles)
              </h2>
              <span className="text-xs text-slate-400">
                {selectedCiv.name} · {selectedCiv.styleTag}
              </span>
            </div>

            <div className="grid grid-cols-2 sm:grid-cols-5 gap-2">
              {CIV_LIST.map((civ) => {
                const active = civ.id === playerCiv;
                return (
                  <button
                    key={civ.id}
                    onClick={() => setPlayerCiv(civ.id)}
                    className={`p-2.5 rounded-lg border text-left transition-colors cursor-pointer ${
                      active
                        ? 'bg-blue-950/70 border-blue-400 text-white'
                        : 'bg-slate-950/60 border-slate-800 text-slate-300 hover:border-slate-700 hover:bg-slate-800/60'
                    }`}
                  >
                    <div className="flex items-center gap-2">
                      <span
                        className="w-5 h-5 rounded flex items-center justify-center text-[11px] font-bold text-white shrink-0"
                        style={{ backgroundColor: civ.emblemColor }}
                      >
                        {civ.emblemChar}
                      </span>
                      <span className="text-xs font-semibold truncate">{civ.name}</span>
                    </div>
                  </button>
                );
              })}
            </div>

            {/* Selected Civ Details */}
            <div className="bg-slate-950/70 border border-slate-800 rounded-lg p-4 space-y-2.5">
              <div className="flex items-center justify-between gap-2">
                <div className="flex items-center gap-2.5">
                  <span
                    className="w-7 h-7 rounded flex items-center justify-center text-xs font-bold text-white shrink-0"
                    style={{ backgroundColor: selectedCiv.emblemColor }}
                  >
                    {selectedCiv.emblemChar}
                  </span>
                  <div>
                    <div className="text-sm font-bold text-white">{selectedCiv.name}</div>
                    <div className="text-xs text-slate-400">{selectedCiv.styleTag}</div>
                  </div>
                </div>
                <div className="text-right">
                  <div className="text-[11px] text-amber-400 font-semibold">
                    Unidad única: {selectedCiv.uniqueUnitName}
                  </div>
                  <div className="text-[11px] text-slate-400">{selectedCiv.uniqueUnitDesc}</div>
                </div>
              </div>
              <div className="pt-2 border-t border-slate-800/80 space-y-1">
                {selectedCiv.bonuses.map((b, i) => (
                  <p key={i} className="text-xs text-slate-300">
                    • {b}
                  </p>
                ))}
              </div>
            </div>

            {/* Screen Layout Preference (Top vs Bottom) */}
            <div className="bg-slate-950/60 border border-slate-800 rounded-lg p-3.5 flex flex-col sm:flex-row sm:items-center justify-between gap-3">
              <div className="flex items-center gap-2">
                <Monitor className="w-4 h-4 text-sky-400 shrink-0" />
                <div>
                  <div className="text-xs font-semibold text-slate-200">
                    Pantalla donde se ve el Juego
                  </div>
                  <div className="text-[11px] text-slate-400">
                    También puedes intercambiarlas en cualquier momento durante la partida
                  </div>
                </div>
              </div>
              <div className="flex items-center gap-1 p-1 bg-slate-900 rounded-lg border border-slate-800 shrink-0">
                <button
                  onClick={() => onChangeDefaultGameScreen('top')}
                  className={`px-3 py-1.5 text-xs font-medium rounded-md transition-colors cursor-pointer ${
                    defaultGameScreen === 'top'
                      ? 'bg-blue-600 text-white'
                      : 'text-slate-400 hover:text-slate-200'
                  }`}
                >
                  Superior (DS)
                </button>
                <button
                  onClick={() => onChangeDefaultGameScreen('bottom')}
                  className={`px-3 py-1.5 text-xs font-medium rounded-md transition-colors cursor-pointer ${
                    defaultGameScreen === 'bottom'
                      ? 'bg-blue-600 text-white'
                      : 'text-slate-400 hover:text-slate-200'
                  }`}
                >
                  Inferior (Táctil)
                </button>
              </div>
            </div>

            {/* Controls Summary */}
            <div className="bg-slate-950/50 border border-slate-800/80 rounded-lg p-3 text-xs text-slate-400">
              <span className="text-slate-200 font-semibold">Controles DS (sin L ni R):</span> Arrastra clic izq. en la pantalla de juego para seleccionar, clic der. (o toque largo / botón ORDEN) para actuar, Cruceta / Flechas / WASD o minimapa para mover cámara, <span className="text-slate-200 font-semibold">X</span> para intercambiar pantallas arriba/abajo, y Y / A / B para accesos rápidos.
            </div>
          </div>

          {/* Right: Rivals Count, Rival Civs, Difficulty, Map, Treaty */}
          <div className="lg:col-span-5 space-y-3.5">
            {/* Number of Rivals */}
            <div>
              <label className="block text-xs font-semibold text-slate-300 mb-1.5 flex items-center gap-1.5">
                <Users className="w-3.5 h-3.5 text-amber-400" />
                <span>¿Contra cuántos rivales quieres jugar?</span>
              </label>
              <div className="grid grid-cols-3 gap-2">
                {[
                  { count: 0 as const, label: 'Nadie (Libre)' },
                  { count: 1 as const, label: '1 Rival' },
                  { count: 2 as const, label: '2 Rivales' },
                ].map((opt) => (
                  <button
                    key={opt.count}
                    onClick={() => setRivalCount(opt.count)}
                    className={`py-2 px-2 rounded-lg border text-xs font-semibold transition-colors cursor-pointer ${
                      rivalCount === opt.count
                        ? 'bg-blue-950/70 border-blue-400 text-white'
                        : 'bg-slate-950/60 border-slate-800 text-slate-300 hover:border-slate-700'
                    }`}
                  >
                    {opt.label}
                  </button>
                ))}
              </div>
            </div>

            {/* Rival Civs */}
            {rivalCount >= 1 && (
              <div className={`grid ${rivalCount === 2 ? 'grid-cols-2' : 'grid-cols-1'} gap-2`}>
                <div>
                  <label className="block text-[11px] font-semibold text-rose-400 mb-1">
                    Rival 1 (Rojo)
                  </label>
                  <select
                    value={aiCivMode}
                    onChange={(e) => setAiCivMode(e.target.value as CivId | 'random')}
                    className="w-full bg-slate-950 border border-slate-700 rounded-lg px-2.5 py-1.5 text-xs text-slate-100"
                  >
                    <option value="random">Aleatoria</option>
                    {CIV_LIST.map((c) => (
                      <option key={c.id} value={c.id}>
                        {c.name}
                      </option>
                    ))}
                  </select>
                </div>

                {rivalCount === 2 && (
                  <div>
                    <label className="block text-[11px] font-semibold text-purple-400 mb-1">
                      Rival 2 (Violeta)
                    </label>
                    <select
                      value={ai2CivMode}
                      onChange={(e) => setAi2CivMode(e.target.value as CivId | 'random')}
                      className="w-full bg-slate-950 border border-slate-700 rounded-lg px-2.5 py-1.5 text-xs text-slate-100"
                    >
                      <option value="random">Aleatoria</option>
                      {CIV_LIST.map((c) => (
                        <option key={c.id} value={c.id}>
                          {c.name}
                        </option>
                      ))}
                    </select>
                  </div>
                )}
              </div>
            )}

            {/* Difficulty */}
            {rivalCount > 0 && (
              <div>
                <label className="block text-xs font-semibold text-slate-300 mb-1.5">
                  Dificultad de la IA
                </label>
                <div className="grid grid-cols-2 gap-1.5">
                  {DIFFICULTIES.map((d) => (
                    <button
                      key={d.id}
                      onClick={() => setDifficulty(d.id)}
                      className={`p-2 rounded-lg border text-left transition-colors cursor-pointer ${
                        difficulty === d.id
                          ? 'bg-amber-950/60 border-amber-500 text-white'
                          : 'bg-slate-950/60 border-slate-800 text-slate-300 hover:border-slate-700'
                      }`}
                    >
                      <div className="text-xs font-semibold flex items-center gap-1.5">
                        <Swords className="w-3 h-3 text-amber-400" />
                        <span>{d.label}</span>
                      </div>
                      <div className="text-[11px] text-slate-400 leading-tight">{d.desc}</div>
                    </button>
                  ))}
                </div>
              </div>
            )}

            {/* Map Type */}
            <div>
              <label className="block text-xs font-semibold text-slate-300 mb-1.5">
                Tipo de Mapa Isométrico
              </label>
              <div className="grid grid-cols-1 gap-1.5">
                {MAPS.map((m) => (
                  <button
                    key={m.id}
                    onClick={() => setMapType(m.id)}
                    className={`px-3 py-1.5 rounded-lg border text-left transition-colors flex items-center justify-between cursor-pointer ${
                      mapType === m.id
                        ? 'bg-emerald-950/50 border-emerald-500 text-white'
                        : 'bg-slate-950/60 border-slate-800 text-slate-300 hover:border-slate-700'
                    }`}
                  >
                    <span className="text-xs font-semibold">{m.label}</span>
                    <span className="text-[11px] text-slate-400">{m.desc}</span>
                  </button>
                ))}
              </div>
            </div>

            {/* Peace Treaty */}
            {rivalCount > 0 && (
              <div>
                <label className="block text-xs font-semibold text-slate-300 mb-1.5 flex items-center gap-1.5">
                  <Shield className="w-3.5 h-3.5 text-sky-400" />
                  <span>Tratado de Paz / No Ataque</span>
                </label>
                <div className="grid grid-cols-3 gap-1.5">
                  {TREATIES.map((t) => (
                    <button
                      key={t.value}
                      onClick={() => setTreatySeconds(t.value)}
                      className={`px-2 py-1.5 rounded-lg border text-[11px] font-medium transition-colors whitespace-nowrap cursor-pointer ${
                        treatySeconds === t.value
                          ? 'bg-sky-950/70 border-sky-400 text-sky-100'
                          : 'bg-slate-950/60 border-slate-800 text-slate-400 hover:text-slate-200'
                      }`}
                    >
                      {t.label}
                    </button>
                  ))}
                </div>
              </div>
            )}

            {/* Start CTA */}
            <button
              onClick={handleStart}
              className="w-full py-3 px-4 bg-blue-600 hover:bg-blue-500 text-white font-semibold text-sm rounded-lg transition-colors flex items-center justify-center gap-2 shadow-lg cursor-pointer"
            >
              <Play className="w-4 h-4 fill-current" />
              <span>Comenzar Partida en DS</span>
            </button>

            {localSaveInfo && (
              <p className="text-[11px] text-slate-500 text-center">
                Guardado local: {localSaveInfo}
              </p>
            )}
          </div>
        </div>
      </div>
    </div>
  );
};
