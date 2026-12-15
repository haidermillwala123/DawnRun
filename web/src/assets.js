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
  const aniso = Math.min(8, renderer.capabilities.getMaxAnisotropy());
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
