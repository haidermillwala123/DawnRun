// Art taken from the Unreal project. The textures are the source images stored inside
// Content/Materials/Textures/*.uasset (the CC0 Poly Haven scans the Unreal materials use),
// cut down to 1024 px for the web by Tools/web_assets.py.
// Sounds: drop .wav, .mp3 or .ogg files named like the Unreal ones (S_Fire_Rifle.wav and so on)
// into src/assets/audio and the game uses them in place of its synthesised sounds.
import * as THREE from 'three';
import { RoomEnvironment } from 'three/examples/jsm/environments/RoomEnvironment.js';

let ENV = null;
// A soft studio-like reflection map, made once and shared by the world and the gun.
export function envMap(renderer) {
  if (!ENV) { const pm = new THREE.PMREMGenerator(renderer); ENV = pm.fromScene(new RoomEnvironment(), 0.04).texture; pm.dispose(); }
  return ENV;
}

const TEX = import.meta.glob('./assets/tex/*.jpg', { eager: true, query: '?url', import: 'default' });
const SND = import.meta.glob('./assets/audio/*.{wav,mp3,ogg,m4a}', { eager: true, query: '?url', import: 'default' });

export const keyArtUrl = TEX['./assets/tex/keyart.jpg'];
export const SURFACES = ['floor', 'wall', 'concrete', 'asphalt', 'roof', 'metal', 'iron'];
const sets = {};

export function loadTextures(renderer, onProgress = () => {}) {
  const loader = new THREE.TextureLoader();
  const aniso = Math.min(16, renderer.capabilities.getMaxAnisotropy());
  const jobs = [];
  for (const s of SURFACES) {
    for (const m of ['d', 'n', 'r']) {
      const url = TEX[`./assets/tex/${s}_${m}.jpg`];
      if (url) jobs.push([s, m, url]);
    }
  }
  let done = 0;
  return Promise.all(jobs.map(([s, m, url]) => new Promise((res) => {
    loader.load(url, (t) => {
      t.wrapS = t.wrapT = THREE.RepeatWrapping;
      t.anisotropy = aniso;
      if (m === 'd') t.colorSpace = THREE.SRGBColorSpace;
      (sets[s] ||= {})[m] = t;
      onProgress(++done / jobs.length);
      res();
    }, undefined, () => { onProgress(++done / jobs.length); res(); });
  })));
}

// { map, normalMap, roughnessMap } for a surface, or null if it isn't loaded.
export function pbr(name) {
  const s = sets[name];
  if (!s || !s.d) return null;
  return { map: s.d, normalMap: s.n || null, roughnessMap: s.r || null };
}

// Sound files by name without extension, e.g. { S_Fire_Rifle: url }.
export const soundUrls = Object.fromEntries(Object.entries(SND).map(([k, v]) => [k.split('/').pop().replace(/\.\w+$/, ''), v]));

// The Unreal project's own meshes (Tools/Meshes/*.fbx, packed by scripts/fbx2bin.mjs).
// They are Z-up with the front facing -Y; these matrices turn them into this game's axes.
import modelIndex from './assets/models.json';
import modelBinUrl from './assets/models.bin?url';
const models = {};
// World props and zombie parts: Z-up to Y-up, front (-Y) to +Z. Same mapping as level.V().
export const AXIS_WORLD = new THREE.Matrix4().makeRotationX(-Math.PI / 2);
// First-person guns: barrel (-Y) to -Z, top (+Z) to +Y.
export const AXIS_GUN = new THREE.Matrix4().set(-1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1);

export async function loadModels() {
  try {
    const buf = await (await fetch(modelBinUrl)).arrayBuffer();
    for (const [name, slots] of Object.entries(modelIndex)) {
      models[name] = slots.map((s) => {
        const g = new THREE.BufferGeometry();
        g.setAttribute('position', new THREE.BufferAttribute(new Float32Array(buf, s.pos, s.count * 3), 3));
        g.setAttribute('normal', new THREE.BufferAttribute(new Float32Array(buf, s.nrm, s.count * 3), 3));
        g.setAttribute('uv', new THREE.BufferAttribute(new Float32Array(buf, s.uv, s.count * 2), 2));
        g.setIndex(new THREE.BufferAttribute(s.wide ? new Uint32Array(buf, s.idx, s.idxCount) : new Uint16Array(buf, s.idx, s.idxCount), 1));
        return { slot: s.slot, geometry: g };
      });
    }
  } catch (e) { console.warn('models not loaded', e); }
}

// A model's geometries, one per material slot in slot order (slot 0, 1, 2...), transformed by `matrix`
// (copies, so callers may bake them further). Returns null when the model isn't loaded.
export function modelParts(name, matrix = AXIS_WORLD) {
  const m = models[name];
  if (!m) return null;
  return m.map(({ slot, geometry }) => ({ slot, index: +slot.split('_').pop(), geometry: geometry.clone().applyMatrix4(matrix) }));
}
