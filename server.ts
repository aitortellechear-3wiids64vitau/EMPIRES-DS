import express from 'express';
import http from 'http';
import path from 'path';
import { fileURLToPath } from 'url';
import { WebSocket, WebSocketServer } from 'ws';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

interface RoomMember {
  ws: WebSocket;
  role: 'host' | 'guest';
  name: string;
  civ: string;
  ready: boolean;
}

interface LanRoom {
  code: string;
  hostName: string;
  mapType: string;
  treatySeconds: number;
  status: 'waiting' | 'playing';
  members: RoomMember[];
  createdAt: number;
}

const rooms = new Map<string, LanRoom>();

function serializeRoom(r: LanRoom) {
  return {
    code: r.code,
    hostName: r.hostName,
    mapType: r.mapType,
    treatySeconds: r.treatySeconds,
    status: r.status,
    players: r.members.map((m) => ({
      role: m.role,
      name: m.name,
      civ: m.civ,
      ready: m.ready,
    })),
  };
}

function broadcastRoom(room: LanRoom, payload: unknown, excludeWs?: WebSocket) {
  const msg = JSON.stringify(payload);
  for (const m of room.members) {
    if (m.ws !== excludeWs && m.ws.readyState === WebSocket.OPEN) {
      m.ws.send(msg);
    }
  }
}

async function startServer() {
  const app = express();
  const portArgIdx = process.argv.indexOf('--port');
  const eqPortArg = process.argv.find((a) => a.startsWith('--port='));
  const cliPort =
    portArgIdx !== -1
      ? Number(process.argv[portArgIdx + 1])
      : eqPortArg
        ? Number(eqPortArg.slice('--port='.length))
        : NaN;
  const PORT =
    Number.isFinite(cliPort) && cliPort > 0
      ? cliPort
      : Number(process.env.PORT) || 3000;

  app.use(express.json());

  app.get('/api/health', (_req, res) => {
    res.json({ ok: true, rooms: rooms.size });
  });

  app.get('/api/rooms', (_req, res) => {
    const active = Array.from(rooms.values())
      .filter((r) => r.status === 'waiting' && r.members.length < 2)
      .map(serializeRoom);
    res.json({ rooms: active });
  });

  const server = http.createServer(app);
  const wss = new WebSocketServer({ server, path: '/ws' });

  wss.on('connection', (ws) => {
    let currentRoomCode: string | null = null;
    let currentRole: 'host' | 'guest' | null = null;

    const leaveCurrentRoom = () => {
      if (!currentRoomCode) return;
      const room = rooms.get(currentRoomCode);
      if (!room) {
        currentRoomCode = null;
        return;
      }
      room.members = room.members.filter((m) => m.ws !== ws);
      if (room.members.length === 0 || currentRole === 'host') {
        broadcastRoom(room, { type: 'room_closed', reason: 'El anfitrión cerró la sala.' });
        rooms.delete(currentRoomCode);
      } else {
        room.status = 'waiting';
        broadcastRoom(room, { type: 'room_update', room: serializeRoom(room) });
        broadcastRoom(room, { type: 'opponent_left' });
      }
      currentRoomCode = null;
      currentRole = null;
    };

    ws.on('message', (raw) => {
      let data: Record<string, unknown>;
      try {
        data = JSON.parse(raw.toString()) as Record<string, unknown>;
      } catch {
        return;
      }

      const type = String(data.type || '');

      if (type === 'create_room') {
        leaveCurrentRoom();
        const code = String(data.code || Math.floor(1000 + Math.random() * 9000))
          .toUpperCase()
          .slice(0, 8);
        const room: LanRoom = {
          code,
          hostName: String(data.name || 'DS Anfitrión').slice(0, 18),
          mapType: String(data.mapType || 'continental'),
          treatySeconds: Number(data.treatySeconds || 0),
          status: 'waiting',
          members: [
            {
              ws,
              role: 'host',
              name: String(data.name || 'DS Anfitrión').slice(0, 18),
              civ: String(data.civ || 'franks'),
              ready: true,
            },
          ],
          createdAt: Date.now(),
        };
        rooms.set(code, room);
        currentRoomCode = code;
        currentRole = 'host';
        ws.send(JSON.stringify({ type: 'room_joined', role: 'host', room: serializeRoom(room) }));
        return;
      }

      if (type === 'join_room') {
        leaveCurrentRoom();
        const code = String(data.code || '').toUpperCase().trim();
        const room = rooms.get(code);
        if (!room) {
          ws.send(JSON.stringify({ type: 'error', message: `Sala ${code} no encontrada.` }));
          return;
        }
        if (room.members.length >= 2) {
          ws.send(JSON.stringify({ type: 'error', message: 'La sala ya está llena (2/2).' }));
          return;
        }
        if (room.status === 'playing') {
          ws.send(JSON.stringify({ type: 'error', message: 'La partida ya comenzó.' }));
          return;
        }

        room.members.push({
          ws,
          role: 'guest',
          name: String(data.name || 'DS Invitado').slice(0, 18),
          civ: String(data.civ || 'mayans'),
          ready: true,
        });
        currentRoomCode = code;
        currentRole = 'guest';
        ws.send(JSON.stringify({ type: 'room_joined', role: 'guest', room: serializeRoom(room) }));
        broadcastRoom(room, { type: 'room_update', room: serializeRoom(room) });
        return;
      }

      if (!currentRoomCode) return;
      const room = rooms.get(currentRoomCode);
      if (!room) return;

      if (type === 'update_lobby') {
        const member = room.members.find((m) => m.ws === ws);
        if (member) {
          if (typeof data.civ === 'string') member.civ = data.civ;
          if (typeof data.ready === 'boolean') member.ready = data.ready;
          if (member.role === 'host') {
            if (typeof data.mapType === 'string') room.mapType = data.mapType;
            if (typeof data.treatySeconds === 'number') room.treatySeconds = data.treatySeconds;
          }
          broadcastRoom(room, { type: 'room_update', room: serializeRoom(room) });
        }
        return;
      }

      if (type === 'start_game' && currentRole === 'host') {
        if (room.members.length < 2) {
          ws.send(JSON.stringify({ type: 'error', message: 'Esperando al segundo jugador DS.' }));
          return;
        }
        room.status = 'playing';
        broadcastRoom(room, {
          type: 'game_start',
          initialState: data.initialState,
        });
        return;
      }

      if (type === 'sync_state' && currentRole === 'host') {
        broadcastRoom(room, { type: 'sync_state', snapshot: data.snapshot }, ws);
        return;
      }

      if (type === 'player_cmd' && currentRole === 'guest') {
        broadcastRoom(room, { type: 'remote_cmd', cmd: data.cmd }, ws);
        return;
      }

      if (type === 'leave_room') {
        leaveCurrentRoom();
      }
    });

    ws.on('close', () => {
      leaveCurrentRoom();
    });
  });

  let viteServer: { close: () => Promise<void> } | null = null;
  if (process.env.NODE_ENV !== 'production') {
    const { createServer: createViteServer } = await import('vite');
    const vite = await createViteServer({
      server: {
        middlewareMode: true,
        hmr: false,
        ws: false,
        watch: null,
      },
      appType: 'spa',
    });
    viteServer = vite;
    app.use(vite.middlewares);
  } else {
    const distDir = path.resolve(__dirname, 'dist');
    app.use(express.static(distDir));
    app.get('*', (_req, res) => {
      res.sendFile(path.join(distDir, 'index.html'));
    });
  }

  server.listen(PORT, '0.0.0.0', () => {
    console.log(`Empires DS Server running on http://0.0.0.0:${PORT}`);
  });

  const shutdown = () => {
    wss.close();
    server.close(() => {
      if (viteServer) {
        viteServer.close().finally(() => process.exit(0));
      } else {
        process.exit(0);
      }
    });
    setTimeout(() => process.exit(0), 1500).unref();
  };
  process.on('SIGTERM', shutdown);
  process.on('SIGINT', shutdown);
}

startServer();
