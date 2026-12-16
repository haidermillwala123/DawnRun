// The map, ported from Tools/build_greybox.py and Tools/map_dressing.py.
// Game coordinates are the Unreal ones in metres: x east, y north, z up. Three.js is (x, z, -y).
import * as THREE from 'three';
import { mergeGeometries } from 'three/examples/jsm/utils/BufferGeometryUtils.js';
import { texture, radialTexture, windowsTexture } from './textures.js';
import { pbr, modelParts } from './assets.js';

export const V = (x, y, z = 0) => new THREE.Vector3(x, z, -y);
export const STEP = 0.45;
const T = 0.3, H = 4.0, D2R = Math.PI / 180;

// pbr: a surface from the Unreal project's own texture set (see assets.js), with the tile size in metres
// and tint its Unreal material instance uses. tex: the procedural fallback while those load.
const MATS = {
  floor: { tex: 'floor', pbr: 'floor', tile: 2.2, tint: [0.85, 0.85, 0.8] },
  wall: { tex: 'wall', pbr: 'wall', tile: 3.0, tint: [0.8, 0.82, 0.78] },
  concrete: { tex: 'concrete', pbr: 'concrete', tile: 4, tint: [0.7, 0.7, 0.7] },
  asphalt: { tex: 'asphalt', pbr: 'asphalt', tile: 5, tint: [1.0, 1.0, 1.0] },
  grass: { tex: 'grass', tile: 7 },
  metal: { tex: 'metal', pbr: 'metal', tile: 1.8, tint: [0.8, 0.8, 0.8], metalness: 0.5 },
  roof: { tex: 'roof', pbr: 'roof', tile: 4, tint: [0.65, 0.65, 0.65] },
  wood: { tex: 'wood', tile: 1.4 },
  fence: { tex: 'fence', tile: 3, transparent: true },
  bed: { color: 0x7d858c, rough: 0.5, metal: 0.6 }, sheet: { color: 0xa9b0b5 }, cabinet: { color: 0x44514e, rough: 0.55, metal: 0.4 }, desk: { color: 0x4f3d2c, rough: 0.7 },
  partition: { color: 0x5d646b, rough: 0.6 }, shelf: { color: 0x4b525a, rough: 0.5, metal: 0.5 }, lab: { color: 0xb8bcb8, rough: 0.35, metal: 0.2 }, hood: { color: 0x9aa3a6, rough: 0.3, metal: 0.8 },
  car: { color: 0x26323f, rough: 0.25, metal: 0.5 }, car2: { color: 0x4a2a24, rough: 0.3, metal: 0.5 }, burnt: { color: 0x191513, rough: 0.95 }, glass: { color: 0x0d1318, rough: 0.05, metal: 0.9 },
  ambulance: { color: 0xc9c9c0, rough: 0.3, metal: 0.3 }, sandbag: { color: 0x655a42 }, debris: { color: 0x34312c },
  container: { color: 0x3a4f5e, pbr: 'iron', tile: 2.5, tint: [0.45, 0.62, 0.78], metalness: 0.4 },
  container2: { color: 0x6a3328, pbr: 'iron', tile: 2.5, tint: [0.9, 0.6, 0.5], metalness: 0.4 },
  pole: { color: 0x2a2c30, rough: 0.45, metal: 0.8 }, trunk: { color: 0x2b2018 }, leaves: { color: 0x14221a },
  hull: { color: 0x3b4237, pbr: 'iron', tile: 2.5, tint: [0.5, 0.55, 0.45], metalness: 0.5 }, exit: { color: 0x22ff77, emissive: true, glow: 3 }, hazard: { color: 0xd6a21e, rough: 0.6 }, helipad: { color: 0x2d3036, pbr: 'concrete', tile: 4, tint: [0.35, 0.37, 0.4] },
  red: { color: 0xff2a1a, emissive: true, glow: 4 }, warm: { color: 0xffd9a0, emissive: true, glow: 3 }, cool: { color: 0xcfe3ff, emissive: true, glow: 3 },
  sodium: { color: 0xffa04a, emissive: true, glow: 3 }, blocker: { color: 0x5a1e1a, pbr: 'iron', tile: 2.5, tint: [0.75, 0.45, 0.4], metalness: 0.4 }, gurney: { color: 0x8e979c, rough: 0.4, metal: 0.7 },
};

// Material slots for the Unreal prop meshes, as DawnRunVisuals.cpp assigns them (MI_Metal, MI_Sheet, ...).
const BED = ['gurney', 'sheet', 'sheet'], CABINET = ['cabinet', 'gurney', 'hood'], WHEELCHAIR = ['hood', 'sheet', 'gurney'];
const IV = ['hood', 'gurney', 'sheet'], DRUM = ['container2', 'pole', 'hood'], CRATE = ['wood', 'wood', 'pole'];

// UVs in world units so one texture tiles the same on every box.
function scaleUV(g, w, h, d, tile) {
  const uv = g.attributes.uv;
  const dims = [[d, h], [d, h], [w, d], [w, d], [w, h], [w, h]];
  for (let f = 0; f < 6; f++) for (let k = 0; k < 4; k++) {
    const i = f * 4 + k;
    uv.setXY(i, uv.getX(i) * dims[f][0] / tile, uv.getY(i) * dims[f][1] / tile);
  }
}

function rng(seed) {
  let s = seed >>> 0;
  return () => { s = (s + 0x6d2b79f5) >>> 0; let t = s; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}

export const MARKERS = {
  insert: { Wreck: [-70.5, -6, 7], Street: [-112, -4, 0], CarPark: [-60, -40, 90], Lawn: [-60, 40, -90] },
  keycard: [[-30, 21], [-12, 21], [-30, -21], [-8, -20]],
  labs: [[10, 15], [10, -15]],
  wreck: [-62, 0], doors: [-37, 0],
  power: [[-6, 22], [-6, -22]],
  blockStairs: [41, -15], blockLift: [41, 15],
  roofGoal: [62, 0, 6], helipad: [72, 0, 6], bossSpawn: [76, -10, 6],
  safeDrops: [[-20, 1, 0], [20, -1, 0], [62, 12, 6]],
  zombieSpawns: [
    [-37, 22], [-23, 22], [-37, -22], [-23, -22], [-17, 22], [-3, 22], [-17, -22], [-3, -22],
    [3, 22], [17, 22], [3, -22], [17, -22], [23, 22], [37, 22], [23, -22], [37, -22], [38, 0], [0, 0],
    [-74, 18], [-74, -18], [-50, 18], [-50, -18], [-74, 0], [50, 22], [50, -23],
    [-112, 38], [-112, -38], [-112, 0], [-95, 30], [-95, -30], [-80, 40], [-80, -40],
    [-30, 38], [-30, -38], [10, 38], [10, -38], [50, 38], [50, -38], [78, 40], [78, -40],
  ].map(([x, y]) => [x, y, 0]).concat([[60, 18, 6], [60, -18, 6], [78, 18, 6], [78, -18, 6], [79, 0, 6]]),
  pickups: [[-30, 6], [-30, -6], [-10, 6], [-10, -6], [10, 6], [10, -6], [30, 6], [30, -6], [-15, 0], [25, 0], [-35, 14], [-5, -14],
    [-56, 14], [-56, -14], [-100, 20], [-100, -20], [-20, 35], [20, -35]].map(([x, y]) => [x, y, 0]).concat([[66, 16, 6], [66, -16, 6]]),
};

// Campus bounds for the nav grid.
const NX0 = -122, NY0 = -47, CELL = 0.5, NW = 416, NH = 188;

export class Level {
  constructor(scene) {
    this.scene = scene;
    this.group = new THREE.Group();
    scene.add(this.group);
    this.parts = new Map();
    this.solids = [];
    this.dynamic = [];
    this.lightDefs = [];
    this.stamp = 0;
    this.r = rng(42);
    this.build();
    this.finishMeshes();
    this.buildHash();
    this.buildNav();
    this.buildLights();
  }

  material(key) {
    const m = MATS[key];
    if (m.mat) return m.mat;
    const P = m.pbr && pbr(m.pbr);
    if (P) {
      m.mat = new THREE.MeshStandardMaterial({
        ...P, color: new THREE.Color().setRGB(...m.tint, THREE.LinearSRGBColorSpace),
        roughness: 1, metalness: m.metalness || 0, normalScale: new THREE.Vector2(1, 1),
      });
    } else if (m.tex) {
      const t = texture(m.tex, 1);
      m.mat = new THREE.MeshLambertMaterial({ map: t, transparent: !!m.transparent, alphaTest: m.transparent ? 0.4 : 0, side: m.transparent ? THREE.DoubleSide : THREE.FrontSide });
    } else if (m.emissive) {
      // Above 1.0 so the lamps reach the bloom pass.
      m.mat = new THREE.MeshBasicMaterial({ color: new THREE.Color(m.color).multiplyScalar(m.glow || 1), fog: false });
    } else {
      m.mat = new THREE.MeshStandardMaterial({ color: m.color, roughness: m.rough ?? 0.85, metalness: m.metal ?? 0 });
    }
    return m.mat;
  }

  // A box in game coordinates (centre, size). yaw in degrees turns x toward y, like Unreal.
  box(mat, cx, cy, cz, sx, sy, sz, { solid = true, yaw = 0, visible = true, shoot = true, tag } = {}) {
    if (visible) {
      const g = new THREE.BoxGeometry(sx, sz, sy);
      if (MATS[mat].tex || MATS[mat].pbr) scaleUV(g, sx, sz, sy, MATS[mat].tile);
      if (yaw) g.rotateY(yaw * D2R);
      g.translate(cx, cz, -cy);
      if (!this.parts.has(mat)) this.parts.set(mat, []);
      this.parts.get(mat).push(g);
    }
    if (solid) this.solid(cx, cy, cz, sx, sy, sz, yaw, shoot, tag);
  }

  solid(cx, cy, cz, sx, sy, sz, yaw = 0, shoot = true, tag) {
    const r = yaw * D2R, c = Math.cos(r), s = Math.sin(r);
    if (Math.abs(s) < 0.03 || Math.abs(c) < 0.03) {
      const ex = Math.abs(c) > 0.5 ? sx : sy, ey = Math.abs(c) > 0.5 ? sy : sx;
      this.solids.push({ x0: cx - ex / 2, x1: cx + ex / 2, y0: cy - ey / 2, y1: cy + ey / 2, z0: cz - sz / 2, z1: cz + sz / 2, shoot, tag });
      return;
    }
    // Turned box: a row of small boxes along its length.
    const long = Math.max(sx, sy), short = Math.min(sx, sy);
    const dir = sx >= sy ? [c, s] : [-s, c];
    const n = Math.max(1, Math.ceil(long / short));
    const seg = long / n, half = Math.max(seg, short) * 0.42;
    for (let i = 0; i < n; i++) {
      const t = -long / 2 + seg * (i + 0.5);
      const px = cx + dir[0] * t, py = cy + dir[1] * t;
      this.solids.push({ x0: px - half, x1: px + half, y0: py - half, y1: py + half, z0: cz - sz / 2, z1: cz + sz / 2, shoot, tag });
    }
  }

  // One of the Unreal project's prop meshes (SM_Prop_*), standing on z with its slots in `mats`.
  // Returns false when the models aren't loaded, so callers can fall back to boxes.
  model(name, x, y, z, mats, { yaw = 0, scale = 1 } = {}) {
    const parts = modelParts(name);
    if (!parts) return false;
    const sc = Array.isArray(scale) ? scale : [scale, scale, scale];
    for (const p of parts) {
      const g = p.geometry;
      g.scale(sc[0], sc[2], sc[1]);
      if (yaw) g.rotateY(yaw * D2R);
      g.translate(x, z, -y);
      const mat = mats[p.index] || mats[0];
      if (!this.parts.has(mat)) this.parts.set(mat, []);
      this.parts.get(mat).push(g);
    }
    return true;
  }

  cyl(mat, x, y, z0, h, rad, { solid = false, seg = 8 } = {}) {
    const g = new THREE.CylinderGeometry(rad, rad, h, seg);
    g.translate(x, z0 + h / 2, -y);
    if (!this.parts.has(mat)) this.parts.set(mat, []);
    this.parts.get(mat).push(g);
    if (solid) this.solids.push({ x0: x - rad, x1: x + rad, y0: y - rad, y1: y + rad, z0, z1: z0 + h, shoot: true });
  }

  wallX(mat, y, x1, x2, gaps = [], gap = 3, h = H, z0 = 0) {
    let start = x1;
    for (const g of [...gaps].sort((a, b) => a - b).concat([null])) {
      const end = g === null ? x2 : g - gap / 2;
      if (end - start > 0.05) this.box(mat, (start + end) / 2, y, z0 + h / 2, end - start, T, h);
      if (g !== null) {
        // lintel over the door
        this.box(mat, g, y, z0 + 3.0 + (h - 3.0) / 2, gap, T, h - 3.0, { solid: false });
        start = g + gap / 2;
      }
    }
  }

  wallY(mat, x, y1, y2, gaps = [], gap = 3, h = H, z0 = 0) {
    let start = y1;
    for (const g of [...gaps].sort((a, b) => a - b).concat([null])) {
      const end = g === null ? y2 : g - gap / 2;
      if (end - start > 0.05) this.box(mat, x, (start + end) / 2, z0 + h / 2, T, end - start, h);
      if (g !== null) {
        this.box(mat, x, g, z0 + 3.0 + (h - 3.0) / 2, T, gap, h - 3.0, { solid: false });
        start = g + gap / 2;
      }
    }
  }

  light(x, y, z, color, intensity, range, kind = 'room') {
    this.lightDefs.push({ x, y, z, color, intensity, range, kind });
  }

  build() {
    const r = this.r;
    // ---------- Hospital shell ----------
    this.box('floor', 0, 0, -0.1, 80, 50, 0.2);
    this.box('concrete', 0, 0, H + 0.1, 80.6, 50.6, 0.2, { solid: true });
    this.box('roof', 0, 0, H + 0.25, 80.6, 50.6, 0.1, { solid: false });
    this.wallX('wall', 25, -40, 40);
    this.wallX('wall', -25, -40, 40);
    this.wallY('wall', -40, -25, 25, [0], 6.0);
    this.wallY('wall', 40, -25, 25, [15, -15], 4.0);
    const ROOM_X = [-30, -10, 10, 30];
    this.wallX('wall', 3, -40, 40, ROOM_X);
    this.wallX('wall', -3, -40, 40, ROOM_X);
    for (const x of [-20, 0, 20]) {
      this.wallY('wall', x, 3, 25, [20]);
      this.wallY('wall', x, -25, -3, [-20]);
    }
    this.interior();

    // ---------- Grounds ----------
    this.box('grass', -18, 0, -0.15, 420, 300, 0.2, { solid: false });
    this.box('concrete', -58, 0, -0.04, 36, 40, 0.08, { solid: false });
    this.box('concrete', 61, 0, -0.04, 42, 50, 0.08, { solid: false });
    this.box('asphalt', -88, 0, -0.03, 12, 89, 0.06, { solid: false });
    this.box('asphalt', 0, 35, -0.03, 80, 14, 0.06, { solid: false });
    this.box('asphalt', 0, -35, -0.03, 80, 14, 0.06, { solid: false });
    // Campus fence (chain link: bullets pass, people don't)
    const C = [-120, 84, -45, 45];
    this.box('fence', (C[0] + C[1]) / 2, C[3], 1.5, C[1] - C[0], 0.1, 3, { shoot: false });
    this.box('fence', (C[0] + C[1]) / 2, C[2], 1.5, C[1] - C[0], 0.1, 3, { shoot: false });
    this.box('fence', C[0], 0, 1.5, 0.1, C[3] - C[2], 3, { shoot: false });
    this.box('fence', C[1], 0, 1.5, 0.1, C[3] - C[2], 3, { shoot: false });
    for (let x = C[0]; x <= C[1]; x += 6) { this.cyl('pole', x, C[3], 0, 3.1, 0.05); this.cyl('pole', x, C[2], 0, 3.1, 0.05); }
    for (let y = C[2]; y <= C[3]; y += 6) { this.cyl('pole', C[0], y, 0, 3.1, 0.05); this.cyl('pole', C[1], y, 0, 3.1, 0.05); }

    // ---------- M1: crash yard ----------
    this.box('hull', -62, 0, 1.1, 8, 3, 2.2);
    this.box('glass', -58.3, 0, 1.55, 0.5, 2.4, 0.9, { solid: false });
    this.box('hull', -67.5, 0.8, 1.0, 4, 1.6, 2.0);
    this.box('hull', -70.5, 1.2, 2.3, 2.2, 0.3, 1.8, { solid: false, yaw: 12 });
    this.box('metal', -61, 2.5, 2.4, 9, 0.25, 0.08, { solid: false, yaw: 28 });
    this.box('metal', -63, -2.8, 0.6, 7, 0.25, 0.08, { solid: false, yaw: -40 });
    this.cyl('metal', -61.5, 0, 2.2, 0.6, 0.25);
    [[-54, 8], [-54, -8], [-68, 10], [-68, -10], [-47, 3]].forEach(([x, y], i) => this.box('wood', x, y, 0.6, 1.5, 1.5, 1.2, { yaw: i * 23 }));
    for (let i = 0; i < 7; i++) this.box('sandbag', -58.5 + i * 1.1, -5, 0.3, 1.0, 0.6, 0.6, { yaw: (r() - 0.5) * 12 });
    for (let i = 0; i < 5; i++) this.box('sandbag', -58 + i * 1.1, -5, 0.85, 1.0, 0.55, 0.5, { solid: false, yaw: (r() - 0.5) * 12 });
    this.car('car', -47, -12.5, 25); this.car('burnt', -70, 12.5, -35); this.car('car2', -52, 11, 100); this.car('burnt', -66, -15.5, 170);
    this.box('ambulance', -45, 6.5, 1.3, 6.2, 2.3, 2.6, { yaw: 180 });
    this.box('red', -42.0, 6.5, 2.66, 0.3, 1.4, 0.12, { solid: false });
    this.box('wood', -73, 2, 0.45, 3.0, 1.2, 0.9, { yaw: 15 });
    this.box('debris', -74, 12, 0.5, 2.5, 2.0, 1.0);
    for (const [x, y] of [[-57, 14], [-72, -9], [-48, -16]]) this.box('wood', x, y, 0.4, 1.0, 0.8, 0.8, { yaw: r() * 90 });

    // ---------- Street and car park ----------
    [[-28, 33, 88], [-4, 33, 93], [35, 33, 270], [-16, -33, 91], [17, -33, 86], [44, -33, 272]].forEach(([x, y, yaw], i) => this.car(i % 3 === 1 ? 'burnt' : (i % 2 ? 'car2' : 'car'), x, y, yaw));
    [[-22, 92], [-4, 85], [19, 95]].forEach(([y, yaw], i) => this.car(i === 1 ? 'burnt' : 'car', -91, y, yaw));
    [[-36, 6.1, 'container'], [-27, 3.1, 'container2'], [6, 6.1, 'container'], [32, 6.1, 'container2']].forEach(([y, ln, m]) => this.box(m, -102, y, 1.3, 2.44, ln, 2.6, { yaw: (r() - 0.5) * 6 }));
    this.box('container', -102, -36, 3.9, 2.44, 6.1, 2.6, { solid: false, yaw: 3 });
    [[-79, 9, 90], [-79, -9, 90], [-88, 14, 20], [-88, -26, -15], [-30, 30, 0], [12, -30, 0], [-60, 22, 0], [-60, -22, 0]].forEach(([x, y, yaw]) => {
      this.box('concrete', x, y, 0.45, 3.0, 0.6, 0.9, { yaw });
      this.box('concrete', x, y, 0.98, 3.0, 0.3, 0.16, { yaw, solid: false });
    });
    for (const y of [-30, -10, 10, 30]) { this.cyl('pole', -82, y, 0, 7, 0.12); this.box('pole', -81.2, y, 6.9, 1.8, 0.2, 0.15, { solid: false }); this.box('sodium', -80.5, y, 6.8, 0.6, 0.3, 0.05, { solid: false }); if (y !== 10) this.light(-80.5, y, 6.5, 0xff9e52, 2.2, 26, 'sodium'); }
    for (const y of [-31, -18, -2, 13, 27]) { this.box('debris', -95, y, 0.45, 1.6, 1.1, 0.9, { yaw: r() * 90 }); this.cyl('metal', -95.2, y + 2, 0, 1.0, 0.35); }

    // ---------- M4: east annex ----------
    // Stair route from the south door: 15 steps of 0.4 m up to the roof deck at 6 m.
    for (let i = 0; i < 15; i++) this.box('concrete', 42.5 + i, -15, (i + 1) * 0.2, 1.0, 3.0, (i + 1) * 0.4, { tag: 'stairs' });
    this.box('metal', 49.5, -16.6, 4.0, 15, 0.08, 0.08, { solid: false });
    this.box('metal', 49.5, -13.4, 4.0, 15, 0.08, 0.08, { solid: false });
    // Lift cage at the north door, a bridge from its top to the deck.
    this.box('metal', 44, 17.2, 3.5, 4.4, T, 7);
    this.box('metal', 44, 12.8, 3.5, 4.4, T, 7);
    this.box('metal', 46.2, 15, 2.85, T, 4.4, 5.7);
    this.box('concrete', 51.6, 15, 5.85, 11, 3, 0.3);
    this.box('metal', 51.6, 16.55, 6.6, 11, 0.08, 0.08, { solid: false });
    this.box('metal', 51.6, 13.45, 6.6, 11, 0.08, 0.08, { solid: false });
    for (const x of [48, 52, 56]) { this.cyl('pole', x, 16.2, 0, 5.7, 0.15, { solid: true }); this.cyl('pole', x, 13.8, 0, 5.7, 0.15, { solid: true }); }
    // ---------- M5: roof deck ----------
    this.box('roof', 68.5, 0, 5.85, 23, 40, 0.3);
    for (const x of [59, 68.5, 78]) for (const y of [-18, -6, 6, 18]) this.cyl('concrete', x, y, 0, 5.7, 0.35, { solid: true, seg: 6 });
    const PAR = 1.2;
    this.box('concrete', 68.5, 20, 6 + PAR / 2, 23, T, PAR);
    this.box('concrete', 68.5, -20, 6 + PAR / 2, 23, T, PAR);
    this.box('concrete', 80, 0, 6 + PAR / 2, T, 40, PAR);
    for (const [y1, y2] of [[-20, -16.75], [-13.25, 13.25], [16.75, 20]]) this.box('concrete', 57, (y1 + y2) / 2, 6 + PAR / 2, T, y2 - y1, PAR);
    this.box('helipad', 72, 0, 6.02, 8, 8, 0.04, { solid: false });
    this.box('hazard', 72, 0, 6.045, 0.5, 4.5, 0.01, { solid: false });
    this.box('hazard', 70.5, 0, 6.045, 0.5, 4.5, 0.01, { solid: false });
    this.box('hazard', 73.5, 0, 6.045, 0.5, 4.5, 0.01, { solid: false });
    this.box('hazard', 72, 0, 6.045, 3.5, 0.5, 0.01, { solid: false });
    for (const [x, y] of [[63, 8], [63, -8], [76, 14], [76, -14]]) this.box('metal', x, y, 6.6, 1.6, 1.6, 1.2, { tag: 'vent' });
    for (const [x, y] of [[57.3, 15], [57.3, -15], [79.5, 0]]) this.light(x, y, 7.5, 0xff3322, 1.4, 12, 'red');
    this.light(64, 10, 10, 0xff9e52, 2.4, 30, 'sodium');
    this.light(74, -6, 10, 0xff9e52, 2.4, 30, 'sodium');
    this.light(48, -15, 6, 0xff9e52, 1.8, 20, 'sodium');
    this.light(44, 15, 8, 0xff9e52, 1.8, 18, 'sodium');
    this.cyl('pole', 64, 10.5, 6, 4, 0.08); this.cyl('pole', 74, -6.5, 6, 4, 0.08);

    // Outside lights round the yard
    this.light(-62, 6, 6, 0xff9e52, 2.2, 24, 'sodium');
    this.light(-50, -6, 6, 0xff9e52, 2.0, 22, 'sodium');
    this.cyl('pole', -62, 6.6, 0, 6, 0.1); this.cyl('pole', -50, -6.6, 0, 6, 0.1);
    this.light(-39, 0, 3.4, 0xff3322, 1.5, 12, 'red');
    this.light(39, 15, 3.4, 0xff3322, 1.3, 10, 'red');
    this.light(39, -15, 3.4, 0xff3322, 1.3, 10, 'red');

    // Trees and skyline
    this.trees();
    this.skyline();
  }

  car(mat, x, y, yaw) {
    this.box(mat, x, y, 0.55, 4.4, 1.9, 0.8, { yaw });
    const c = Math.cos(yaw * D2R), s = Math.sin(yaw * D2R);
    this.box(mat === 'burnt' ? 'burnt' : 'glass', x - c * 0.3, y - s * 0.3, 1.25, 2.3, 1.7, 0.6, { yaw, solid: true });
  }

  interior() {
    const r = this.r;
    // Ward: beds
    for (const sgn of [1, -1]) {
      for (const x of [-37, -33, -27, -23]) for (const y of [8.5, 15.5]) {
        if (this.model('SM_Prop_Bed', x, sgn * y, 0, BED, { yaw: sgn > 0 ? 0 : 180 })) {
          this.box('bed', x, sgn * y, 0.3, 1.0, 2.0, 0.6, { visible: false });
          if (x === -33 || x === -23) { this.model('SM_Prop_IVStand', x + 0.75, sgn * (y + 0.7), 0, IV, { yaw: x * 7 }); this.solid(x + 0.75, sgn * (y + 0.7), 0.9, 0.3, 0.3, 1.8); }
        } else {
          this.box('bed', x, sgn * y, 0.3, 1.0, 2.0, 0.6);
          this.box('sheet', x, sgn * y + 0.2, 0.65, 0.95, 1.5, 0.1, { solid: false });
          this.box('bed', x, sgn * (y + 1.0), 0.6, 1.0, 0.08, 1.2, { solid: false });
        }
      }
      if (this.model('SM_Prop_Cabinet', -30, sgn * 12, 0, CABINET, { yaw: 90 })) this.box('cabinet', -30, sgn * 12, 0.9, 0.6, 0.8, 1.8, { visible: false });
      else this.box('cabinet', -30, sgn * 12, 0.5, 0.8, 0.5, 1.0);
      if (this.model('SM_Prop_Wheelchair', -35, sgn * 12, 0, WHEELCHAIR, { yaw: sgn * 35 })) this.solid(-35, sgn * 12, 0.5, 0.7, 0.7, 1.0);
      // Offices
      for (const [x, y] of [[-16, 9], [-11, 9], [-6, 9.5], [-16, 14.5], [-11, 14.5], [-5.5, 15]]) {
        this.box('desk', x, sgn * y, 0.375, 1.6, 0.8, 0.75);
        this.box('partition', x, sgn * (y + 1), 0.7, 1.8, 0.08, 1.4);
      }
      this.box('cabinet', -19.5, sgn * 7.6, 0.65, 0.6, 3.2, 1.3);
      this.box('cabinet', -0.5, sgn * 7.6, 0.65, 0.6, 3.2, 1.3);
      // Labs
      for (const [x, y] of [[5.5, 10.5], [14.5, 10.5], [5.5, 19.5], [14.5, 19.5]]) this.box('lab', x, sgn * y, 0.45, 4, 1.2, 0.9);
      for (const x of [8, 12]) this.box('hood', x, sgn * 24.4, 1.1, 2.1, 0.85, 2.2);
      // Stair cores and the east store rooms
      this.box('concrete', 30, sgn * 21.5, 2, 6, 6, 4);
      const crate = (cx, cy, size, yaw = 0) => {
        if (this.model('SM_Prop_Crate', cx, cy, 0, CRATE, { yaw, scale: size / 0.8 })) this.box('wood', cx, cy, size * 0.44, size, size, size * 0.88, { yaw, visible: false });
        else this.box('wood', cx, cy, size / 2, size, size, size, { yaw });
      };
      crate(24, sgn * 9, 1.2);
      crate(24.2, sgn * 10.3, 0.9, 20);
      crate(35.5, sgn * 8, 1.2);
      for (const [dx, dy] of [[37.2, 8.4], [37.3, 9.2]]) if (this.model('SM_Prop_Drum', dx, sgn * dy, 0, DRUM, { yaw: dx * 40 })) this.solid(dx, sgn * dy, 0.45, 0.6, 0.6, 0.9);
      this.box('wood', 33, sgn * 12.5, 0.55, 3, 0.35, 1.1, { yaw: 35 * sgn });
    }
    // Pharmacy shelving (south offices) and counter
    for (const y of [-9, -13, -17]) this.box('shelf', -14, y, 1.05, 6, 0.6, 2.1);
    this.box('desk', -6, -7, 0.55, 4, 0.8, 1.1);
    // Corridor: gurneys and barricades
    [[-24, 2, 4], [-4, -2, -6], [16, 2, 8], [34, -2, -3]].forEach(([x, y, yaw]) => {
      if (this.model('SM_Prop_Bed', x, y, 0, BED, { yaw: yaw + 90, scale: [0.72, 0.98, 0.9] })) this.box('gurney', x, y, 0.45, 2.0, 0.7, 0.9, { yaw, visible: false });
      else this.box('gurney', x, y, 0.45, 2.0, 0.7, 0.9, { yaw });
    });
    [[-13, -2.6, 30], [26, 2.6, -70]].forEach(([x, y, yaw]) => { if (this.model('SM_Prop_Wheelchair', x, y, 0, WHEELCHAIR, { yaw })) this.solid(x, y, 0.5, 0.7, 0.7, 1.0); });
    [[-26.5, 1.5], [5, -1.5], [21.5, 1.5]].forEach(([x, y]) => this.box('wood', x, y, 0.55, 3, 0.4, 1.1, { yaw: 90 }));
    // Exit signs
    for (const [x, y, side] of [[-39.75, 0, 1], [39.75, 15, 0], [39.75, -15, 0]]) this.box('exit', x, y, 3.3, 0.08, 0.9, 0.3, { solid: false });
    // Ceiling lights (fixtures) and their lights
    for (const x of [-30, -10, 10, 30]) for (const y of [14, -14]) {
      this.box('warm', x, y, H - 0.02, 1.4, 0.4, 0.04, { solid: false });
      this.light(x, y, 3.6, 0xffc98a, 1.5, 13, 'room');
    }
    for (const x of [-35, -20, -5, 5, 20, 35]) {
      this.box('cool', x, 0, H - 0.02, 1.4, 0.3, 0.04, { solid: false });
      this.light(x, 0, 3.6, 0xbcd4ff, 1.1, 11, 'corridor');
    }
    for (const sgn of [1, -1]) this.light(10, sgn * 3.2, 3.4, 0xff3322, 1.0, 8, 'red');
    // Litter on the floor
    for (let i = 0; i < 60; i++) {
      const x = -38 + r() * 76, y = (r() - 0.5) * 48;
      this.box(r() < 0.5 ? 'sheet' : 'debris', x, y, 0.02, 0.3 + r() * 0.5, 0.2 + r() * 0.4, 0.03, { solid: false, yaw: r() * 180 });
    }
  }

  trees() {
    const r = rng(11);
    const trunk = [], crown = [];
    for (let i = 0; i < 90; i++) {
      const edge = r() * 2 * (204 + 90);
      let x, y;
      if (edge < 204) { x = -120 + edge; y = (r() < 0.5 ? -1 : 1) * (49 + r() * 11); }
      else if (edge < 408) { x = -120 + edge - 204; y = (r() < 0.5 ? -1 : 1) * (60 + r() * 15); }
      else { x = r() < 0.5 ? -124 - r() * 10 : 88 + r() * 10; y = -45 + r() * 90; }
      const h = 5 + r() * 4, d = 3 + r() * 2.5;
      const t = new THREE.CylinderGeometry(0.18, 0.28, h * 0.5, 6); t.translate(x, h * 0.25, -y); trunk.push(t);
      const c = new THREE.ConeGeometry(d * 0.6, h * 0.8, 7); c.translate(x, h * 0.5 + h * 0.35, -y); crown.push(c);
      const c2 = new THREE.ConeGeometry(d * 0.45, h * 0.6, 7); c2.translate(x, h * 0.95, -y); crown.push(c2);
    }
    this.parts.set('trunk', (this.parts.get('trunk') || []).concat(trunk));
    this.parts.set('leaves', (this.parts.get('leaves') || []).concat(crown));
  }

  skyline() {
    const r = rng(23), geos = [];
    for (let i = 0; i < 46; i++) {
      const a = r() * Math.PI * 2;
      const x = -18 + Math.cos(a) * (180 + r() * 140), y = Math.sin(a) * (110 + r() * 150);
      const sx = 18 + r() * 22, sy = 18 + r() * 22, h = 12 + r() * 43;
      const g = new THREE.BoxGeometry(sx, h, sy);
      const uv = g.attributes.uv;
      for (let k = 0; k < uv.count; k++) uv.setXY(k, uv.getX(k) * sx / 40, uv.getY(k) * h / 40);
      g.translate(x, h / 2, -y);
      geos.push(g);
    }
    const mat = new THREE.MeshBasicMaterial({ map: windowsTexture(5), fog: false, color: 0x9aa0aa });
    const m = new THREE.Mesh(mergeGeometries(geos), mat);
    this.group.add(m);
    // City fires glowing on the horizon
    const glow = new THREE.SpriteMaterial({ map: radialTexture('rgba(255,120,40,0.9)', 'rgba(255,60,10,0)'), fog: false, blending: THREE.AdditiveBlending, depthWrite: false });
    for (let i = 0; i < 8; i++) {
      const a = r() * Math.PI * 2;
      const s = new THREE.Sprite(glow);
      s.position.copy(V(-18 + Math.cos(a) * (150 + r() * 110), Math.sin(a) * (100 + r() * 120), 6));
      s.scale.set(60, 30, 1);
      this.group.add(s);
    }
  }

  finishMeshes() {
    for (const [key, geos] of this.parts) {
      const g = mergeGeometries(geos.map((x) => x.index ? x : x), false);
      const mesh = new THREE.Mesh(g, this.material(key));
      mesh.matrixAutoUpdate = false;
      if (!MATS[key].emissive && !MATS[key].transparent) { mesh.castShadow = true; mesh.receiveShadow = true; }
      this.group.add(mesh);
      geos.forEach((x) => x.dispose());
    }
    this.parts.clear();

    // The lift platform (moves)
    this.lift = { x: 44, y: 15, z: 0, rise: 6, speed: 1.4, empty: 0, halfway: false };
    const lg = new THREE.BoxGeometry(4, 0.3, 4);
    scaleUV(lg, 4, 0.3, 4, 2);
    this.liftMesh = new THREE.Mesh(lg, this.material('metal'));
    this.group.add(this.liftMesh);
    this.liftSolid = { x0: 42.05, x1: 45.95, y0: 13.05, y1: 16.95, z0: -0.3, z1: 0, shoot: true };
    this.dynamic.push(this.liftSolid);
    this.updateLift(0, null);

    // Blockers (rubble filling an east door), turned on by the M4 version.
    this.blockers = {};
    for (const [name, [x, y]] of [['stairs', MARKERS.blockStairs], ['lift', MARKERS.blockLift]]) {
      const g = new THREE.BoxGeometry(2, 4, 6);
      const mesh = new THREE.Mesh(g, this.material('blocker'));
      mesh.position.copy(V(x, y, 2));
      mesh.visible = false;
      this.group.add(mesh);
      const s = { x0: x - 1, x1: x + 1, y0: y - 3, y1: y + 3, z0: 0, z1: 4, shoot: true, off: true };
      this.dynamic.push(s);
      this.blockers[name] = { mesh, solid: s };
    }

    // Sky dome with a gradient that the clock moves toward dawn.
    const sky = new THREE.SphereGeometry(600, 24, 12);
    this.skyMat = new THREE.ShaderMaterial({
      side: THREE.BackSide, depthWrite: false, fog: false,
      uniforms: { dawn: { value: 0 } },
      vertexShader: 'varying vec3 vP; void main(){ vP = normalize(position); gl_Position = projectionMatrix * modelViewMatrix * vec4(position,1.0); }',
      fragmentShader: `uniform float dawn; varying vec3 vP;
        void main(){ float h = clamp(vP.y, -0.2, 1.0);
          vec3 night = mix(vec3(0.035,0.045,0.08), vec3(0.008,0.01,0.025), smoothstep(0.0,0.6,h));
          vec3 morn = mix(vec3(0.85,0.42,0.22), vec3(0.18,0.24,0.42), smoothstep(0.0,0.5,h));
          float east = smoothstep(-0.3, 1.0, vP.x);
          vec3 c = mix(night, morn, dawn * (0.35 + 0.65 * east) * (1.0 - smoothstep(0.1, 0.8, h) * 0.5));
          gl_FragColor = vec4(c, 1.0); }`,
    });
    this.skyMesh = new THREE.Mesh(sky, this.skyMat);
    this.scene.add(this.skyMesh);
    // Stars
    const sr = rng(9), pts = [];
    for (let i = 0; i < 700; i++) {
      const a = sr() * Math.PI * 2, e = 0.08 + sr() * 1.4;
      pts.push(Math.cos(a) * Math.cos(e) * 550, Math.sin(e) * 550, Math.sin(a) * Math.cos(e) * 550);
    }
    const sg = new THREE.BufferGeometry();
    sg.setAttribute('position', new THREE.Float32BufferAttribute(pts, 3));
    this.starMat = new THREE.PointsMaterial({ color: 0xffffff, size: 1.4, sizeAttenuation: false, fog: false, transparent: true, opacity: 0.8 });
    this.scene.add(new THREE.Points(sg, this.starMat));
    // Moon
    const moon = new THREE.Mesh(new THREE.SphereGeometry(14, 16, 12), new THREE.MeshBasicMaterial({ color: new THREE.Color(0xdfe6ee).multiplyScalar(2.2), fog: false }));
    const p = 35 * D2R, yw = 40 * D2R;
    moon.position.copy(V(-Math.cos(p) * Math.cos(yw) * 500, -Math.cos(p) * Math.sin(yw) * 500, Math.sin(p) * 500));
    this.scene.add(moon);
    this.moonDir = moon.position.clone().normalize();
  }

  setDawn(t) {
    this.skyMat.uniforms.dawn.value = t;
    this.starMat.opacity = 0.8 * (1 - t);
  }

  setBlocker(name, on) {
    const b = this.blockers[name];
    b.mesh.visible = on;
    b.solid.off = !on;
    this.navDirty = true;
  }

  // ---------- Lift ----------
  updateLift(dt, riders) {
    const L = this.lift;
    let rider = false;
    if (riders) for (const p of riders) {
      if (Math.abs(p.x - L.x) < 2 && Math.abs(p.y - L.y) < 2 && p.z > L.z - 0.2 && p.z - L.z < 2) { rider = true; break; }
    }
    L.empty = rider ? 0 : L.empty + dt;
    const prev = L.z;
    if (rider) L.z = Math.min(L.rise, L.z + L.speed * dt);
    else if (L.empty > 4) L.z = Math.max(0, L.z - L.speed * dt);
    L.dz = L.z - prev;
    this.liftSolid.z1 = L.z;
    this.liftSolid.z0 = L.z - 0.3;
    this.liftMesh.position.copy(V(L.x, L.y, L.z - 0.15));
    let half = false;
    if (!L.halfway && L.z > L.rise * 0.5) { L.halfway = true; half = true; }
    return half;
  }

  // ---------- Collision ----------
  buildHash() {
    this.hash = new Map();
    this.solids.forEach((s, i) => {
      s.id = i;
      for (let ix = Math.floor(s.x0 / 8); ix <= Math.floor(s.x1 / 8); ix++)
        for (let iy = Math.floor(s.y0 / 8); iy <= Math.floor(s.y1 / 8); iy++) {
          const k = ix * 4096 + iy;
          if (!this.hash.has(k)) this.hash.set(k, []);
          this.hash.get(k).push(s);
        }
    });
    this.seen = new Uint32Array(this.solids.length);
    this.out = [];
  }

  query(x, y, r) {
    const out = this.out;
    out.length = 0;
    const st = ++this.stamp;
    for (let ix = Math.floor((x - r) / 8); ix <= Math.floor((x + r) / 8); ix++)
      for (let iy = Math.floor((y - r) / 8); iy <= Math.floor((y + r) / 8); iy++) {
        const list = this.hash.get(ix * 4096 + iy);
        if (!list) continue;
        for (const s of list) if (this.seen[s.id] !== st) { this.seen[s.id] = st; out.push(s); }
      }
    for (const s of this.dynamic) if (!s.off) out.push(s);
    return out;
  }

  // Highest surface under a circle footprint that is no more than a step above the feet.
  floorAt(x, y, z, r) {
    let best = 0;
    for (const s of this.query(x, y, r)) {
      if (x + r <= s.x0 || x - r >= s.x1 || y + r <= s.y0 || y - r >= s.y1) continue;
      if (s.z1 <= z + STEP + 0.001 && s.z1 > best) best = s.z1;
    }
    return best;
  }

  // Lowest ceiling above the head.
  ceilingAt(x, y, z, r) {
    let best = Infinity;
    for (const s of this.query(x, y, r)) {
      if (x + r <= s.x0 || x - r >= s.x1 || y + r <= s.y0 || y - r >= s.y1) continue;
      if (s.z0 >= z + STEP && s.z0 < best) best = s.z0;
    }
    return best;
  }

  // Pushes a standing cylinder (as a square) out of anything it walks into.
  collide(p, r, h) {
    let hit = false;
    for (let it = 0; it < 3; it++) {
      let any = false;
      for (const s of this.query(p.x, p.y, r)) {
        if (s.z1 <= p.z + STEP || s.z0 >= p.z + h) continue;
        const ox = Math.min(p.x + r - s.x0, s.x1 - (p.x - r));
        const oy = Math.min(p.y + r - s.y0, s.y1 - (p.y - r));
        if (ox <= 0 || oy <= 0) continue;
        if (ox < oy) p.x += p.x < (s.x0 + s.x1) / 2 ? -ox : ox;
        else p.y += p.y < (s.y0 + s.y1) / 2 ? -oy : oy;
        any = hit = true;
      }
      if (!any) break;
    }
    return hit;
  }

  // Ray against walls and props. o and d are game-space {x,y,z}; d is unit. Returns distance or Infinity.
  raycast(o, d, max = 200) {
    let best = max;
    const test = (s) => {
      if (!s.shoot || s.off) return;
      let t0 = 0, t1 = best;
      for (const [oa, da, a0, a1] of [[o.x, d.x, s.x0, s.x1], [o.y, d.y, s.y0, s.y1], [o.z, d.z, s.z0, s.z1]]) {
        if (Math.abs(da) < 1e-9) { if (oa < a0 || oa > a1) return; continue; }
        let ta = (a0 - oa) / da, tb = (a1 - oa) / da;
        if (ta > tb) { const q = ta; ta = tb; tb = q; }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) return;
      }
      if (t0 < best) best = t0;
    };
    // Walk the hash cells along the ray so long shots stay cheap.
    const st = ++this.stamp;
    const steps = Math.ceil(best / 4);
    for (let i = 0; i <= steps; i++) {
      const t = Math.min(i * 4, best);
      if (t > best) break;
      const x = o.x + d.x * t, y = o.y + d.y * t;
      for (let ix = Math.floor((x - 4) / 8); ix <= Math.floor((x + 4) / 8); ix++)
        for (let iy = Math.floor((y - 4) / 8); iy <= Math.floor((y + 4) / 8); iy++) {
          const list = this.hash.get(ix * 4096 + iy);
          if (list) for (const s of list) if (this.seen[s.id] !== st) { this.seen[s.id] = st; test(s); }
        }
    }
    for (const s of this.dynamic) test(s);
    if (o.z + d.z * best < 0 && d.z < 0) best = Math.min(best, -o.z / d.z);
    return best;
  }

  // ---------- Zombie navigation: a flow field over two layers (ground and roof deck) ----------
  layerOf(x, y, z) {
    if (x > 41.5 && x < 57.2 && y > -16.6 && y < -13.4) return 0; // the stairs belong to the ground layer
    return z > 3 ? 1 : 0;
  }

  cellOf(x, y) {
    const cx = Math.floor((x - NX0) / CELL), cy = Math.floor((y - NY0) / CELL);
    if (cx < 0 || cy < 0 || cx >= NW || cy >= NH) return -1;
    return cy * NW + cx;
  }

  buildNav() {
    const N = NW * NH;
    this.walk = [new Uint8Array(N), new Uint8Array(N)];
    this.dist = [new Uint16Array(N), new Uint16Array(N)];
    this.queue = new Int32Array(N * 2);
    this.rasterNav();
  }

  rasterNav() {
    const [w0, w1] = this.walk;
    w0.fill(1); w1.fill(0);
    const inflate = 0.3;
    const mark = (arr, s, val) => {
      const ax = Math.max(0, Math.floor((s.x0 - inflate - NX0) / CELL)), bx = Math.min(NW - 1, Math.floor((s.x1 + inflate - NX0) / CELL));
      const ay = Math.max(0, Math.floor((s.y0 - inflate - NY0) / CELL)), by = Math.min(NH - 1, Math.floor((s.y1 + inflate - NY0) / CELL));
      for (let y = ay; y <= by; y++) for (let x = ax; x <= bx; x++) arr[y * NW + x] = val;
    };
    // Outside the campus fence is closed.
    for (let y = 0; y < NH; y++) for (let x = 0; x < NW; x++) {
      const gx = NX0 + (x + 0.5) * CELL, gy = NY0 + (y + 0.5) * CELL;
      if (gx < -119.6 || gx > 83.6 || gy < -44.6 || gy > 44.6) w0[y * NW + x] = 0;
      // Roof layer: deck and bridge.
      const deck = gx > 57.2 && gx < 79.8 && gy > -19.8 && gy < 19.8;
      const bridge = gx > 46.3 && gx < 57.3 && gy > 13.7 && gy < 16.3;
      if (deck || bridge) w1[y * NW + x] = 1;
    }
    for (const s of this.solids.concat(this.dynamic.filter((d) => !d.off && d !== this.liftSolid))) {
      if (s.tag === 'stairs') continue;
      if (s.z0 < 1.6 && s.z1 > STEP) mark(w0, s, 0);
      if (s.z0 < 7.6 && s.z1 > 6 + STEP) mark(w1, s, 0);
    }
    // Stairs are walkable on the ground layer (side rails aside).
    for (let y = 0; y < NH; y++) for (let x = 0; x < NW; x++) {
      const gx = NX0 + (x + 0.5) * CELL, gy = NY0 + (y + 0.5) * CELL;
      if (gx > 41.9 && gx < 57.1 && gy > -16.2 && gy < -13.8) w0[y * NW + x] = 1;
      else if (gx > 42 && gx < 57.4 && gy > -16.8 && gy < -13.2) w0[y * NW + x] = 0;
    }
    this.navDirty = false;
    this.navTarget = -1;
  }

  // Breadth-first flood from the target over both layers.
  updateFlow(tx, ty, tz) {
    if (this.navDirty) this.rasterNav();
    const L = this.layerOf(tx, ty, tz);
    let c = this.cellOf(tx, ty);
    if (c < 0) return;
    const key = c * 2 + L;
    if (key === this.navTarget) return;
    this.navTarget = key;
    const [d0, d1] = this.dist, [w0, w1] = this.walk;
    d0.fill(65535); d1.fill(65535);
    const q = this.queue;
    let head = 0, tail = 0;
    (L ? d1 : d0)[c] = 0;
    q[tail++] = c * 2 + L;
    const stairTop0 = (cell) => { const x = cell % NW, y = (cell / NW) | 0; const gx = NX0 + (x + 0.5) * CELL, gy = NY0 + (y + 0.5) * CELL; return gx > 56.4 && gx < 57.6 && gy > -16.2 && gy < -13.8; };
    while (head < tail) {
      const k = q[head++], cell = k >> 1, l = k & 1;
      const d = (l ? d1 : d0)[cell] + 1, w = l ? w1 : w0, dd = l ? d1 : d0;
      const x = cell % NW;
      if (x > 0 && w[cell - 1] && dd[cell - 1] > d) { dd[cell - 1] = d; q[tail++] = (cell - 1) * 2 + l; }
      if (x < NW - 1 && w[cell + 1] && dd[cell + 1] > d) { dd[cell + 1] = d; q[tail++] = (cell + 1) * 2 + l; }
      if (cell >= NW && w[cell - NW] && dd[cell - NW] > d) { dd[cell - NW] = d; q[tail++] = (cell - NW) * 2 + l; }
      if (cell < (NH - 1) * NW && w[cell + NW] && dd[cell + NW] > d) { dd[cell + NW] = d; q[tail++] = (cell + NW) * 2 + l; }
      // Link between the top of the stairs and the deck.
      if (stairTop0(cell)) {
        const o = l ? 0 : 1, od = o ? d1 : d0, ow = o ? w1 : w0;
        for (const n of [cell, cell + 1, cell + 2, cell - 1]) if (ow[n] && od[n] > d) { od[n] = d; q[tail++] = n * 2 + o; }
      }
    }
  }

  // Direction (game x,y) a zombie at p should walk, or null when it has no path.
  flowDir(x, y, z) {
    const L = this.layerOf(x, y, z);
    const c = this.cellOf(x, y);
    if (c < 0) return null;
    let dd = this.dist[L], w = this.walk[L];
    let best = dd[c], bx = 0, by = 0;
    // On the top step the deck counts as a neighbour.
    const cxi = c % NW;
    for (let oy = -1; oy <= 1; oy++) for (let ox = -1; ox <= 1; ox++) {
      if (!ox && !oy) continue;
      const n = c + oy * NW + ox;
      if (cxi + ox < 0 || cxi + ox >= NW || n < 0 || n >= NW * NH || !w[n]) continue;
      if (ox && oy && (!w[c + ox] || !w[c + oy * NW])) continue;
      const v = dd[n] + (ox && oy ? 0.4 : 0);
      if (v < best) { best = v; bx = ox; by = oy; }
    }
    if (L === 0 && x > 56.3 && x < 57.6 && y > -16.2 && y < -13.8 && this.dist[1][c + 2] < best) { bx = 1; by = 0; best = this.dist[1][c + 2]; }
    if (L === 1 && x < 57.8 && x > 56.8 && y > -16.2 && y < -13.8 && this.dist[0][c - 2] < best) { bx = -1; by = 0; best = this.dist[0][c - 2]; }
    if (!bx && !by) return dd[c] === 0 ? { x: 0, y: 0, d: 0 } : null;
    const l = Math.hypot(bx, by);
    return { x: bx / l, y: by / l, d: dd[c] };
  }

  walkable(x, y, z) {
    const c = this.cellOf(x, y);
    return c >= 0 && !!this.walk[this.layerOf(x, y, z)][c];
  }

  // ---------- Lights ----------
  buildLights() {
    // Fake light pools on the floor for every light; a few real point lights follow the player.
    const pool = radialTexture('rgba(255,255,255,0.55)', 'rgba(255,255,255,0)');
    for (const L of this.lightDefs) {
      const floorZ = L.x > 56.8 && L.z > 6.5 ? 6.03 : 0.03;
      const size = Math.min(L.range * 0.9, 14);
      const m = new THREE.Mesh(new THREE.PlaneGeometry(size, size), new THREE.MeshBasicMaterial({ map: pool, color: new THREE.Color(L.color).multiplyScalar(L.kind === 'red' ? 0.5 : 0.35), transparent: true, blending: THREE.AdditiveBlending, depthWrite: false, fog: true }));
      m.rotation.x = -Math.PI / 2;
      m.position.copy(V(L.x, L.y, floorZ));
      this.group.add(m);
      L.pool = m;
      // Halo sprite on the fixture
      const s = new THREE.Sprite(new THREE.SpriteMaterial({ map: pool, color: L.color, blending: THREE.AdditiveBlending, depthWrite: false, transparent: true, opacity: 0.7 }));
      s.position.copy(V(L.x, L.y, L.z + 0.2));
      s.scale.setScalar(L.kind === 'red' ? 1.2 : 1.6);
      this.group.add(s);
      L.halo = s;
      L.phase = Math.random() * 10;
      L.flicker = L.kind === 'room' && Math.random() < 0.3;
    }
    this.pointLights = [];
    for (let i = 0; i < 6; i++) {
      const p = new THREE.PointLight(0xffffff, 0, 10, 1.6);
      this.scene.add(p);
      this.pointLights.push(p);
    }
    // Glows on pickups and objectives share a second fixed pool, so the number of lights never
    // changes during play (a change makes every material recompile, which shows as a hitch).
    this.glows = [];
    this.glowLights = [];
    for (let i = 0; i < 4; i++) {
      const p = new THREE.PointLight(0xffffff, 0, 5, 1.5);
      this.scene.add(p);
      this.glowLights.push(p);
    }
    this.lightTimer = 0;
  }

  // Light shafts (High and Ultra): a soft additive cone under each lamp, so the light reads in the haze.
  addShafts() {
    const vert = /* glsl */`
      varying float vH; varying vec3 vN; varying vec3 vV;
      #include <fog_pars_vertex>
      void main() {
        vH = uv.y;
        vec4 mvPosition = modelViewMatrix * vec4(position, 1.0);
        vN = normalize(normalMatrix * normal); vV = normalize(-mvPosition.xyz);
        gl_Position = projectionMatrix * mvPosition;
        #include <fog_vertex>
      }`;
    const frag = /* glsl */`
      uniform vec3 uColor; uniform float uK;
      varying float vH; varying vec3 vN; varying vec3 vV;
      #include <fog_pars_fragment>
      void main() {
        // Clamp before pow: interpolation can push vH a hair below zero at the cone's rim, and
        // pow() of a negative number is NaN on Apple GPUs, which bloom spreads into black squares.
        float edge = pow(clamp(abs(dot(vN, vV)), 0.0, 1.0), 2.2);
        float a = max(uK, 0.0) * pow(clamp(vH, 0.0, 1.0), 1.6) * edge;
        gl_FragColor = vec4(uColor * a, 1.0);
        #include <fog_fragment>
      }`;
    this.shafts = [];
    for (const L of this.lightDefs) {
      if (L.kind === 'red') continue;
      const floorZ = L.x > 56.8 && L.z > 6.5 ? 6.03 : 0.03;
      const h = L.z - floorZ;
      const r = L.kind === 'sodium' ? Math.min(3.4, h * 0.5) : 1.7;
      const g = new THREE.CylinderGeometry(0.18, r, h, 20, 1, true);
      const m = new THREE.ShaderMaterial({
        uniforms: THREE.UniformsUtils.merge([THREE.UniformsLib.fog, { uColor: { value: new THREE.Color(L.color) }, uK: { value: 0 } }]),
        vertexShader: vert, fragmentShader: frag, transparent: true, depthWrite: false, blending: THREE.AdditiveBlending, fog: true,
      });
      const mesh = new THREE.Mesh(g, m);
      mesh.position.copy(V(L.x, L.y, floorZ + h / 2));
      mesh.renderOrder = 2;
      this.group.add(mesh);
      L.shaft = mesh; L.shaftK = L.kind === 'sodium' ? 0.16 : 0.09;
      this.shafts.push(mesh);
    }
  }

  addGlow(obj, color, intensity, range, y = 0) {
    const gl = { obj, color, intensity, range, y, pos: new THREE.Vector3() };
    this.glows.push(gl);
    return gl;
  }

  updateGlows(px, py, pz) {
    this.glows = this.glows.filter((g) => g.obj.parent);
    const me = V(px, py, pz);
    for (const g of this.glows) { g.obj.getWorldPosition(g.pos); g.pos.y += g.y; g.d = g.pos.distanceToSquared(me); }
    const near = this.glows.filter((g) => g.obj.visible).sort((a, b) => a.d - b.d);
    this.glowLights.forEach((p, i) => {
      const g = near[i];
      if (!g) { p.intensity = 0; return; }
      p.color.setHex(g.color);
      p.position.copy(g.pos);
      p.distance = g.range;
      p.intensity = g.intensity;
    });
  }

  updateLights(dt, px, py, pz, time) {
    this.updateGlows(px, py, pz);
    for (const L of this.lightDefs) {
      let k = 1;
      if (L.kind === 'red') k = 0.55 + 0.45 * Math.max(0, Math.sin(time * 3 + L.phase));
      else if (L.flicker) { const f = Math.sin(time * 23 + L.phase) + Math.sin(time * 7.3 + L.phase * 2); k = f > 1.55 ? 0.15 : 1; }
      L.k = k;
      L.halo.material.opacity = 0.7 * k;
      if (L.pool) L.pool.material.opacity = k;
      if (L.shaft) L.shaft.material.uniforms.uK.value = L.shaftK * k;
    }
    this.lightTimer -= dt;
    if (this.lightTimer <= 0) {
      this.lightTimer = 0.4;
      const sorted = this.lightDefs.map((L) => [L, (L.x - px) ** 2 + (L.y - py) ** 2 + ((L.z - pz) * 2) ** 2]).sort((a, b) => a[1] - b[1]);
      this.active = sorted.slice(0, this.pointLights.length).map((x) => x[0]);
    }
    this.pointLights.forEach((p, i) => {
      const L = this.active[i];
      if (!L) { p.intensity = 0; return; }
      p.color.setHex(L.color);
      p.position.copy(V(L.x, L.y, L.z));
      p.distance = L.range;
      p.intensity = L.intensity * 6 * (L.k ?? 1);
    });
  }
}
