import React, { useEffect, useState } from 'react';
import { CIV_LIST, CIVILIZATIONS } from '../game/civs';
import { CivId, MapType, TreatyDuration } from '../game/types';
import { RefreshCw, Users, Wifi, X } from 'lucide-react';

export interface LanRoomInfo {
  code: string;
  hostName: string;
  mapType: MapType;
  treatySeconds: TreatyDuration;
  status: 'waiting' | 'playing';
  players: Array<{
    role: 'host' | 'guest';
    name: string;
    civ: CivId;
    ready: boolean;
  }>;
}

interface LanLobbyModalProps {
  ws: WebSocket | null;
  connected: boolean;
  room: LanRoomInfo | null;
  role: 'host' | 'guest' | null;
  errorMsg: string | null;
  onCreateRoom: (name: string, civ: CivId, mapType: MapType, treatySeconds: TreatyDuration, code?: string) => void;
  onJoinRoom: (code: string, name: string, civ: CivId) => void;
  onUpdateLobby: (payload: { civ?: CivId; mapType?: MapType; treatySeconds?: TreatyDuration }) => void;
  onStartLanMatch: () => void;
  onLeaveRoom: () => void;
  onClose: () => void;
}

export const LanLobbyModal: React.FC<LanLobbyModalProps> = ({
  connected,
  room,
  role,
  errorMsg,
  onCreateRoom,
  onJoinRoom,
  onUpdateLobby,
  onStartLanMatch,
  onLeaveRoom,
  onClose,
}) => {
  const [playerName, setPlayerName] = useState('Comandante DS');
  const [myCiv, setMyCiv] = useState<CivId>('franks');
  const [mapType, setMapType] = useState<MapType>('continental');
  const [treaty, setTreaty] = useState<TreatyDuration>(0);
  const [joinCode, setJoinCode] = useState('');
  const [customCode, setCustomCode] = useState('');
  const [openRooms, setOpenRooms] = useState<LanRoomInfo[]>([]);

  const fetchRooms = async () => {
    try {
      const res = await fetch('/api/rooms');
      if (res.ok) {
        const data = (await res.json()) as { rooms: LanRoomInfo[] };
        setOpenRooms(data.rooms || []);
      }
    } catch {
      // ignore fetch errors
    }
  };

  useEffect(() => {
    fetchRooms();
    const timer = window.setInterval(fetchRooms, 3000);
    return () => clearInterval(timer);
  }, []);

  return (
    <div className="fixed inset-0 z-50 bg-slate-950/85 backdrop-blur-sm flex items-center justify-center p-4">
      <div className="w-full max-w-2xl bg-slate-900 border border-slate-700 rounded-xl p-6 shadow-2xl space-y-4">
        <div className="flex items-center justify-between border-b border-slate-800 pb-3">
          <div className="flex items-center gap-2">
            <Wifi className={`w-5 h-5 ${connected ? 'text-emerald-400' : 'text-amber-400'}`} />
            <h2 className="text-base font-bold text-white">
              Multijugador LAN (DS contra DS)
            </h2>
          </div>
          <button
            onClick={() => {
              if (room) onLeaveRoom();
              onClose();
            }}
            className="p-1.5 rounded-lg bg-slate-800 hover:bg-slate-700 text-slate-300 cursor-pointer"
          >
            <X className="w-4 h-4" />
          </button>
        </div>

        {errorMsg && (
          <div className="bg-rose-950/70 border border-rose-500 text-rose-200 text-xs px-3 py-2 rounded-lg">
            {errorMsg}
          </div>
        )}

        {!room ? (
          <div className="grid grid-cols-1 md:grid-cols-2 gap-4">
            {/* Create Room */}
            <div className="bg-slate-950/70 border border-slate-800 rounded-lg p-4 space-y-3">
              <h3 className="text-sm font-semibold text-blue-400">Crear Sala LAN</h3>
              <div>
                <label className="block text-[11px] text-slate-400 mb-1">Tu nombre</label>
                <input
                  value={playerName}
                  onChange={(e) => setPlayerName(e.target.value)}
                  maxLength={16}
                  className="w-full bg-slate-900 border border-slate-700 rounded px-2.5 py-1.5 text-xs text-white"
                />
              </div>
              <div>
                <label className="block text-[11px] text-slate-400 mb-1">Tu Civilización</label>
                <select
                  value={myCiv}
                  onChange={(e) => setMyCiv(e.target.value as CivId)}
                  className="w-full bg-slate-900 border border-slate-700 rounded px-2.5 py-1.5 text-xs text-white"
                >
                  {CIV_LIST.map((c) => (
                    <option key={c.id} value={c.id}>
                      {c.name} ({c.uniqueUnitName})
                    </option>
                  ))}
                </select>
              </div>
              <div className="grid grid-cols-2 gap-2">
                <div>
                  <label className="block text-[11px] text-slate-400 mb-1">Mapa</label>
                  <select
                    value={mapType}
                    onChange={(e) => setMapType(e.target.value as MapType)}
                    className="w-full bg-slate-900 border border-slate-700 rounded px-2 py-1.5 text-xs text-white"
                  >
                    <option value="continental">Continental</option>
                    <option value="islands">Islas y Costa</option>
                    <option value="mountain_pass">Paso Montaña</option>
                    <option value="snow">Tundra Nevada</option>
                  </select>
                </div>
                <div>
                  <label className="block text-[11px] text-slate-400 mb-1">Tratado Paz</label>
                  <select
                    value={treaty}
                    onChange={(e) => setTreaty(Number(e.target.value) as TreatyDuration)}
                    className="w-full bg-slate-900 border border-slate-700 rounded px-2 py-1.5 text-xs text-white"
                  >
                    <option value={0}>Sin tratado</option>
                    <option value={120}>2 min</option>
                    <option value={600}>10 min</option>
                    <option value={1800}>30 min</option>
                    <option value={3600}>60 min</option>
                  </select>
                </div>
              </div>
              <div>
                <label className="block text-[11px] text-slate-400 mb-1">Código de sala (opcional)</label>
                <input
                  value={customCode}
                  onChange={(e) => setCustomCode(e.target.value.toUpperCase())}
                  placeholder="Automático (ej. 4829)"
                  maxLength={6}
                  className="w-full bg-slate-900 border border-slate-700 rounded px-2.5 py-1.5 text-xs text-white font-mono-num"
                />
              </div>
              <button
                disabled={!connected}
                onClick={() => onCreateRoom(playerName || 'DS Anfitrión', myCiv, mapType, treaty, customCode || undefined)}
                className="w-full py-2 bg-blue-600 hover:bg-blue-500 disabled:opacity-50 text-white text-xs font-semibold rounded-lg cursor-pointer"
              >
                Abrir Sala LAN
              </button>
            </div>

            {/* Join Room */}
            <div className="bg-slate-950/70 border border-slate-800 rounded-lg p-4 space-y-3 flex flex-col">
              <div className="flex items-center justify-between">
                <h3 className="text-sm font-semibold text-emerald-400">Unirse a Sala LAN</h3>
                <button
                  onClick={fetchRooms}
                  className="text-xs text-slate-400 hover:text-white flex items-center gap-1 cursor-pointer"
                >
                  <RefreshCw className="w-3 h-3" />
                  <span>Buscar</span>
                </button>
              </div>
              <div className="flex gap-2">
                <input
                  value={joinCode}
                  onChange={(e) => setJoinCode(e.target.value.toUpperCase())}
                  placeholder="Código sala (ej. 4829)"
                  maxLength={8}
                  className="flex-1 bg-slate-900 border border-slate-700 rounded px-2.5 py-1.5 text-xs text-white font-mono-num"
                />
                <button
                  disabled={!connected || !joinCode.trim()}
                  onClick={() => onJoinRoom(joinCode.trim(), playerName || 'DS Invitado', myCiv)}
                  className="px-3 py-1.5 bg-emerald-600 hover:bg-emerald-500 disabled:opacity-50 text-white text-xs font-semibold rounded cursor-pointer"
                >
                  Unirse
                </button>
              </div>

              <div className="flex-1 space-y-1.5 overflow-y-auto max-h-44 pt-1">
                <p className="text-[11px] text-slate-400">Salas activas en tu red:</p>
                {openRooms.length === 0 ? (
                  <p className="text-xs text-slate-500 italic py-4 text-center">
                    No hay salas esperando. Abre una o introduce un código.
                  </p>
                ) : (
                  openRooms.map((r) => (
                    <button
                      key={r.code}
                      onClick={() => onJoinRoom(r.code, playerName || 'DS Invitado', myCiv)}
                      className="w-full p-2 bg-slate-900 hover:bg-slate-800 border border-slate-800 rounded flex items-center justify-between text-left cursor-pointer"
                    >
                      <div>
                        <div className="text-xs font-bold text-white font-mono-num">
                          Sala {r.code} · {r.hostName}
                        </div>
                        <div className="text-[11px] text-slate-400">
                          {r.mapType} · {r.players.length}/2 jugadores
                        </div>
                      </div>
                      <span className="text-xs text-emerald-400 font-semibold">Entrar</span>
                    </button>
                  ))
                )}
              </div>
            </div>
          </div>
        ) : (
          /* Inside Lobby */
          <div className="bg-slate-950/70 border border-slate-800 rounded-lg p-4 space-y-4">
            <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800 pb-3">
              <div>
                <div className="text-xs text-slate-400">Código de Sala LAN (compártelo con el otro dispositivo DS):</div>
                <div className="font-pixel text-xl text-amber-400 tracking-widest mt-0.5">{room.code}</div>
              </div>
              <div className="text-right text-xs text-slate-300">
                <div>Mapa: <span className="text-white font-semibold">{room.mapType}</span></div>
                <div>Tratado: <span className="text-sky-400 font-semibold">{room.treatySeconds ? `${Math.round(room.treatySeconds / 60)} min` : 'No'}</span></div>
              </div>
            </div>

            <div className="grid grid-cols-1 sm:grid-cols-2 gap-3">
              {room.players.map((pl) => {
                const isMe = pl.role === role;
                return (
                  <div
                    key={pl.role}
                    className={`p-3 rounded-lg border ${
                      pl.role === 'host' ? 'border-blue-500/50 bg-blue-950/30' : 'border-rose-500/50 bg-rose-950/30'
                    }`}
                  >
                    <div className="flex items-center justify-between text-xs font-semibold text-white">
                      <span className="flex items-center gap-1.5">
                        <Users className="w-3.5 h-3.5" />
                        <span>{pl.name} {isMe ? '(Tú)' : ''}</span>
                      </span>
                      <span className="text-[11px] text-slate-300">
                        {pl.role === 'host' ? 'Anfitrión P1' : 'Invitado P2'}
                      </span>
                    </div>
                    {isMe ? (
                      <select
                        value={pl.civ}
                        onChange={(e) => onUpdateLobby({ civ: e.target.value as CivId })}
                        className="mt-2 w-full bg-slate-900 border border-slate-700 rounded px-2 py-1 text-xs text-white"
                      >
                        {CIV_LIST.map((c) => (
                          <option key={c.id} value={c.id}>
                            {c.name} ({c.uniqueUnitName})
                          </option>
                        ))}
                      </select>
                    ) : (
                      <div className="mt-2 text-xs text-slate-300">
                        Civ: <span className="text-white font-semibold">{CIVILIZATIONS[pl.civ]?.name || pl.civ}</span>
                      </div>
                    )}
                  </div>
                );
              })}

              {room.players.length < 2 && (
                <div className="p-3 rounded-lg border border-dashed border-slate-700 flex items-center justify-center text-xs text-slate-400">
                  Esperando conexión del segundo DS en sala {room.code}...
                </div>
              )}
            </div>

            <div className="flex items-center justify-between pt-2">
              <button
                onClick={onLeaveRoom}
                className="px-3 py-2 bg-slate-800 hover:bg-slate-700 text-slate-200 text-xs font-semibold rounded-lg cursor-pointer"
              >
                Salir de sala
              </button>

              {role === 'host' ? (
                <button
                  disabled={room.players.length < 2}
                  onClick={onStartLanMatch}
                  className="px-5 py-2 bg-blue-600 hover:bg-blue-500 disabled:opacity-40 text-white text-xs font-semibold rounded-lg cursor-pointer"
                >
                  {room.players.length < 2 ? 'Esperando rival DS...' : 'Iniciar Duelo LAN'}
                </button>
              ) : (
                <span className="text-xs text-amber-300">
                  Conectado. Esperando a que el anfitrión inicie la partida...
                </span>
              )}
            </div>
          </div>
        )}
      </div>
    </div>
  );
};
