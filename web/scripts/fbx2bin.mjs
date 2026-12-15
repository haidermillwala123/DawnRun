// Packs the Unreal project's own FBX meshes (Tools/Meshes on the aaa-pass branch) into one small
// binary for the browser: per model, one indexed geometry per material slot, in the FBX's Z-up axes.
// Usage: node scripts/fbx2bin.mjs <dir with SM_*.fbx> src/assets/models
import * as THREE from 'three';
import { FBXLoader } from 'three/examples/jsm/loaders/FBXLoader.js';
import { mergeVertices } from 'three/examples/jsm/utils/BufferGeometryUtils.js';
import fs from 'fs';
const [dir, out] = process.argv.slice(2);
const chunks = [], manifest = {};
let offset = 0;
const push = (typed) => { const b = Buffer.from(typed.buffer, typed.byteOffset, typed.byteLength); const pad = (4 - (b.length % 4)) % 4; chunks.push(b, Buffer.alloc(pad)); const o = offset; offset += b.length + pad; return o; };
for (const f of fs.readdirSync(dir).filter((f) => /^SM_.*\.fbx$/.test(f)).sort()) {
  const buf = fs.readFileSync(`${dir}/${f}`);
  const root = new FBXLoader().parse(buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.length), '');
  root.updateMatrixWorld(true);
  const slots = {};
  root.traverse((m) => {
    if (!m.isMesh) return;
    const mats = [].concat(m.material);
    const g = m.geometry.index ? m.geometry.toNonIndexed() : m.geometry.clone();
    g.applyMatrix4(m.matrixWorld);
    const groups = g.groups.length ? g.groups : [{ start: 0, count: g.attributes.position.count, materialIndex: 0 }];
    for (const gr of groups) {
      const name = mats[gr.materialIndex].name;
      const s = (slots[name] ||= { pos: [], nrm: [], uv: [] });
      const P = g.attributes.position, N = g.attributes.normal, U = g.attributes.uv;
      for (let i = gr.start; i < gr.start + gr.count; i++) {
        s.pos.push(P.getX(i), P.getY(i), P.getZ(i));
        s.nrm.push(N.getX(i), N.getY(i), N.getZ(i));
        s.uv.push(U ? U.getX(i) : 0, U ? U.getY(i) : 0);
      }
    }
  });
  const name = f.replace('.fbx', '');
  manifest[name] = Object.keys(slots).sort().map((slot) => {
    const s = slots[slot];
    let g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(s.pos, 3));
    g.setAttribute('normal', new THREE.Float32BufferAttribute(s.nrm, 3));
    g.setAttribute('uv', new THREE.Float32BufferAttribute(s.uv, 2));
    g = mergeVertices(g, 1e-4);
    const idx = g.index.array, n = g.attributes.position.count;
    const index = n < 65536 ? new Uint16Array(idx) : new Uint32Array(idx);
    return { slot, count: n, idxCount: index.length, wide: n >= 65536,
      pos: push(new Float32Array(g.attributes.position.array)), nrm: push(new Float32Array(g.attributes.normal.array)),
      uv: push(new Float32Array(g.attributes.uv.array)), idx: push(index) };
  });
}
fs.writeFileSync(`${out}.bin`, Buffer.concat(chunks));
fs.writeFileSync(`${out}.json`, JSON.stringify(manifest));
console.log('models', Object.keys(manifest).length, 'bytes', offset);
