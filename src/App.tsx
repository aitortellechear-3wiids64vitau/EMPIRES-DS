import { useEffect, useRef, useState } from 'react';
import { DsiGitHubModal } from './components/DsiGitHubModal';
import { LanLobbyModal, LanRoomInfo } from './components/LanLobbyModal';
import { MainMenu } from './components/MainMenu';
import { LanSession, NintendoDS } from './components/NintendoDS';
import { deserializeGameState } from './game/engine';
import { createInitialGameState } from './game/mapGen';
import { CivId, GameConfig, GameState, MapType, TreatyDuration } from './game/types';

const STORAGE_KEY = 'empires_ds_save_v1';
const STORAGE_INFO_KEY = 'empires_ds_save_info_v1';

export default function App() {
  const [gameState, setGameState] = useState<GameState | null>(null);
  const [lastConfig, setLastConfig] = useState<GameConfig | null>(null);
  const [defaultGameScreen, setDefaultGameScreen] = useState<'top' | 'bottom'>('top');
  const [dsiModalOpen, setDsiModalOpen] = useState(false);

  // LAN WebSocket State
  const [lanModalOpen, setLanModalOpen] = useState(false);
  const [wsConnected, setWsConnected] = useState(false);
  const [lanRoom, setLanRoom] = useState<LanRoomInfo | null>(null);
  const [lanRole, setLanRole] = useState<'host' | 'guest' | null>(null);
  const [lanError, setLanError] = useState<string | null>(null);
  const [lanSession, setLanSession] = useState<LanSession | null>(null);
  const wsRef = useRef<WebSocket | null>(null);

  const [saveInfo, setSaveInfo] = useState<string | null>(() => {
    try {
      return localStorage.getItem(STORAGE_INFO_KEY);
    } catch {
      return null;
    }
  });
  const [hasLocalSave, setHasLocalSave] = useState<boolean>(() => {
    try {
      return Boolean(localStorage.getItem(STORAGE_KEY));
    } catch {
      return false;
    }
  });
  const [loadError, setLoadError] = useState<string | null>(null);

  // Connect WebSocket when LAN Lobby opens
  useEffect(() => {
    if (!lanModalOpen && !lanSession) return;
    if (wsRef.current && wsRef.current.readyState <= WebSocket.OPEN) return;

    const proto = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    const ws = new WebSocket(`${proto}//${window.location.host}/ws`);
    wsRef.current = ws;

    ws.onopen = () => {
      setWsConnected(true);
      setLanError(null);
    };
    ws.onclose = () => {
      setWsConnected(false);
    };
    ws.onerror = () => {
      setLanError('No se pudo conectar con el servidor LAN.');
    };
    ws.onmessage = (ev) => {
      let msg: Record<string, unknown>;
      try {
        msg = JSON.parse(String(ev.data)) as Record<string, unknown>;
      } catch {
        return;
      }

      if (msg.type === 'error') {
        setLanError(String(msg.message || 'Error de sala'));
      } else if (msg.type === 'room_joined') {
        setLanError(null);
        setLanRole(msg.role as 'host' | 'guest');
        setLanRoom(msg.room as LanRoomInfo);
      } else if (msg.type === 'room_update') {
        setLanRoom(msg.room as LanRoomInfo);
      } else if (msg.type === 'room_closed') {
        setLanRoom(null);
        setLanRole(null);
        setLanError(String(msg.reason || 'Sala cerrada.'));
      } else if (msg.type === 'game_start') {
        const init = msg.initialState as GameState;
        setLanModalOpen(false);
        setLanRole((prevRole) => {
          setLanRoom((prevRoom) => {
            if (prevRole && prevRoom) {
              setLanSession({ ws, role: prevRole, roomCode: prevRoom.code });
            }
            return prevRoom;
          });
          return prevRole;
        });
        setGameState(init);
      }
    };
  }, [lanModalOpen, lanSession]);

  const handleCreateRoom = (
    name: string,
    civ: CivId,
    mapType: MapType,
    treatySeconds: TreatyDuration,
    code?: string
  ) => {
    wsRef.current?.send(JSON.stringify({ type: 'create_room', name, civ, mapType, treatySeconds, code }));
  };

  const handleJoinRoom = (code: string, name: string, civ: CivId) => {
    wsRef.current?.send(JSON.stringify({ type: 'join_room', code, name, civ }));
  };

  const handleUpdateLobby = (payload: { civ?: CivId; mapType?: MapType; treatySeconds?: TreatyDuration }) => {
    wsRef.current?.send(JSON.stringify({ type: 'update_lobby', ...payload }));
  };

  const handleLeaveRoom = () => {
    wsRef.current?.send(JSON.stringify({ type: 'leave_room' }));
    setLanRoom(null);
    setLanRole(null);
    setLanSession(null);
  };

  const handleStartLanMatch = () => {
    if (!lanRoom || lanRoom.players.length < 2 || !wsRef.current) return;
    const hostP = lanRoom.players.find((p) => p.role === 'host')!;
    const guestP = lanRoom.players.find((p) => p.role === 'guest')!;
    const cfg: GameConfig = {
      rivalCount: 1,
      playerCiv: hostP.civ,
      aiCiv: guestP.civ,
      ai2Civ: guestP.civ,
      difficulty: 'normal',
      mapType: lanRoom.mapType,
      treatySeconds: lanRoom.treatySeconds,
      isMultiplayer: true,
    };
    const initial = createInitialGameState(cfg);
    wsRef.current.send(JSON.stringify({ type: 'start_game', initialState: initial }));
  };

  const handleStartGame = (config: GameConfig) => {
    setLoadError(null);
    setLanSession(null);
    setLastConfig(config);
    setGameState(createInitialGameState(config));
  };

  const handleSaveLocal = (json: string, summary: string) => {
    try {
      localStorage.setItem(STORAGE_KEY, json);
      localStorage.setItem(STORAGE_INFO_KEY, summary);
      setHasLocalSave(true);
      setSaveInfo(summary);
    } catch {
      setLoadError('No se pudo guardar en el almacenamiento local.');
    }
  };

  const handleLoadLocal = () => {
    try {
      const raw = localStorage.getItem(STORAGE_KEY);
      if (!raw) {
        setLoadError('No hay ninguna partida guardada.');
        return;
      }
      const parsed = deserializeGameState(raw);
      if (!parsed) {
        setLoadError('El archivo de guardado local está dañado.');
        return;
      }
      setLoadError(null);
      setLanSession(null);
      setLastConfig(parsed.config);
      setGameState(parsed);
    } catch {
      setLoadError('Error al leer la partida guardada.');
    }
  };

  const handleImportJson = (json: string) => {
    const parsed = deserializeGameState(json);
    if (!parsed) {
      setLoadError('El archivo .json no es una partida válida de Empires DS.');
      return;
    }
    setLoadError(null);
    setLanSession(null);
    setLastConfig(parsed.config);
    setGameState(parsed);
  };

  const handleExitToMenu = () => {
    if (lanSession) {
      handleLeaveRoom();
    }
    setGameState(null);
  };

  const handleRestartSame = () => {
    if (!lastConfig) {
      setGameState(null);
      return;
    }
    setGameState(createInitialGameState(lastConfig));
  };

  if (gameState) {
    return (
      <NintendoDS
        initialState={gameState}
        initialGameScreen={defaultGameScreen}
        lanSession={lanSession}
        onSaveLocal={handleSaveLocal}
        onLoadLocal={handleLoadLocal}
        onImportJson={handleImportJson}
        onExitToMenu={handleExitToMenu}
        onRestartSameConfig={handleRestartSame}
      />
    );
  }

  return (
    <>
      {loadError && (
        <div className="fixed top-4 right-4 z-50 bg-rose-950 border border-rose-500 text-rose-100 text-xs px-4 py-2.5 rounded-lg shadow-lg">
          {loadError}
        </div>
      )}
      <MainMenu
        hasLocalSave={hasLocalSave}
        localSaveInfo={saveInfo}
        defaultGameScreen={defaultGameScreen}
        onChangeDefaultGameScreen={setDefaultGameScreen}
        onStartGame={handleStartGame}
        onLoadLocalSave={handleLoadLocal}
        onImportJsonSave={handleImportJson}
        onOpenLanLobby={() => {
          setLanError(null);
          setLanModalOpen(true);
        }}
        onOpenDsiModal={() => setDsiModalOpen(true)}
      />

      {lanModalOpen && (
        <LanLobbyModal
          ws={wsRef.current}
          connected={wsConnected}
          room={lanRoom}
          role={lanRole}
          errorMsg={lanError}
          onCreateRoom={handleCreateRoom}
          onJoinRoom={handleJoinRoom}
          onUpdateLobby={handleUpdateLobby}
          onStartLanMatch={handleStartLanMatch}
          onLeaveRoom={handleLeaveRoom}
          onClose={() => setLanModalOpen(false)}
        />
      )}

      {dsiModalOpen && <DsiGitHubModal onClose={() => setDsiModalOpen(false)} />}
    </>
  );
}
