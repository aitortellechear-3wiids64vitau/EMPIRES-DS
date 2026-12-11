import React, { useEffect, useRef, useState } from 'react';
import { sfx } from '../game/audio';
import { updateAI } from '../game/ai';
import { CIVILIZATIONS } from '../game/civs';
import { AGE_NAMES, BUILD_MENU_ORDER, BUILDING_DATA, getAdjustedBuildingCost } from '../game/data';
import {
  addNotification,
  applyRemoteCommand,
  canAfford,
  canPlaceBuilding,
  cancelProduction,
  getFogLevel,
  getPlayerState,
  issueMoveCommand,
  issueSmartRightClick,
  placeBuildingOrder,
  queueProduction,
  serializeGameState,
  updateGameState,
} from '../game/engine';
import {
  DS_H,
  DS_W,
  UIRuntimeState,
  getBottomTouchButtons,
  minimapPixelToWorld,
  renderGameWorldScreen,
  renderHudScreen,
} from '../game/renderer';
import { TILE_H, TILE_W, isoToWorld, worldToIso } from '../game/sprites';
import {
  BuildingType,
  FactionOwner,
  GameState,
  RemoteCommand,
  Stance,
  TechId,
  TopScreenButton,
  UnitType,
} from '../game/types';
import {
  ArrowDown,
  ArrowLeft,
  ArrowRight,
  ArrowUp,
  ArrowUpDown,
  Download,
  Home,
  Pause,
  Play,
  RotateCcw,
  Save,
  Upload,
  Volume2,
  VolumeX,
} from 'lucide-react';

export interface LanSession {
  ws: WebSocket;
  role: 'host' | 'guest';
  roomCode: string;
}

interface NintendoDSProps {
  initialState: GameState;
  initialGameScreen: 'top' | 'bottom';
  lanSession: LanSession | null;
  onSaveLocal: (json: string, summary: string) => void;
  onLoadLocal: () => void;
  onImportJson: (json: string) => void;
  onExitToMenu: () => void;
  onRestartSameConfig: () => void;
}

export const NintendoDS: React.FC<NintendoDSProps> = ({
  initialState,
  initialGameScreen,
  lanSession,
  onSaveLocal,
  onLoadLocal,
  onImportJson,
  onExitToMenu,
  onRestartSameConfig,
}) => {
  const topCanvasRef = useRef<HTMLCanvasElement>(null);
  const bottomCanvasRef = useRef<HTMLCanvasElement>(null);
  const fileInputRef = useRef<HTMLInputElement>(null);

  const perspectiveOwner: FactionOwner = lanSession?.role === 'guest' ? 'ai' : 'player';
  const stateRef = useRef<GameState>(initialState);
  const [gameScreen, setGameScreen] = useState<'top' | 'bottom'>(initialGameScreen);
  const gameScreenRef = useRef<'top' | 'bottom'>(initialGameScreen);

  const uiRef = useRef<UIRuntimeState>({
    perspectiveOwner,
    selectedUnitIds: [],
    selectedBuildingId: null,
    buildModeType: null,
    buildPaletteOpen: false,
    touchActionMode: 'smart',
    dragBox: null,
    hoverWorld: null,
    speedMultiplier: 1,
    paused: false,
    hoveredInfoText: null,
  });

  const hudButtonsRef = useRef<TopScreenButton[]>([]);
  const keysPressedRef = useRef<Set<string>>(new Set());
  const dpadDirRef = useRef<{ dx: number; dy: number }>({ dx: 0, dy: 0 });
  const edgePanRef = useRef<{ dx: number; dy: number }>({ dx: 0, dy: 0 });
  const minimapDraggingRef = useRef(false);
  const middlePanRef = useRef<{ active: boolean; lastX: number; lastY: number }>({
    active: false,
    lastX: 0,
    lastY: 0,
  });
  const leftDragStartRef = useRef<{ x: number; y: number; active: boolean }>({ x: 0, y: 0, active: false });
  const longPressTimerRef = useRef<number | null>(null);
  const longPressTriggeredRef = useRef(false);
  const lastClickRef = useRef<{ time: number; unitId: number | null }>({ time: 0, unitId: null });
  const idleVillCycleRef = useRef(0);

  const [scale, setScale] = useState<2 | 2.5>(() =>
    typeof window !== 'undefined' && window.innerHeight < 900 ? 2 : 2.5
  );
  const [speed, setSpeed] = useState<number>(1);
  const [paused, setPaused] = useState<boolean>(false);
  const [muted, setMuted] = useState<boolean>(sfx.muted);
  const [winnerInfo, setWinnerInfo] = useState<{
    winner: string;
    isSelfWin: boolean;
    reason: string;
    score: number;
    kills: number;
    losses: number;
    time: number;
  } | null>(null);
  const [saveToast, setSaveToast] = useState<string | null>(null);

  useEffect(() => {
    gameScreenRef.current = gameScreen;
  }, [gameScreen]);

  // Sync initialState when match starts or loads
  useEffect(() => {
    const st = initialState;
    if (lanSession?.role === 'guest') {
      const guestTC = st.buildings.find((b) => b.owner === 'ai' && b.type === 'town_center');
      if (guestTC) {
        st.cameraX = guestTC.tx + 1;
        st.cameraY = guestTC.ty + 1;
      }
    }
    stateRef.current = st;
    uiRef.current.perspectiveOwner = lanSession?.role === 'guest' ? 'ai' : 'player';
    uiRef.current.selectedUnitIds = [];
    uiRef.current.selectedBuildingId = null;
    uiRef.current.buildModeType = null;
    uiRef.current.buildPaletteOpen = false;
    setWinnerInfo(null);
  }, [initialState, lanSession]);

  const showToast = (msg: string) => {
    setSaveToast(msg);
    window.setTimeout(() => setSaveToast(null), 2400);
  };

  // LAN WebSocket Messaging Listener
  useEffect(() => {
    if (!lanSession) return;
    const { ws, role } = lanSession;

    const onMessage = (ev: MessageEvent) => {
      let msg: Record<string, unknown>;
      try {
        msg = JSON.parse(String(ev.data)) as Record<string, unknown>;
      } catch {
        return;
      }

      if (msg.type === 'remote_cmd' && role === 'host') {
        applyRemoteCommand(stateRef.current, 'ai', msg.cmd as RemoteCommand);
      } else if (msg.type === 'sync_state' && role === 'guest') {
        const snap = msg.snapshot as {
          fogAI: number[];
          resources: GameState['resources'];
          buildings: GameState['buildings'];
          units: GameState['units'];
          projectiles: GameState['projectiles'];
          particles: GameState['particles'];
          notifications: GameState['notifications'];
          player: GameState['player'];
          ai: GameState['ai'];
          elapsedTime: number;
          treatyRemaining: number;
          winner: GameState['winner'];
          winReason: GameState['winReason'];
        };
        const st = stateRef.current;
        if (snap.fogAI && snap.fogAI.length === st.tiles.length) {
          for (let i = 0; i < st.tiles.length; i++) {
            st.tiles[i].fogAI = snap.fogAI[i];
          }
        }
        st.resources = snap.resources;
        st.buildings = snap.buildings;
        st.units = snap.units;
        st.projectiles = snap.projectiles;
        st.particles = snap.particles;
        st.notifications = snap.notifications;
        st.player = snap.player;
        st.ai = snap.ai;
        st.elapsedTime = snap.elapsedTime;
        st.treatyRemaining = snap.treatyRemaining;
        st.winner = snap.winner;
        st.winReason = snap.winReason;
      } else if (msg.type === 'opponent_left' || msg.type === 'room_closed') {
        addNotification(stateRef.current, 'El rival DS se ha desconectado.', '#F87171', 6);
      }
    };

    ws.addEventListener('message', onMessage);
    return () => ws.removeEventListener('message', onMessage);
  }, [lanSession]);

  const sendLanCmd = (cmd: RemoteCommand) => {
    if (lanSession?.role === 'guest' && lanSession.ws.readyState === WebSocket.OPEN) {
      lanSession.ws.send(JSON.stringify({ type: 'player_cmd', cmd }));
    }
  };

  // Camera helpers
  const clampCamera = (state: GameState) => {
    state.cameraX = Math.max(2, Math.min(state.mapSize - 2, state.cameraX));
    state.cameraY = Math.max(2, Math.min(state.mapSize - 2, state.cameraY));
  };

  const panCameraIso = (isoDx: number, isoDy: number) => {
    const state = stateRef.current;
    state.cameraX += isoDx + isoDy;
    state.cameraY += isoDy - isoDx;
    clampCamera(state);
  };

  const selectIdleVillager = () => {
    const state = stateRef.current;
    const own = uiRef.current.perspectiveOwner;
    const idles = state.units.filter((u) => u.owner === own && u.type === 'villager' && u.task === 'idle');
    if (idles.length === 0) {
      addNotification(state, 'No hay aldeanos inactivos.', '#94A3B8', 2);
      sfx.error();
      return;
    }
    const idx = idleVillCycleRef.current % idles.length;
    idleVillCycleRef.current++;
    const v = idles[idx];
    uiRef.current.selectedUnitIds = [v.id];
    uiRef.current.selectedBuildingId = null;
    state.cameraX = v.x;
    state.cameraY = v.y;
    sfx.click();
  };

  const selectTownCenter = () => {
    const state = stateRef.current;
    const own = uiRef.current.perspectiveOwner;
    const tc = state.buildings.find((b) => b.owner === own && b.type === 'town_center' && b.hp > 0);
    if (!tc) {
      sfx.error();
      return;
    }
    uiRef.current.selectedBuildingId = tc.id;
    uiRef.current.selectedUnitIds = [];
    uiRef.current.buildModeType = null;
    state.cameraX = tc.tx + 1;
    state.cameraY = tc.ty + 1;
    sfx.click();
  };

  const enterBuildMode = (bType: BuildingType) => {
    const state = stateRef.current;
    const own = uiRef.current.perspectiveOwner;
    const p = getPlayerState(state, own);
    const cost = getAdjustedBuildingCost(bType, p.civ);
    if (p.age < BUILDING_DATA[bType].minAge) {
      addNotification(state, `Requiere ${AGE_NAMES[BUILDING_DATA[bType].minAge]}`, '#F87171', 2.5);
      sfx.error();
      return;
    }
    if (!canAfford(p.resources, cost)) {
      addNotification(state, 'Recursos insuficientes.', '#F87171', 2.5);
      sfx.error();
      return;
    }
    uiRef.current.buildModeType = bType;
    uiRef.current.buildPaletteOpen = false;
    sfx.click();
  };

  const setSelectedStance = (stance: Stance) => {
    const state = stateRef.current;
    const own = uiRef.current.perspectiveOwner;
    const ids = uiRef.current.selectedUnitIds;
    if (lanSession?.role === 'guest') {
      sendLanCmd({ type: 'set_stance', unitIds: ids, stance });
    } else {
      for (const u of state.units) {
        if (ids.includes(u.id) && u.owner === own) u.stance = stance;
      }
    }
    sfx.click();
  };

  const assignControlGroup = (g: number) => {
    const state = stateRef.current;
    const own = uiRef.current.perspectiveOwner;
    const ids = uiRef.current.selectedUnitIds;
    if (ids.length === 0) return;
    for (const u of state.units) {
      if (u.owner === own) {
        if (ids.includes(u.id)) u.controlGroup = g;
        else if (u.controlGroup === g) u.controlGroup = null;
      }
    }
    addNotification(state, `Grupo ${g} asignado (${ids.length} uds)`, '#FBBF24', 2);
    sfx.click();
  };

  const recallControlGroup = (g: number) => {
    const state = stateRef.current;
    const own = uiRef.current.perspectiveOwner;
    const grpUnits = state.units.filter((u) => u.owner === own && u.controlGroup === g && u.hp > 0);
    if (grpUnits.length === 0) return;
    uiRef.current.selectedUnitIds = grpUnits.map((u) => u.id);
    uiRef.current.selectedBuildingId = null;
    state.cameraX = grpUnits[0].x;
    state.cameraY = grpUnits[0].y;
    sfx.click();
  };

  const handleQueueProduction = (buildingId: number, kind: 'unit' | 'tech', id: UnitType | TechId) => {
    if (lanSession?.role === 'guest') {
      sendLanCmd({ type: 'queue_prod', buildingId, kind, id });
    } else {
      queueProduction(stateRef.current, buildingId, kind, id);
    }
  };

  const handleCancelProduction = (buildingId: number, idx: number) => {
    if (lanSession?.role === 'guest') {
      sendLanCmd({ type: 'cancel_prod', buildingId, idx });
    } else {
      cancelProduction(stateRef.current, buildingId, idx);
    }
  };

  // Keyboard Controls
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.target instanceof HTMLInputElement || e.target instanceof HTMLSelectElement) return;
      keysPressedRef.current.add(e.key.toLowerCase());

      if (e.key === 'Escape') {
        uiRef.current.buildModeType = null;
        uiRef.current.buildPaletteOpen = false;
        uiRef.current.touchActionMode = 'smart';
      } else if (e.key === ' ') {
        e.preventDefault();
        if (!lanSession) {
          setPaused((prev) => {
            uiRef.current.paused = !prev;
            return !prev;
          });
        }
      } else if (e.key.toLowerCase() === 'r') {
        selectTownCenter();
      } else if (e.key.toLowerCase() === 'v') {
        selectIdleVillager();
      } else if (e.key.toLowerCase() === 'x') {
        toggleScreens();
      } else if (e.key === '1' || e.key === '2' || e.key === '3') {
        const g = Number(e.key);
        if (e.ctrlKey || e.metaKey) {
          e.preventDefault();
          assignControlGroup(g);
        } else {
          recallControlGroup(g);
        }
      }
    };
    const onKeyUp = (e: KeyboardEvent) => {
      keysPressedRef.current.delete(e.key.toLowerCase());
    };
    window.addEventListener('keydown', onKeyDown);
    window.addEventListener('keyup', onKeyUp);
    return () => {
      window.removeEventListener('keydown', onKeyDown);
      window.removeEventListener('keyup', onKeyUp);
    };
  }, [lanSession]);

  // Main 60fps Loop
  useEffect(() => {
    let rafId = 0;
    let lastTime = performance.now();
    let syncTimer = 0;

    const tick = (now: number) => {
      const rawDt = Math.min(0.05, (now - lastTime) / 1000);
      lastTime = now;

      const state = stateRef.current;
      const ui = uiRef.current;

      const keys = keysPressedRef.current;
      let kx = dpadDirRef.current.dx + edgePanRef.current.dx;
      let ky = dpadDirRef.current.dy + edgePanRef.current.dy;
      if (keys.has('arrowleft') || keys.has('a')) kx -= 1;
      if (keys.has('arrowright') || keys.has('d')) kx += 1;
      if (keys.has('arrowup') || keys.has('w')) ky -= 1;
      if (keys.has('arrowdown') || keys.has('s')) ky += 1;
      if (kx !== 0 || ky !== 0) {
        const camSpd = 12 * rawDt;
        panCameraIso(kx * camSpd, ky * camSpd);
      }

      // Host or Solo simulates world
      const isGuest = lanSession?.role === 'guest';
      if (!isGuest && !ui.paused && !state.winner) {
        const simDt = rawDt * ui.speedMultiplier;
        updateGameState(state, simDt);
        updateAI(state, simDt);
      }

      // Host broadcasts authoritative state snapshot at ~9Hz
      if (lanSession?.role === 'host' && lanSession.ws.readyState === WebSocket.OPEN) {
        syncTimer += rawDt;
        if (syncTimer >= 0.11) {
          syncTimer = 0;
          lanSession.ws.send(
            JSON.stringify({
              type: 'sync_state',
              snapshot: {
                fogAI: state.tiles.map((t) => t.fogAI),
                resources: state.resources,
                buildings: state.buildings,
                units: state.units,
                projectiles: state.projectiles,
                particles: state.particles,
                notifications: state.notifications,
                player: state.player,
                ai: state.ai,
                elapsedTime: state.elapsedTime,
                treatyRemaining: state.treatyRemaining,
                winner: state.winner,
                winReason: state.winReason,
              },
            })
          );
        }
      }

      if (state.winner && !winnerInfo) {
        const myP = getPlayerState(state, ui.perspectiveOwner);
        const isSelfWin = state.winner === ui.perspectiveOwner;
        setWinnerInfo({
          winner: state.winner,
          isSelfWin,
          reason: isSelfWin
            ? '¡Has derrotado a tus rivales en el campo de batalla!'
            : state.winReason || 'Tus fuerzas han caído.',
          score: myP.score,
          kills: myP.kills,
          losses: myP.losses,
          time: state.elapsedTime,
        });
      }

      ui.selectedUnitIds = ui.selectedUnitIds.filter((id) =>
        state.units.some((u) => u.id === id && u.hp > 0)
      );
      if (
        ui.selectedBuildingId &&
        !state.buildings.some((b) => b.id === ui.selectedBuildingId && b.hp > 0)
      ) {
        ui.selectedBuildingId = null;
      }

      const topCtx = topCanvasRef.current?.getContext('2d');
      const botCtx = bottomCanvasRef.current?.getContext('2d');

      if (gameScreenRef.current === 'top') {
        if (topCtx) renderGameWorldScreen(topCtx, state, ui, now / 1000);
        if (botCtx) {
          hudButtonsRef.current = renderHudScreen(
            botCtx,
            state,
            ui,
            enterBuildMode,
            setSelectedStance,
            assignControlGroup,
            handleQueueProduction,
            handleCancelProduction
          );
        }
      } else {
        if (botCtx) renderGameWorldScreen(botCtx, state, ui, now / 1000);
        if (topCtx) {
          hudButtonsRef.current = renderHudScreen(
            topCtx,
            state,
            ui,
            enterBuildMode,
            setSelectedStance,
            assignControlGroup,
            handleQueueProduction,
            handleCancelProduction
          );
        }
      }

      rafId = requestAnimationFrame(tick);
    };

    rafId = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(rafId);
  }, [lanSession, winnerInfo]);

  const toCanvasCoords = (canvas: HTMLCanvasElement, clientX: number, clientY: number) => {
    const rect = canvas.getBoundingClientRect();
    return {
      x: ((clientX - rect.left) / rect.width) * DS_W,
      y: ((clientY - rect.top) / rect.height) * DS_H,
    };
  };

  const screenToWorld = (px: number, py: number) => {
    const state = stateRef.current;
    const camIso = worldToIso(state.cameraX, state.cameraY);
    const offsetX = DS_W * 0.5 - camIso.sx;
    const offsetY = DS_H * 0.5 - camIso.sy;
    const { wx, wy } = isoToWorld(px - offsetX, py - offsetY);
    return { wx, wy, tx: Math.floor(wx), ty: Math.floor(wy) };
  };

  // HUD Screen Handlers
  const handleHudPointerDown = (canvas: HTMLCanvasElement, e: React.PointerEvent<HTMLCanvasElement>) => {
    const { x, y } = toCanvasCoords(canvas, e.clientX, e.clientY);
    const mmPos = minimapPixelToWorld(x, y, stateRef.current.mapSize);
    if (mmPos) {
      minimapDraggingRef.current = true;
      stateRef.current.cameraX = mmPos.wx;
      stateRef.current.cameraY = mmPos.wy;
      clampCamera(stateRef.current);
      return;
    }

    for (const btn of hudButtonsRef.current) {
      if (x >= btn.x && x <= btn.x + btn.w && y >= btn.y && y <= btn.y + btn.h) {
        if (btn.enabled) {
          btn.onClick();
          sfx.click();
        } else {
          sfx.error();
        }
        return;
      }
    }
  };

  const handleHudPointerMove = (canvas: HTMLCanvasElement, e: React.PointerEvent<HTMLCanvasElement>) => {
    const { x, y } = toCanvasCoords(canvas, e.clientX, e.clientY);
    if (minimapDraggingRef.current) {
      const mmPos = minimapPixelToWorld(x, y, stateRef.current.mapSize);
      if (mmPos) {
        stateRef.current.cameraX = mmPos.wx;
        stateRef.current.cameraY = mmPos.wy;
        clampCamera(stateRef.current);
      }
      return;
    }
    let hoverTxt: string | null = null;
    for (const btn of hudButtonsRef.current) {
      if (x >= btn.x && x <= btn.x + btn.w && y >= btn.y && y <= btn.y + btn.h) {
        hoverTxt = btn.subLabel || btn.label;
        break;
      }
    }
    uiRef.current.hoveredInfoText = hoverTxt;
  };

  // World Screen Handlers
  const issueRightClickAt = (px: number, py: number) => {
    const state = stateRef.current;
    const ui = uiRef.current;
    const own = ui.perspectiveOwner;

    if (ui.buildModeType) {
      ui.buildModeType = null;
      sfx.click();
      return;
    }

    const { wx, wy } = screenToWorld(px, py);

    if (ui.selectedBuildingId) {
      const b = state.buildings.find((item) => item.id === ui.selectedBuildingId && item.owner === own);
      if (b) {
        if (lanSession?.role === 'guest') {
          sendLanCmd({ type: 'set_rally', buildingId: b.id, wx, wy });
        } else {
          b.rallyX = Math.max(1, Math.min(state.mapSize - 2, wx));
          b.rallyY = Math.max(1, Math.min(state.mapSize - 2, wy));
        }
        sfx.order();
        return;
      }
    }

    const selectedUnits = state.units.filter(
      (u) => ui.selectedUnitIds.includes(u.id) && u.owner === own && u.hp > 0
    );
    if (selectedUnits.length > 0) {
      if (lanSession?.role === 'guest') {
        sendLanCmd({
          type: 'smart_right_click',
          unitIds: selectedUnits.map((u) => u.id),
          wx,
          wy,
        });
        sfx.order();
      } else {
        issueSmartRightClick(state, selectedUnits, wx, wy, own);
      }
    }
  };

  const handleWorldPointerDown = (canvas: HTMLCanvasElement, e: React.PointerEvent<HTMLCanvasElement>) => {
    const { x, y } = toCanvasCoords(canvas, e.clientX, e.clientY);
    const state = stateRef.current;
    const ui = uiRef.current;
    const own = ui.perspectiveOwner;

    if (e.button === 1 || (e.button === 0 && e.shiftKey)) {
      e.preventDefault();
      middlePanRef.current = { active: true, lastX: x, lastY: y };
      return;
    }

    if (e.button === 2) {
      e.preventDefault();
      issueRightClickAt(x, y);
      return;
    }

    for (const btn of getBottomTouchButtons(ui)) {
      if (x >= btn.x && x <= btn.x + btn.w && y >= btn.y && y <= btn.y + btn.h) {
        if (btn.id === 'idle_vill') selectIdleVillager();
        else if (btn.id === 'tc') selectTownCenter();
        else if (btn.id === 'build_toggle') {
          ui.buildPaletteOpen = !ui.buildPaletteOpen;
          if (!ui.buildPaletteOpen) ui.buildModeType = null;
          sfx.click();
        } else if (btn.id === 'mode_toggle') {
          ui.touchActionMode =
            ui.touchActionMode === 'smart'
              ? 'move'
              : ui.touchActionMode === 'move'
                ? 'attack_move'
                : 'smart';
          sfx.click();
        }
        return;
      }
    }

    if (ui.buildPaletteOpen && x >= 4 && x <= 252 && y >= 110 && y <= 169) {
      const cols = 5;
      for (let idx = 0; idx < BUILD_MENU_ORDER.length; idx++) {
        const col = idx % cols;
        const row = Math.floor(idx / cols);
        const bx = 7 + col * 48;
        const by = 113 + row * 18;
        if (x >= bx && x <= bx + 46 && y >= by && y <= by + 16) {
          enterBuildMode(BUILD_MENU_ORDER[idx]);
          return;
        }
      }
      return;
    }

    if (ui.buildModeType) {
      const { tx, ty } = screenToWorld(x, y);
      if (!canPlaceBuilding(state, own, ui.buildModeType, tx, ty, true)) {
        addNotification(state, 'Terreno no válido o bloqueado.', '#F87171', 2);
        sfx.error();
        return;
      }

      let builders = state.units.filter(
        (u) => ui.selectedUnitIds.includes(u.id) && u.owner === own && u.type === 'villager'
      );
      if (builders.length === 0) {
        const allVills = state.units.filter((u) => u.owner === own && u.type === 'villager' && u.hp > 0);
        allVills.sort((a, b) => Math.hypot(a.x - tx, a.y - ty) - Math.hypot(b.x - tx, b.y - ty));
        if (allVills.length > 0) builders = [allVills[0]];
      }

      if (lanSession?.role === 'guest') {
        sendLanCmd({
          type: 'place_building',
          bType: ui.buildModeType,
          tx,
          ty,
          builderIds: builders.map((b) => b.id),
        });
        sfx.order();
        if (ui.buildModeType !== 'palisade' && ui.buildModeType !== 'stone_wall' && ui.buildModeType !== 'house') {
          ui.buildModeType = null;
        }
      } else {
        const placed = placeBuildingOrder(state, own, ui.buildModeType, tx, ty, builders, true);
        if (placed) {
          sfx.order();
          if (ui.buildModeType !== 'palisade' && ui.buildModeType !== 'stone_wall' && ui.buildModeType !== 'house') {
            ui.buildModeType = null;
          }
        } else {
          sfx.error();
        }
      }
      return;
    }

    if (ui.touchActionMode !== 'smart' && ui.selectedUnitIds.length > 0) {
      const { wx, wy } = screenToWorld(x, y);
      const selUnits = state.units.filter(
        (u) => ui.selectedUnitIds.includes(u.id) && u.owner === own && u.hp > 0
      );
      if (selUnits.length > 0) {
        if (lanSession?.role === 'guest') {
          if (ui.touchActionMode === 'attack_move') {
            sendLanCmd({ type: 'move', unitIds: selUnits.map((u) => u.id), wx, wy, attackMove: true });
          } else {
            sendLanCmd({ type: 'smart_right_click', unitIds: selUnits.map((u) => u.id), wx, wy });
          }
        } else {
          if (ui.touchActionMode === 'attack_move') {
            issueMoveCommand(state, selUnits, wx, wy, true);
          } else {
            issueSmartRightClick(state, selUnits, wx, wy, own);
          }
        }
        sfx.order();
        return;
      }
    }

    leftDragStartRef.current = { x, y, active: true };
    ui.dragBox = { x1: x, y1: y, x2: x, y2: y };
    longPressTriggeredRef.current = false;
    if (longPressTimerRef.current) clearTimeout(longPressTimerRef.current);
    if (e.pointerType === 'touch') {
      longPressTimerRef.current = window.setTimeout(() => {
        if (leftDragStartRef.current.active && ui.dragBox) {
          const dist = Math.hypot(ui.dragBox.x2 - ui.dragBox.x1, ui.dragBox.y2 - ui.dragBox.y1);
          if (dist < 6) {
            longPressTriggeredRef.current = true;
            leftDragStartRef.current.active = false;
            ui.dragBox = null;
            issueRightClickAt(x, y);
          }
        }
      }, 420);
    }
  };

  const handleWorldPointerMove = (canvas: HTMLCanvasElement, e: React.PointerEvent<HTMLCanvasElement>) => {
    const { x, y } = toCanvasCoords(canvas, e.clientX, e.clientY);
    const ui = uiRef.current;

    ui.hoverWorld = screenToWorld(x, y);

    let ex = 0;
    let ey = 0;
    if (!leftDragStartRef.current.active && !ui.buildPaletteOpen) {
      if (x <= 6) ex = -0.85;
      else if (x >= DS_W - 6) ex = 0.85;
      if (y <= 6) ey = -0.85;
      else if (y >= DS_H - 6 && x > 162 && x < 192) ey = 0.85;
    }
    edgePanRef.current = { dx: ex, dy: ey };

    if (middlePanRef.current.active) {
      const dx = (middlePanRef.current.lastX - x) / TILE_W;
      const dy = (middlePanRef.current.lastY - y) / TILE_H;
      middlePanRef.current.lastX = x;
      middlePanRef.current.lastY = y;
      panCameraIso(dx, dy);
      return;
    }

    if (leftDragStartRef.current.active && ui.dragBox) {
      ui.dragBox.x2 = x;
      ui.dragBox.y2 = y;
    }
  };

  const handleWorldPointerUp = (e: React.PointerEvent<HTMLCanvasElement>) => {
    if (longPressTimerRef.current) {
      clearTimeout(longPressTimerRef.current);
      longPressTimerRef.current = null;
    }
    if (middlePanRef.current.active) {
      middlePanRef.current.active = false;
      return;
    }
    if (longPressTriggeredRef.current) {
      longPressTriggeredRef.current = false;
      return;
    }
    if (!leftDragStartRef.current.active) return;
    leftDragStartRef.current.active = false;

    const ui = uiRef.current;
    const state = stateRef.current;
    const own = ui.perspectiveOwner;
    const box = ui.dragBox;
    ui.dragBox = null;
    if (!box || e.button === 2) return;

    const camIso = worldToIso(state.cameraX, state.cameraY);
    const offsetX = DS_W * 0.5 - camIso.sx;
    const offsetY = DS_H * 0.5 - camIso.sy;

    const w = Math.abs(box.x2 - box.x1);
    const h = Math.abs(box.y2 - box.y1);

    if (w > 5 || h > 5) {
      const minX = Math.min(box.x1, box.x2);
      const maxX = Math.max(box.x1, box.x2);
      const minY = Math.min(box.y1, box.y2);
      const maxY = Math.max(box.y1, box.y2);

      const picked: number[] = [];
      for (const u of state.units) {
        if (u.owner !== own || u.hp <= 0) continue;
        const iso = worldToIso(u.x, u.y);
        const sx = iso.sx + offsetX;
        const sy = iso.sy + offsetY - 6;
        if (sx >= minX && sx <= maxX && sy >= minY && sy <= maxY) {
          picked.push(u.id);
        }
      }
      if (picked.length > 0) {
        ui.selectedUnitIds = picked;
        ui.selectedBuildingId = null;
        sfx.click();
      }
    } else {
      const cx = box.x1;
      const cy = box.y1;

      let bestUnitId: number | null = null;
      let bestUnitType: string | null = null;
      let bestOwner: string | null = null;
      let bestDist = 13;

      for (const u of state.units) {
        if (u.hp <= 0) continue;
        const tile = state.tiles[Math.floor(u.y) * state.mapSize + Math.floor(u.x)];
        if (u.owner !== own && (!tile || getFogLevel(tile, own) < 2)) continue;
        const iso = worldToIso(u.x, u.y);
        const sx = iso.sx + offsetX;
        const sy = iso.sy + offsetY - 6;
        const d = Math.hypot(sx - cx, sy - cy);
        if (d < bestDist) {
          bestDist = d;
          bestUnitId = u.id;
          bestUnitType = u.type;
          bestOwner = u.owner;
        }
      }

      if (bestUnitId !== null) {
        const now = performance.now();
        if (
          bestOwner === own &&
          lastClickRef.current.unitId === bestUnitId &&
          now - lastClickRef.current.time < 380
        ) {
          ui.selectedUnitIds = state.units
            .filter((u) => {
              if (u.owner !== own || u.type !== bestUnitType || u.hp <= 0) return false;
              const iso = worldToIso(u.x, u.y);
              const sx = iso.sx + offsetX;
              const sy = iso.sy + offsetY;
              return sx >= 0 && sx <= DS_W && sy >= 0 && sy <= DS_H;
            })
            .map((u) => u.id);
        } else {
          ui.selectedUnitIds = [bestUnitId];
        }
        lastClickRef.current = { time: now, unitId: bestUnitId };
        ui.selectedBuildingId = null;
        sfx.click();
        return;
      }

      const { wx, wy } = screenToWorld(cx, cy);
      for (const b of state.buildings) {
        if (b.hp <= 0) continue;
        if (wx >= b.tx - 0.15 && wx <= b.tx + b.size + 0.15 && wy >= b.ty - 0.15 && wy <= b.ty + b.size + 0.15) {
          const tile = state.tiles[b.ty * state.mapSize + b.tx];
          if (b.owner !== own && (!tile || getFogLevel(tile, own) === 0)) continue;
          ui.selectedBuildingId = b.id;
          ui.selectedUnitIds = [];
          sfx.click();
          return;
        }
      }

      ui.selectedUnitIds = [];
      ui.selectedBuildingId = null;
    }
  };

  // Screen-routed Pointer Dispatcher
  const makeScreenHandlers = (screenSlot: 'top' | 'bottom', ref: React.RefObject<HTMLCanvasElement | null>) => ({
    onPointerDown: (e: React.PointerEvent<HTMLCanvasElement>) => {
      const canvas = ref.current;
      if (!canvas) return;
      if (gameScreenRef.current === screenSlot) handleWorldPointerDown(canvas, e);
      else handleHudPointerDown(canvas, e);
    },
    onPointerMove: (e: React.PointerEvent<HTMLCanvasElement>) => {
      const canvas = ref.current;
      if (!canvas) return;
      if (gameScreenRef.current === screenSlot) handleWorldPointerMove(canvas, e);
      else handleHudPointerMove(canvas, e);
    },
    onPointerUp: (e: React.PointerEvent<HTMLCanvasElement>) => {
      if (gameScreenRef.current === screenSlot) handleWorldPointerUp(e);
      else minimapDraggingRef.current = false;
    },
    onPointerLeave: () => {
      if (gameScreenRef.current === screenSlot) edgePanRef.current = { dx: 0, dy: 0 };
      else {
        minimapDraggingRef.current = false;
        uiRef.current.hoveredInfoText = null;
      }
    },
  });

  // Save & Export Handlers
  const handleQuickSave = () => {
    const state = stateRef.current;
    const json = serializeGameState(state);
    const mins = Math.floor(state.elapsedTime / 60);
    const secs = Math.floor(state.elapsedTime % 60);
    const info = `${CIVILIZATIONS[state.player.civ].name} · ${AGE_NAMES[state.player.age]} · ${mins}:${String(secs).padStart(2, '0')}`;
    onSaveLocal(json, info);
    showToast('Partida guardada en navegador');
    sfx.buildComplete();
  };

  const handleExportJson = () => {
    const json = serializeGameState(stateRef.current);
    const blob = new Blob([json], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `empires-ds-${stateRef.current.player.civ}.json`;
    a.click();
    URL.revokeObjectURL(url);
    showToast('Archivo .json exportado');
    sfx.click();
  };

  const handleImportFile = (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = () => {
      if (typeof reader.result === 'string') {
        onImportJson(reader.result);
        showToast('Partida importada');
      }
    };
    reader.readAsText(file);
    e.target.value = '';
  };

  const toggleMute = () => {
    sfx.muted = !sfx.muted;
    setMuted(sfx.muted);
  };

  const cycleSpeed = () => {
    if (lanSession) return;
    const order = [1, 1.5, 2];
    const next = order[(order.indexOf(speed) + 1) % order.length];
    setSpeed(next);
    uiRef.current.speedMultiplier = next;
    sfx.click();
  };

  const togglePause = () => {
    if (lanSession) return;
    setPaused((p) => {
      uiRef.current.paused = !p;
      return !p;
    });
    sfx.click();
  };

  const toggleScreens = () => {
    setGameScreen((prev) => (prev === 'top' ? 'bottom' : 'top'));
    sfx.click();
  };

  const screenW = Math.round(DS_W * scale);
  const screenH = Math.round(DS_H * scale);
  const topHandlers = makeScreenHandlers('top', topCanvasRef);
  const botHandlers = makeScreenHandlers('bottom', bottomCanvasRef);

  return (
    <div className="min-h-screen bg-slate-950 text-slate-100 flex flex-col items-center justify-center p-2 sm:p-4 select-none">
      {/* Console Utility Bar */}
      <div className="w-full max-w-4xl flex flex-wrap items-center justify-between gap-2 mb-3 px-3 py-2 bg-slate-900/90 border border-slate-800 rounded-lg text-xs">
        <div className="flex flex-wrap items-center gap-2">
          <button
            onClick={onExitToMenu}
            className="px-2.5 py-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 flex items-center gap-1.5 cursor-pointer"
          >
            <Home className="w-3.5 h-3.5" />
            <span>Menú</span>
          </button>
          <button
            onClick={toggleScreens}
            className="px-2.5 py-1.5 bg-blue-700 hover:bg-blue-600 rounded text-white flex items-center gap-1.5 font-medium cursor-pointer"
            title="Intercambiar Pantalla Superior e Inferior (Tecla / Botón X)"
          >
            <ArrowUpDown className="w-3.5 h-3.5" />
            <span>Juego: {gameScreen === 'top' ? 'Arriba' : 'Abajo'} [X]</span>
          </button>
          <button
            onClick={() => setScale((s) => (s === 2 ? 2.5 : 2))}
            className="px-2.5 py-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 font-mono-num cursor-pointer"
          >
            x{scale}
          </button>
          {!lanSession && (
            <>
              <button
                onClick={togglePause}
                className={`px-2.5 py-1.5 rounded flex items-center gap-1 cursor-pointer ${
                  paused ? 'bg-amber-600 text-white' : 'bg-slate-800 hover:bg-slate-700 text-slate-200'
                }`}
              >
                {paused ? <Play className="w-3.5 h-3.5" /> : <Pause className="w-3.5 h-3.5" />}
                <span>{paused ? 'Reanudar' : 'Pausa'}</span>
              </button>
              <button
                onClick={cycleSpeed}
                className="px-2.5 py-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 font-mono-num cursor-pointer"
              >
                x{speed}
              </button>
            </>
          )}
          {lanSession && (
            <span className="px-2.5 py-1.5 bg-emerald-950/70 border border-emerald-700 rounded text-emerald-300 font-mono-num">
              LAN {lanSession.roomCode} ({lanSession.role === 'host' ? 'P1' : 'P2'})
            </span>
          )}
        </div>

        <div className="flex items-center gap-2">
          {saveToast && <span className="text-emerald-400 font-medium">{saveToast}</span>}
          {!lanSession && (
            <>
              <button
                onClick={handleQuickSave}
                className="px-2.5 py-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 flex items-center gap-1 cursor-pointer"
              >
                <Save className="w-3.5 h-3.5 text-emerald-400" />
                <span>Guardar</span>
              </button>
              <button
                onClick={onLoadLocal}
                className="px-2.5 py-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 cursor-pointer"
              >
                Cargar
              </button>
              <button
                onClick={handleExportJson}
                className="px-2.5 py-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 flex items-center gap-1 cursor-pointer"
              >
                <Download className="w-3.5 h-3.5 text-sky-400" />
                <span>.json</span>
              </button>
              <button
                onClick={() => fileInputRef.current?.click()}
                className="px-2.5 py-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 flex items-center gap-1 cursor-pointer"
              >
                <Upload className="w-3.5 h-3.5 text-amber-400" />
                <span>Importar</span>
              </button>
              <input
                ref={fileInputRef}
                type="file"
                accept=".json,application/json"
                onChange={handleImportFile}
                className="hidden"
              />
            </>
          )}
          <button
            onClick={toggleMute}
            className="p-1.5 bg-slate-800 hover:bg-slate-700 rounded text-slate-200 cursor-pointer"
          >
            {muted ? <VolumeX className="w-4 h-4 text-rose-400" /> : <Volume2 className="w-4 h-4 text-emerald-400" />}
          </button>
        </div>
      </div>

      {/* NINTENDO DS / DSi DUAL-SCREEN CONSOLE SHELL (STRICTLY NO L OR R BUTTONS) */}
      <div className="flex flex-col items-center">
        {/* TOP CLAMSHELL HALF */}
        <div className="bg-zinc-900 border border-zinc-700 rounded-t-3xl rounded-b-md px-8 sm:px-14 py-4 ds-bezel-shadow flex items-center gap-5 relative">
          {/* Left Stereo Speaker Holes */}
          <div className="hidden sm:grid grid-cols-2 gap-1.5 opacity-60">
            {Array.from({ length: 6 }).map((_, i) => (
              <span key={i} className="w-1.5 h-1.5 rounded-full bg-black" />
            ))}
          </div>

          {/* TOP SCREEN (256x192) */}
          <div className="bg-black p-2 rounded-md border border-zinc-800 ds-screen-recess">
            <canvas
              ref={topCanvasRef}
              width={DS_W}
              height={DS_H}
              style={{ width: screenW, height: screenH, touchAction: 'none' }}
              {...topHandlers}
              onContextMenu={(e) => e.preventDefault()}
              className={`pixel-canvas block ${gameScreen === 'top' ? 'cursor-crosshair' : 'cursor-pointer'}`}
            />
          </div>

          {/* Right Stereo Speaker Holes */}
          <div className="hidden sm:grid grid-cols-2 gap-1.5 opacity-60">
            {Array.from({ length: 6 }).map((_, i) => (
              <span key={i} className="w-1.5 h-1.5 rounded-full bg-black" />
            ))}
          </div>
        </div>

        {/* AUTHENTIC DSi HINGE BARREL (Camera lens & static power/wifi marks) */}
        <div className="w-[96%] max-w-[780px] h-6 bg-gradient-to-b from-zinc-700 via-zinc-800 to-zinc-900 border-x border-zinc-700 flex items-center justify-between px-8 shadow-inner">
          <div className="flex items-center gap-2">
            <span className="w-2 h-2 rounded-full bg-sky-500/80" />
            <span className="text-[9px] font-semibold text-zinc-400">DSi</span>
          </div>
          <div className="w-3.5 h-3.5 rounded-full bg-zinc-950 border border-zinc-600 flex items-center justify-center">
            <span className="w-1.5 h-1.5 rounded-full bg-zinc-700" />
          </div>
          <span className="font-pixel text-[9px] tracking-widest text-zinc-400">
            EMPIRES DS
          </span>
        </div>

        {/* BOTTOM CLAMSHELL HALF (D-Pad + Touch Screen + A/B/X/Y, NO L/R) */}
        <div className="bg-zinc-900 border border-zinc-700 rounded-t-md rounded-b-3xl px-4 sm:px-7 py-4 ds-bezel-shadow flex items-center gap-4 sm:gap-6">
          {/* LEFT: D-PAD (CRUCETA) */}
          <div className="hidden sm:flex flex-col items-center gap-3">
            <div className="grid grid-cols-3 gap-0.5 w-24 h-24 bg-zinc-950/60 p-1.5 rounded-full border border-zinc-800">
              <div />
              <button
                onPointerDown={() => (dpadDirRef.current = { dx: 0, dy: -1 })}
                onPointerUp={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                onPointerLeave={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                className="ds-dpad-btn bg-zinc-700 hover:bg-zinc-600 rounded-t flex items-center justify-center text-zinc-200 cursor-pointer"
                title="Cámara Arriba"
              >
                <ArrowUp className="w-3.5 h-3.5" />
              </button>
              <div />
              <button
                onPointerDown={() => (dpadDirRef.current = { dx: -1, dy: 0 })}
                onPointerUp={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                onPointerLeave={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                className="ds-dpad-btn bg-zinc-700 hover:bg-zinc-600 rounded-l flex items-center justify-center text-zinc-200 cursor-pointer"
                title="Cámara Izquierda"
              >
                <ArrowLeft className="w-3.5 h-3.5" />
              </button>
              <div className="bg-zinc-700 flex items-center justify-center">
                <span className="w-2 h-2 rounded-full bg-zinc-800" />
              </div>
              <button
                onPointerDown={() => (dpadDirRef.current = { dx: 1, dy: 0 })}
                onPointerUp={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                onPointerLeave={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                className="ds-dpad-btn bg-zinc-700 hover:bg-zinc-600 rounded-r flex items-center justify-center text-zinc-200 cursor-pointer"
                title="Cámara Derecha"
              >
                <ArrowRight className="w-3.5 h-3.5" />
              </button>
              <div />
              <button
                onPointerDown={() => (dpadDirRef.current = { dx: 0, dy: 1 })}
                onPointerUp={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                onPointerLeave={() => (dpadDirRef.current = { dx: 0, dy: 0 })}
                className="ds-dpad-btn bg-zinc-700 hover:bg-zinc-600 rounded-b flex items-center justify-center text-zinc-200 cursor-pointer"
                title="Cámara Abajo"
              >
                <ArrowDown className="w-3.5 h-3.5" />
              </button>
              <div />
            </div>
            <span className="text-[10px] text-zinc-400 font-medium">Cruceta</span>
          </div>

          {/* BOTTOM TOUCH SCREEN (256x192) */}
          <div className="bg-black p-2 rounded-md border border-zinc-800 ds-screen-recess">
            <canvas
              ref={bottomCanvasRef}
              width={DS_W}
              height={DS_H}
              style={{ width: screenW, height: screenH, touchAction: 'none' }}
              {...botHandlers}
              onContextMenu={(e) => e.preventDefault()}
              className={`pixel-canvas block ${gameScreen === 'bottom' ? 'cursor-crosshair' : 'cursor-pointer'}`}
            />
          </div>

          {/* RIGHT: A / B / X / Y + START / SELECT */}
          <div className="hidden sm:flex flex-col items-center gap-4">
            <div className="grid grid-cols-3 gap-1.5 w-24 h-24 items-center justify-items-center">
              <div />
              <button
                onClick={toggleScreens}
                className="ds-face-btn w-7 h-7 rounded-full bg-zinc-700 hover:bg-blue-700 border border-zinc-600 text-[10px] font-bold text-zinc-100 cursor-pointer"
                title="X: Cambiar pantalla Arriba/Abajo"
              >
                X
              </button>
              <div />
              <button
                onClick={selectTownCenter}
                className="ds-face-btn w-7 h-7 rounded-full bg-zinc-700 hover:bg-emerald-700 border border-zinc-600 text-[10px] font-bold text-zinc-100 cursor-pointer"
                title="Y: Ir al Centro Urbano"
              >
                Y
              </button>
              <div />
              <button
                onClick={() => {
                  uiRef.current.touchActionMode =
                    uiRef.current.touchActionMode === 'smart'
                      ? 'move'
                      : uiRef.current.touchActionMode === 'move'
                        ? 'attack_move'
                        : 'smart';
                  sfx.click();
                }}
                className="ds-face-btn w-7 h-7 rounded-full bg-zinc-700 hover:bg-amber-700 border border-zinc-600 text-[10px] font-bold text-zinc-100 cursor-pointer"
                title="A: Cambiar Modo Orden/Atacar"
              >
                A
              </button>
              <div />
              <button
                onClick={() => {
                  uiRef.current.buildModeType = null;
                  uiRef.current.buildPaletteOpen = false;
                  uiRef.current.touchActionMode = 'smart';
                  uiRef.current.selectedUnitIds = [];
                  uiRef.current.selectedBuildingId = null;
                  sfx.click();
                }}
                className="ds-face-btn w-7 h-7 rounded-full bg-zinc-700 hover:bg-rose-700 border border-zinc-600 text-[10px] font-bold text-zinc-100 cursor-pointer"
                title="B: Cancelar / Deseleccionar"
              >
                B
              </button>
              <div />
            </div>

            <div className="flex flex-col gap-1.5 w-full">
              <button
                onClick={togglePause}
                className="px-2 py-1 rounded-full bg-zinc-950 border border-zinc-700 text-[9px] font-semibold text-zinc-300 hover:text-white cursor-pointer"
              >
                START (Pausa)
              </button>
              <button
                onClick={() => {
                  uiRef.current.buildPaletteOpen = !uiRef.current.buildPaletteOpen;
                  sfx.click();
                }}
                className="px-2 py-1 rounded-full bg-zinc-950 border border-zinc-700 text-[9px] font-semibold text-zinc-300 hover:text-white cursor-pointer"
              >
                SELECT (Obra)
              </button>
            </div>
          </div>
        </div>
      </div>

      {/* Pause Menu Overlay (with Save/Load inside Pause Menu) */}
      {paused && !winnerInfo && !lanSession && (
        <div className="fixed inset-0 z-40 bg-slate-950/75 backdrop-blur-sm flex items-center justify-center p-4">
          <div className="w-full max-w-xs bg-slate-900 border-2 border-amber-500/80 rounded-xl p-5 shadow-2xl space-y-2.5 text-center">
            <h2 className="font-pixel text-base text-amber-400 tracking-wide pb-1">MENÚ DE PAUSA</h2>
            <button
              onClick={togglePause}
              className="w-full py-2 px-3 bg-emerald-700 hover:bg-emerald-600 text-white text-xs font-semibold rounded-lg flex items-center justify-center gap-2 cursor-pointer"
            >
              <Play className="w-3.5 h-3.5" />
              <span>Reanudar partida</span>
            </button>
            <button
              onClick={handleQuickSave}
              className="w-full py-2 px-3 bg-slate-800 hover:bg-slate-700 border border-slate-700 text-emerald-300 text-xs font-semibold rounded-lg flex items-center justify-center gap-2 cursor-pointer"
            >
              <Save className="w-3.5 h-3.5" />
              <span>Guardar partida</span>
            </button>
            <button
              onClick={() => {
                onLoadLocal();
                togglePause();
              }}
              className="w-full py-2 px-3 bg-slate-800 hover:bg-slate-700 border border-slate-700 text-sky-300 text-xs font-semibold rounded-lg cursor-pointer"
            >
              Cargar partida guardada
            </button>
            <button
              onClick={toggleScreens}
              className="w-full py-2 px-3 bg-slate-800 hover:bg-slate-700 border border-slate-700 text-slate-200 text-xs font-semibold rounded-lg flex items-center justify-center gap-2 cursor-pointer"
            >
              <ArrowUpDown className="w-3.5 h-3.5 text-blue-400" />
              <span>Cambiar pantalla [X] ({gameScreen === 'top' ? 'Arriba' : 'Abajo'})</span>
            </button>
            <button
              onClick={toggleMute}
              className="w-full py-2 px-3 bg-slate-800 hover:bg-slate-700 border border-slate-700 text-slate-200 text-xs font-semibold rounded-lg flex items-center justify-center gap-2 cursor-pointer"
            >
              {muted ? <VolumeX className="w-3.5 h-3.5 text-rose-400" /> : <Volume2 className="w-3.5 h-3.5 text-emerald-400" />}
              <span>{muted ? 'Activar audio' : 'Silenciar audio'}</span>
            </button>
            <button
              onClick={onExitToMenu}
              className="w-full py-2 px-3 bg-rose-950/70 hover:bg-rose-900 border border-rose-800/80 text-rose-200 text-xs font-semibold rounded-lg cursor-pointer"
            >
              Salir al menú principal
            </button>
          </div>
        </div>
      )}

      {/* Victory / Defeat Modal */}
      {winnerInfo && (
        <div className="fixed inset-0 z-50 bg-slate-950/80 backdrop-blur-sm flex items-center justify-center p-4">
          <div className="w-full max-w-md bg-slate-900 border border-slate-700 rounded-xl p-6 text-center space-y-4 shadow-2xl">
            <h2
              className={`font-pixel text-2xl ${
                winnerInfo.isSelfWin ? 'text-amber-400' : 'text-rose-500'
              }`}
            >
              {winnerInfo.isSelfWin ? '¡VICTORIA!' : 'DERROTA'}
            </h2>
            <p className="text-sm text-slate-300">{winnerInfo.reason}</p>
            <div className="grid grid-cols-2 gap-3 bg-slate-950/70 border border-slate-800 rounded-lg p-3 text-xs font-mono-num">
              <div className="text-slate-400">Puntuación</div>
              <div className="text-white font-bold text-right">{winnerInfo.score}</div>
              <div className="text-slate-400">Unidades abatidas</div>
              <div className="text-emerald-400 font-bold text-right">{winnerInfo.kills}</div>
              <div className="text-slate-400">Bajas propias</div>
              <div className="text-rose-400 font-bold text-right">{winnerInfo.losses}</div>
              <div className="text-slate-400">Duración</div>
              <div className="text-sky-400 font-bold text-right">
                {Math.floor(winnerInfo.time / 60)}m {Math.floor(winnerInfo.time % 60)}s
              </div>
            </div>
            <div className="flex gap-3 pt-2">
              {!lanSession && (
                <button
                  onClick={onRestartSameConfig}
                  className="flex-1 py-2.5 px-4 bg-blue-600 hover:bg-blue-500 text-white text-xs font-semibold rounded-lg flex items-center justify-center gap-1.5 cursor-pointer"
                >
                  <RotateCcw className="w-3.5 h-3.5" />
                  <span>Jugar otra vez</span>
                </button>
              )}
              <button
                onClick={onExitToMenu}
                className="flex-1 py-2.5 px-4 bg-slate-800 hover:bg-slate-700 text-slate-200 text-xs font-semibold rounded-lg cursor-pointer"
              >
                Menú principal
              </button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
