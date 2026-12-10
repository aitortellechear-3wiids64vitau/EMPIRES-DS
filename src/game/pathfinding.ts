import {
  getTile,
  isLandPassableTerrain,
  isShipPassableTerrain,
  isTileOccupiedByBlockingResource,
  isTileOccupiedByBuilding,
} from './mapGen';
import { GameState, Owner } from './types';

export function isTreatyBlockedTile(state: GameState, owner: Owner, tx: number, ty: number): boolean {
  if (state.treatyRemaining <= 0) return false;
  if (owner === 'gaia') return false;
  const mid = state.mapSize;
  if (owner === 'player') {
    return tx + ty < mid + 1;
  } else {
    return tx + ty > mid - 1;
  }
}

export function isTileWalkable(
  state: GameState,
  tx: number,
  ty: number,
  isNaval: boolean,
  owner: Owner,
  ignoreBuildingId?: number
): boolean {
  const tile = getTile(state, tx, ty);
  if (!tile) return false;
  if (isNaval) {
    if (!isShipPassableTerrain(tile.terrain)) return false;
  } else {
    if (!isLandPassableTerrain(tile.terrain)) return false;
  }
  if (isTreatyBlockedTile(state, owner, tx, ty)) return false;
  if (isTileOccupiedByBuilding(state, tx, ty, ignoreBuildingId)) return false;
  if (!isNaval && isTileOccupiedByBlockingResource(state, tx, ty)) return false;
  return true;
}

export function findNearestWalkableTile(
  state: GameState,
  targetTx: number,
  targetTy: number,
  isNaval: boolean,
  owner: Owner,
  maxRadius = 6,
  ignoreBuildingId?: number
): { tx: number; ty: number } | null {
  const clampedX = Math.max(0, Math.min(state.mapSize - 1, Math.floor(targetTx)));
  const clampedY = Math.max(0, Math.min(state.mapSize - 1, Math.floor(targetTy)));
  if (isTileWalkable(state, clampedX, clampedY, isNaval, owner, ignoreBuildingId)) {
    return { tx: clampedX, ty: clampedY };
  }

  for (let r = 1; r <= maxRadius; r++) {
    let best: { tx: number; ty: number } | null = null;
    let bestDist = Infinity;
    for (let dy = -r; dy <= r; dy++) {
      for (let dx = -r; dx <= r; dx++) {
        if (Math.abs(dx) !== r && Math.abs(dy) !== r) continue;
        const nx = clampedX + dx;
        const ny = clampedY + dy;
        if (isTileWalkable(state, nx, ny, isNaval, owner, ignoreBuildingId)) {
          const d = dx * dx + dy * dy;
          if (d < bestDist) {
            bestDist = d;
            best = { tx: nx, ty: ny };
          }
        }
      }
    }
    if (best) return best;
  }
  return null;
}

export function findAdjacentTileToRect(
  state: GameState,
  fromX: number,
  fromY: number,
  rx: number,
  ry: number,
  size: number,
  isNaval: boolean,
  owner: Owner
): { tx: number; ty: number } | null {
  let best: { tx: number; ty: number } | null = null;
  let bestDist = Infinity;

  for (let ty = ry - 1; ty <= ry + size; ty++) {
    for (let tx = rx - 1; tx <= rx + size; tx++) {
      if (tx >= rx && tx < rx + size && ty >= ry && ty < ry + size) continue;
      if (!isTileWalkable(state, tx, ty, isNaval, owner)) continue;
      const d = Math.hypot(tx + 0.5 - fromX, ty + 0.5 - fromY);
      if (d < bestDist) {
        bestDist = d;
        best = { tx, ty };
      }
    }
  }
  return best;
}

interface HeapNode {
  idx: number;
  f: number;
}

export function findPathAStar(
  state: GameState,
  startX: number,
  startY: number,
  goalX: number,
  goalY: number,
  isNaval: boolean,
  owner: Owner,
  maxIterations = 450
): Array<{ tx: number; ty: number }> {
  const N = state.mapSize;
  const sx = Math.max(0, Math.min(N - 1, Math.floor(startX)));
  const sy = Math.max(0, Math.min(N - 1, Math.floor(startY)));

  let gx = Math.max(0, Math.min(N - 1, Math.floor(goalX)));
  let gy = Math.max(0, Math.min(N - 1, Math.floor(goalY)));

  if (!isTileWalkable(state, gx, gy, isNaval, owner)) {
    const alt = findNearestWalkableTile(state, gx, gy, isNaval, owner, 5);
    if (!alt) return [];
    gx = alt.tx;
    gy = alt.ty;
  }

  if (sx === gx && sy === gy) return [{ tx: gx, ty: gy }];

  const total = N * N;
  const gScore = new Float32Array(total).fill(1e9);
  const cameFrom = new Int32Array(total).fill(-1);
  const closed = new Uint8Array(total);

  const startIdx = sy * N + sx;
  const goalIdx = gy * N + gx;
  gScore[startIdx] = 0;

  const heap: HeapNode[] = [{ idx: startIdx, f: Math.hypot(gx - sx, gy - sy) }];

  const push = (node: HeapNode) => {
    heap.push(node);
    let i = heap.length - 1;
    while (i > 0) {
      const p = (i - 1) >> 1;
      if (heap[p].f <= heap[i].f) break;
      const tmp = heap[p];
      heap[p] = heap[i];
      heap[i] = tmp;
      i = p;
    }
  };

  const pop = (): HeapNode | undefined => {
    if (heap.length === 0) return undefined;
    const top = heap[0];
    const last = heap.pop()!;
    if (heap.length > 0) {
      heap[0] = last;
      let i = 0;
      const len = heap.length;
      while (true) {
        let smallest = i;
        const l = i * 2 + 1;
        const r = l + 1;
        if (l < len && heap[l].f < heap[smallest].f) smallest = l;
        if (r < len && heap[r].f < heap[smallest].f) smallest = r;
        if (smallest === i) break;
        const tmp = heap[i];
        heap[i] = heap[smallest];
        heap[smallest] = tmp;
        i = smallest;
      }
    }
    return top;
  };

  const dirs = [
    [1, 0, 1],
    [-1, 0, 1],
    [0, 1, 1],
    [0, -1, 1],
    [1, 1, 1.414],
    [1, -1, 1.414],
    [-1, 1, 1.414],
    [-1, -1, 1.414],
  ];

  let iter = 0;
  let bestPartialIdx = startIdx;
  let bestPartialDist = Math.hypot(gx - sx, gy - sy);

  while (heap.length > 0 && iter < maxIterations) {
    iter++;
    const curr = pop()!;
    if (curr.idx === goalIdx) {
      return reconstructPath(cameFrom, goalIdx, N);
    }
    if (closed[curr.idx]) continue;
    closed[curr.idx] = 1;

    const cx = curr.idx % N;
    const cy = Math.floor(curr.idx / N);
    const distToGoal = Math.hypot(gx - cx, gy - cy);
    if (distToGoal < bestPartialDist) {
      bestPartialDist = distToGoal;
      bestPartialIdx = curr.idx;
    }

    for (const [dx, dy, cost] of dirs) {
      const nx = cx + dx;
      const ny = cy + dy;
      if (nx < 0 || ny < 0 || nx >= N || ny >= N) continue;
      const nIdx = ny * N + nx;
      if (closed[nIdx]) continue;

      // Allow start tile even if temporarily crowded, check walkable for neighbors
      if (nIdx !== startIdx && !isTileWalkable(state, nx, ny, isNaval, owner)) continue;

      // Prevent diagonal corner-cutting through solid corners
      if (dx !== 0 && dy !== 0) {
        if (
          !isTileWalkable(state, cx + dx, cy, isNaval, owner) ||
          !isTileWalkable(state, cx, cy + dy, isNaval, owner)
        ) {
          continue;
        }
      }

      const tentativeG = gScore[curr.idx] + cost;
      if (tentativeG < gScore[nIdx]) {
        cameFrom[nIdx] = curr.idx;
        gScore[nIdx] = tentativeG;
        const h = Math.hypot(gx - nx, gy - ny) * 1.1;
        push({ idx: nIdx, f: tentativeG + h });
      }
    }
  }

  if (bestPartialIdx !== startIdx) {
    return reconstructPath(cameFrom, bestPartialIdx, N);
  }
  return [];
}

function reconstructPath(cameFrom: Int32Array, endIdx: number, N: number): Array<{ tx: number; ty: number }> {
  const path: Array<{ tx: number; ty: number }> = [];
  let curr = endIdx;
  while (curr !== -1 && cameFrom[curr] !== -1) {
    path.push({ tx: curr % N, ty: Math.floor(curr / N) });
    curr = cameFrom[curr];
  }
  path.reverse();
  return path;
}
