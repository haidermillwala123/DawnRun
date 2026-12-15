// Zombies: procedural bodies, flow-field chasing, and the special types (DawnRunZombie.cpp).
import * as THREE from 'three';
import { V } from './level.js';
import { ZOMBIES } from './data.js';
import { radialTexture } from './textures.js';
import { modelParts } from './assets.js';
import { mergeGeometries } from 'three/examples/jsm/utils/BufferGeometryUtils.js';

// Body parts from the Unreal project (SM_Body_*), with the slot colours baked in per zombie type,
// so each limb is one draw call: slot 0 skin, slot 1 clothes, slot 2 dark detail (eyes, belt, boots).
const PART_MODEL = { torso: 'SM_Body_Torso', head: 'SM_Body_Head', upper: 'SM_Body_UpperArm', lower: 'SM_Body_Forearm', thigh: 'SM_Body_Thigh', shin: 'SM_Body_Shin' };
const partCache = new Map();
function partGeo(type, key) {
  const id = type + ':' + key;
  if (partCache.has(id)) return partCache.get(id);
  const parts = modelParts(PART_MODEL[key]);
  let geo = null;
  if (parts) {
    const S = ZOMBIES[type];
    const cols = [new THREE.Color(S.skin), new THREE.Color(S.color), new THREE.Color(0x1c1613)];
    geo = mergeGeometries(parts.map((p) => {
      const c = cols[p.index] || cols[1], n = p.geometry.attributes.position.count, a = new Float32Array(n * 3);
      for (let i = 0; i < n; i++) { a[i * 3] = c.r; a[i * 3 + 1] = c.g; a[i * 3 + 2] = c.b; }
      p.geometry.setAttribute('color', new THREE.BufferAttribute(a, 3));
      return p.geometry;
    }));
  }
  partCache.set(id, geo);
  return geo;
}

const box = (w, h, d, y = 0) => { const g = new THREE.BoxGeometry(w, h, d); g.translate(0, y, 0); return g; };
const G = {
  torso: box(0.5, 0.62, 0.28, 0.31), hips: box(0.42, 0.2, 0.26, 0.1), head: box(0.26, 0.3, 0.28, 0.15),
  jaw: box(0.2, 0.08, 0.2, -0.04), upper: box(0.13, 0.36, 0.13, -0.18), lower: box(0.11, 0.36, 0.11, -0.18),
  thigh: box(0.17, 0.44, 0.17, -0.22), shin: box(0.14, 0.44, 0.14, -0.22), eye: new THREE.SphereGeometry(0.03, 6, 4),
  plate: box(0.62, 0.5, 0.2, 0.3), spike: new THREE.ConeGeometry(0.08, 0.3, 5), weak: new THREE.SphereGeometry(0.22, 12, 8),
};
const eyeMat = new THREE.MeshBasicMaterial({ color: 0xffe08a });
const markTex = radialTexture('rgba(255,80,60,1)', 'rgba(255,40,20,0)');

let nextId = 1;

export class Zombie {
  constructor(horde, type, x, y, z) {
    this.id = nextId++;
    this.horde = horde;
    this.type = type;
    const S = ZOMBIES[type];
    this.stats = S;
    this.scale = S.scale * (0.94 + Math.random() * 0.12);
    this.maxHealth = S.health * (type === 'boss' ? horde.bossHealthMult : 1);
    this.health = this.maxHealth;
    this.speed = S.speed * (type === 'walker' ? 0.85 + Math.random() * 0.3 : 1);
    this.pos = { x, y, z };
    this.vel = { x: 0, y: 0 };
    this.vz = 0;
    this.yaw = Math.random() * 6.28;
    this.attackT = Math.random() * S.interval;
    this.stun = 0;
    this.marked = 0;
    this.dead = false;
    this.deadT = 0;
    this.walkPhase = Math.random() * 6.28;
    this.flinch = 0;
    this.flash = 0;
    this.groanT = 2 + Math.random() * 6;
    this.radius = Math.min(0.85, 0.32 * this.scale);
    this.height = 1.8 * this.scale;
    this.armor = type === 'boss' ? 300 : 0;
    this.phase = 1;
    this.chargeT = type === 'brute' ? 4 : 0;
    this.charging = 0;
    this.pinCool = 0;
    this.screamT = type === 'screamer' ? 3 + Math.random() * 3 : 0;
    this.slamT = 6; this.slamWind = 0; this.summonT = 30; this.weakT = 0;
    this.build();
  }

  build() {
    const S = this.stats;
    const useModel = !!partGeo(this.type, 'torso');
    this.skin = useModel ? new THREE.MeshStandardMaterial({ color: 0xffffff, vertexColors: true, roughness: 0.75, metalness: 0 })
      : new THREE.MeshStandardMaterial({ color: S.skin, roughness: 0.55, metalness: 0 });
    this.cloth = new THREE.MeshStandardMaterial({ color: S.color, roughness: 0.9, metalness: 0 });
    // A limb: the Unreal mesh when loaded, else the box.
    const limb = (key, mat) => { const g = partGeo(this.type, key); return g ? new THREE.Mesh(g, this.skin) : new THREE.Mesh(G[key], mat); };
    const root = new THREE.Group();
    const body = new THREE.Group(); // pivots at the hips
    body.position.y = 0.92;
    root.add(body);
    const hips = new THREE.Mesh(G.hips, this.cloth); body.add(hips);
    const torso = new THREE.Group(); torso.position.y = 0.15; body.add(torso);
    torso.add(limb('torso', this.cloth));
    const neck = new THREE.Group(); neck.position.y = 0.64; torso.add(neck);
    const head = limb('head', this.skin); neck.add(head);
    const jaw = new THREE.Mesh(G.jaw, this.skin); jaw.position.set(0, 0.02, 0.03); head.add(jaw);
    if (useModel) jaw.visible = false;
    for (const sx of [-0.06, 0.06]) {
      const e = new THREE.Mesh(G.eye, eyeMat);
      if (useModel) { e.position.set(sx * 0.65, 0.145, 0.1); e.scale.setScalar(0.7); } else e.position.set(sx, 0.18, 0.14);
      head.add(e);
    }
    const arm = (side) => {
      const sh = new THREE.Group(); sh.position.set(side * 0.31, 0.56, 0); torso.add(sh);
      sh.add(limb('upper', this.skin));
      const el = new THREE.Group(); el.position.y = -0.36; sh.add(el);
      el.add(limb('lower', this.skin));
      return { sh, el };
    };
    const leg = (side) => {
      const hp = new THREE.Group(); hp.position.set(side * 0.12, 0, 0); body.add(hp);
      hp.add(limb('thigh', this.cloth));
      const kn = new THREE.Group(); kn.position.y = -0.44; hp.add(kn);
      kn.add(limb('shin', this.cloth));
      return { hp, kn };
    };
    this.rig = { root, body, torso, neck, head, jaw, aL: arm(-1), aR: arm(1), lL: leg(-1), lR: leg(1) };
    if (this.type === 'brute') {
      const plate = new THREE.Mesh(G.plate, new THREE.MeshStandardMaterial({ color: 0x3b3f44, roughness: 0.4, metalness: 0.8 }));
      plate.position.set(0, 0.05, 0.17); torso.add(plate);
    }
    if (this.type === 'boss') {
      const armorMat = new THREE.MeshStandardMaterial({ color: 0x55505e, roughness: 0.35, metalness: 0.85 });
      this.armorMeshes = [];
      for (const [x, y, z] of [[0, 0.1, 0.18], [0, 0.35, -0.18]]) { const p = new THREE.Mesh(G.plate, armorMat); p.position.set(x, y, z); torso.add(p); this.armorMeshes.push(p); }
      for (let i = 0; i < 5; i++) { const s = new THREE.Mesh(G.spike, armorMat); s.position.set(-0.2 + i * 0.1, 0.72, -0.12); s.rotation.x = -0.5; torso.add(s); this.armorMeshes.push(s); }
      this.weakMat = new THREE.MeshBasicMaterial({ color: 0xff5a2a, transparent: true, opacity: 0.3 });
      this.weak = new THREE.Mesh(G.weak, this.weakMat); this.weak.position.set(0, 0.38, -0.2); torso.add(this.weak);
    }
    if (this.type === 'screamer') this.rig.jaw.scale.set(1, 2.2, 1);
    if (this.type === 'grabber') { this.rig.aL.sh.scale.set(1, 1.35, 1); this.rig.aR.sh.scale.set(1, 1.35, 1); }
    root.scale.setScalar(this.scale);
    this.mark = new THREE.Sprite(new THREE.SpriteMaterial({ map: markTex, depthTest: false, transparent: true, blending: THREE.AdditiveBlending }));
    this.mark.position.y = 2.1; this.mark.scale.setScalar(0.5); this.mark.visible = false; this.mark.renderOrder = 10;
    root.add(this.mark);
    this.mesh = root;
    root.traverse((o) => { if (o.isMesh && o.material !== eyeMat && o !== this.weak) o.castShadow = true; });
    this.horde.scene.add(root);
    this.sync();
  }

  sync() {
    this.mesh.position.copy(V(this.pos.x, this.pos.y, this.pos.z));
    this.mesh.rotation.y = this.yaw + Math.PI / 2;
  }

  // World positions used by hit tests.
  headPos() {
    const lean = this.lean || 0;
    return { x: this.pos.x + Math.cos(this.yaw) * lean * 0.5 * this.scale, y: this.pos.y + Math.sin(this.yaw) * lean * 0.5 * this.scale, z: this.pos.z + 1.72 * this.scale - Math.abs(lean) * 0.2 * this.scale };
  }

  // Ray against head sphere and body cylinder. Returns {t, head} or null.
  rayHit(o, d, max) {
    if (this.dead) return null;
    const h = this.headPos(), hr = 0.19 * this.scale;
    let best = null;
    const ox = o.x - h.x, oy = o.y - h.y, oz = o.z - h.z;
    const b = ox * d.x + oy * d.y + oz * d.z, c = ox * ox + oy * oy + oz * oz - hr * hr;
    const disc = b * b - c;
    if (disc >= 0) { const t = -b - Math.sqrt(disc); if (t > 0 && t < max) best = { t, head: true }; }
    // Body: vertical cylinder from the feet to the neck.
    const r = 0.3 * this.scale, z0 = this.pos.z + 0.05, z1 = this.pos.z + 1.52 * this.scale;
    const px = o.x - this.pos.x, py = o.y - this.pos.y;
    const A = d.x * d.x + d.y * d.y, B = 2 * (px * d.x + py * d.y), Cc = px * px + py * py - r * r;
    const D = B * B - 4 * A * Cc;
    if (A > 1e-9 && D >= 0) {
      const sq = Math.sqrt(D);
      for (const t of [(-B - sq) / (2 * A), (-B + sq) / (2 * A)]) {
        if (t <= 0 || t >= max) continue;
        const z = o.z + d.z * t;
        if (z >= z0 && z <= z1) { if (!best || t < best.t) best = { t, head: false }; break; }
      }
    }
    return best;
  }

  // Returns the damage actually dealt.
  hurt(amount, { head = false, from = null, kind = 'bullet', pellet = false } = {}) {
    if (this.dead) return 0;
    let dmg = amount;
    if (head && this.type !== 'boss') dmg *= 3;
    if (this.marked > 0) dmg *= 1.5;
    const back = from ? this.isBehind(from) : false;
    if (this.type === 'brute' && kind !== 'explosion') dmg *= back ? 3 : (head ? 1 : 0.25);
    if (this.type === 'boss') {
      if (this.armor > 0) {
        if (kind === 'explosion') this.armor -= 150;
        else if (pellet) this.armor -= 14;
        else this.armor -= 4; // solo: any gun wears the plating down, shotguns and bombs just do it faster
        if (this.armor <= 0) { this.armor = 0; this.horde.onArmorBroken(this); }
        dmg = kind === 'explosion' ? dmg * 0.3 : dmg * 0.08;
      } else {
        const open = this.phase === 3 && this.weakOpen;
        dmg *= open && back ? 3 : 0.4;
      }
    }
    this.health -= dmg;
    this.flinch = Math.min(1, this.flinch + (this.type === 'boss' ? 0.1 : 0.6));
    this.flash = 0.07;
    if (this.health <= 0) this.die(head, from);
    return dmg;
  }

  isBehind(from) {
    const fx = Math.cos(this.yaw), fy = Math.sin(this.yaw);
    const dx = from.x - this.pos.x, dy = from.y - this.pos.y;
    return fx * dx + fy * dy < 0;
  }

  die(head, from) {
    this.dead = true;
    this.health = 0;
    this.deadT = 0;
    this.mark.visible = false;
    const d = from ? Math.atan2(this.pos.y - from.y, this.pos.x - from.x) : this.yaw + Math.PI;
    this.fallDir = d;
    this.fallSpin = (Math.random() - 0.5) * 0.6;
    this.horde.onDeath(this, head);
    if (head && this.type !== 'boss') {
      // The head comes off.
      const hp = new THREE.Vector3();
      this.rig.head.getWorldPosition(hp);
      this.rig.head.visible = false;
      const m = new THREE.Mesh(this.rig.head.geometry, this.skin);
      m.scale.setScalar(this.scale);
      m.position.copy(hp);
      this.horde.scene.add(m);
      const dir = new THREE.Vector3(Math.cos(d), 0, -Math.sin(d));
      this.horde.debris.push({ m, v: dir.multiplyScalar(3 + Math.random() * 3).add(new THREE.Vector3(0, 3, 0)), spin: new THREE.Vector3(Math.random() * 10, Math.random() * 10, 0), t: 0, floor: this.pos.z });
    }
  }

  update(dt, P, level, others, game) {
    const R = this.rig;
    if (this.dead) {
      this.deadT += dt;
      // Fall over the way the last hit pushed, limbs going loose.
      const k = Math.min(1, this.deadT / 0.55);
      const e = k * k;
      const fallYaw = this.fallDir - this.yaw;
      R.body.rotation.set(0, 0, 0);
      R.root.rotation.y = this.yaw + Math.PI / 2 + this.fallSpin * e;
      R.body.rotation.x = Math.cos(fallYaw) * e * 1.45 * -1;
      R.body.rotation.z = Math.sin(fallYaw) * e * 1.45;
      R.body.position.y = 0.92 - e * 0.72;
      R.aL.sh.rotation.x = -1.2 * e; R.aR.sh.rotation.z = 0.9 * e; R.lL.hp.rotation.x = 0.4 * e; R.lR.kn.rotation.x = 0.8 * e;
      if (this.deadT > 9) R.root.position.y -= dt * 0.25;
      return this.deadT > 12;
    }
    const S = this.stats;
    this.marked = Math.max(0, this.marked - dt);
    this.mark.visible = this.marked > 0;
    this.flash = Math.max(0, this.flash - dt);
    this.skin.emissive.setScalar(this.flash > 0 ? 0.6 : 0);
    this.flinch = Math.max(0, this.flinch - dt * 3);
    this.pinCool = Math.max(0, this.pinCool - dt);

    const dx = P.pos.x - this.pos.x, dy = P.pos.y - this.pos.y, dz = P.pos.z - this.pos.z;
    const dist = Math.hypot(dx, dy);
    let want = { x: 0, y: 0 };
    let speed = this.speed;
    let moving = true;

    // Groans
    this.groanT -= dt;
    if (this.groanT <= 0 && dist < 30) { this.groanT = 4 + Math.random() * 8; game.audio.play('groan', { pos: this.pos, type: this.type }); }

    if (this.stun > 0) {
      this.stun -= dt;
      moving = false;
    } else if (this.pinning) {
      // Grabber holding the player down.
      moving = false;
      this.pinT += dt;
      this.yaw = Math.atan2(dy, dx);
      P.damage(8 * dt * game.diff.zombieDamage, this.pos, true);
      if (this.pinT > 8 || P.downed || dist > 2.5) this.releasePin(P);
    } else {
      // Path: straight at the player when close and in sight, otherwise the flow field.
      const sameLevel = Math.abs(dz) < 1.6;
      let direct = dist < 7 && sameLevel && this.losTimer(dt, level, P);
      if (direct || dist < 1.2) { want.x = dx / (dist || 1); want.y = dy / (dist || 1); }
      else {
        const f = level.flowDir(this.pos.x, this.pos.y, this.pos.z);
        if (f) { want.x = f.x; want.y = f.y; }
        else { want.x = dx / (dist || 1); want.y = dy / (dist || 1); }
      }
      const reach = (this.type === 'boss' ? 2.7 : 1.7) * Math.max(1, this.scale * 0.75);
      // Specials
      if (this.type === 'brute') {
        this.chargeT -= dt;
        if (this.charging > 0) { this.charging -= dt; speed = 6.2; want = this.chargeDir; }
        else if (this.chargeT <= 0 && dist > 3 && dist < 9 && sameLevel) { this.charging = 1.4; this.chargeT = 7; this.chargeDir = { x: dx / dist, y: dy / dist }; game.audio.play('groan', { pos: this.pos, type: 'brute' }); game.shake(0.15); }
      }
      if (this.type === 'screamer') {
        this.screamT -= dt;
        if (this.screamT <= 0 && dist < 20) { this.screamT = 14 + Math.random() * 6; this.screaming = 1.2; game.audio.play('scream', { pos: this.pos }); this.horde.onScream(this); }
        if (this.screaming > 0) { this.screaming -= dt; moving = false; }
      }
      if (this.type === 'grabber' && dist < 1.3 && sameLevel && !this.pinCool && !P.pinnedBy && !P.downed) {
        this.pinning = true; this.pinT = 0; P.pinnedBy = this; game.hud.flash('GRABBED! SHOVE (V) TO BREAK FREE', 2.5); game.audio.play('scream', { pos: this.pos });
      }
      if (this.type === 'boss') this.bossBrain(dt, P, dist, dx, dy, game);
      if (this.slamWind > 0) moving = false;

      // Attack when in reach.
      this.attackT -= dt;
      if (dist < reach && Math.abs(dz) < 1.5 && !P.downed && this.slamWind <= 0) {
        moving = this.charging > 0;
        this.yaw = turn(this.yaw, Math.atan2(dy, dx), dt * 10);
        if (this.attackT <= 0) {
          this.attackT = S.interval;
          this.swing = 0.35;
          game.audio.play('swipe', { pos: this.pos });
          const mult = this.charging > 0 ? 1.5 : 1;
          if (this.charging > 0) { P.knock(dx / dist * 9, dy / dist * 9, 3); this.charging = 0; }
          P.damage(S.damage * game.diff.zombieDamage * mult, this.pos);
        }
      }
    }

    // Separation from the pack and motion.
    let sx = 0, sy = 0;
    for (const o of others) {
      if (o === this || o.dead) continue;
      const ex = this.pos.x - o.pos.x, ey = this.pos.y - o.pos.y;
      const rr = this.radius + o.radius + 0.15;
      const d2 = ex * ex + ey * ey;
      if (d2 < rr * rr && d2 > 1e-6 && Math.abs(this.pos.z - o.pos.z) < 1.5) { const d = Math.sqrt(d2); sx += ex / d * (rr - d); sy += ey / d * (rr - d); }
    }
    const tvx = moving ? want.x * speed : 0, tvy = moving ? want.y * speed : 0;
    const acc = this.charging > 0 ? 20 : 8;
    this.vel.x += (tvx - this.vel.x) * Math.min(1, acc * dt);
    this.vel.y += (tvy - this.vel.y) * Math.min(1, acc * dt);
    if (this.knockT > 0) { this.knockT -= dt; }
    this.pos.x += (this.vel.x + sx * 4) * dt;
    this.pos.y += (this.vel.y + sy * 4) * dt;
    level.collide(this.pos, this.radius, Math.min(this.height, 1.9));
    const floor = level.floorAt(this.pos.x, this.pos.y, this.pos.z, this.radius * 0.7);
    if (this.pos.z > floor + 0.02) { this.vz -= 18 * dt; this.pos.z = Math.max(floor, this.pos.z + this.vz * dt); }
    else { this.vz = 0; this.pos.z += (floor - this.pos.z) * Math.min(1, dt * 18); }
    const sp = Math.hypot(this.vel.x, this.vel.y);
    if (sp > 0.3 && !this.pinning) this.yaw = turn(this.yaw, Math.atan2(this.vel.y, this.vel.x), dt * (this.type === 'runner' ? 10 : 5));

    // Animation: shambling walk, arms reaching, flinch on hits.
    this.walkPhase += dt * sp * (this.type === 'runner' ? 2.4 : 3.2) / this.scale;
    const w = Math.sin(this.walkPhase), amp = Math.min(1, sp / 2) * (this.type === 'runner' ? 0.9 : 0.55);
    R.lL.hp.rotation.x = w * amp; R.lR.hp.rotation.x = -w * amp;
    R.lL.kn.rotation.x = Math.max(0, -w) * amp * 1.2; R.lR.kn.rotation.x = Math.max(0, w) * amp * 1.2;
    this.swing = Math.max(0, (this.swing || 0) - dt);
    const reachArm = this.type === 'runner' ? -1.0 : -1.45;
    const sw = this.swing > 0 ? Math.sin((1 - this.swing / 0.35) * Math.PI) * 1.2 : 0;
    R.aL.sh.rotation.x = reachArm + Math.sin(this.walkPhase * 0.5) * 0.15 - sw * 0.6;
    R.aR.sh.rotation.x = reachArm - Math.sin(this.walkPhase * 0.5 + 1) * 0.15 - sw;
    R.aL.el.rotation.x = -0.3; R.aR.el.rotation.x = -0.3 - sw * 0.4;
    this.lean = (this.type === 'runner' ? 0.35 : 0.15) - this.flinch * 0.5;
    R.torso.rotation.x = this.lean;
    R.torso.rotation.z = Math.sin(this.walkPhase * 0.5) * 0.08;
    R.neck.rotation.z = Math.sin(this.walkPhase * 0.3 + this.id) * 0.25;
    R.jaw.rotation.x = 0.2 + Math.abs(Math.sin(performance.now() / 300 + this.id)) * 0.25 + (this.screaming > 0 ? 0.6 : 0);
    R.body.position.y = 0.92 + Math.abs(w) * 0.04 * amp;
    if (this.stun > 0) { R.torso.rotation.x = -0.25; R.neck.rotation.x = 0.4; } else R.neck.rotation.x = 0;
    if (this.weak) { this.weakMat.opacity = this.weakOpen ? 0.6 + 0.4 * Math.sin(performance.now() / 80) : 0.15; }
    this.sync();
    return false;
  }

  losTimer(dt, level, P) {
    this.losT = (this.losT || 0) - dt;
    if (this.losT <= 0) {
      this.losT = 0.25 + Math.random() * 0.15;
      const o = { x: this.pos.x, y: this.pos.y, z: this.pos.z + 1.2 };
      const dx = P.pos.x - o.x, dy = P.pos.y - o.y, dz = P.pos.z + 1.0 - o.z;
      const d = Math.hypot(dx, dy, dz);
      this.los = level.raycast(o, { x: dx / d, y: dy / d, z: dz / d }, d) >= d - 0.3;
    }
    return this.los;
  }

  releasePin(P) {
    this.pinning = false;
    this.pinCool = 9;
    if (P.pinnedBy === this) P.pinnedBy = null;
  }

  // Subject Seven: slam, charge, vents, weak point.
  bossBrain(dt, P, dist, dx, dy, game) {
    const frac = this.health / this.maxHealth;
    if (this.phase === 1 && frac < 0.65) { this.phase = 2; this.horde.onBossPhase(this, 2); }
    if (this.phase === 2 && frac < 0.3) { this.phase = 3; this.horde.onBossPhase(this, 3); }
    if (this.phase >= 2) {
      this.summonT -= dt;
      if (this.summonT <= 0) { this.summonT = 30; this.horde.onBossSummon(this); }
    }
    if (this.phase === 3) {
      this.weakT = (this.weakT + dt) % 14;
      const open = this.weakT < 8;
      if (open && !this.weakOpen) game.hud.flash('ITS BACK IS OPEN! SHOOT THE GLOWING SPOT', 2);
      this.weakOpen = open;
    }
    if (this.slamWind > 0) {
      this.slamWind -= dt;
      if (this.slamWind <= 0) {
        game.audio.play('slam', { pos: this.pos });
        game.fx.wave(this.pos.x, this.pos.y, this.pos.z, 6.5, 0xff6633);
        game.shake(0.5);
        const d = Math.hypot(P.pos.x - this.pos.x, P.pos.y - this.pos.y);
        if (d < 6.5 && Math.abs(P.pos.z - this.pos.z) < 2) { P.damage(30 * game.diff.zombieDamage, this.pos); P.knock((P.pos.x - this.pos.x) / (d || 1) * 7, (P.pos.y - this.pos.y) / (d || 1) * 7, 4); }
      }
      return;
    }
    this.slamT -= dt;
    if (this.slamT <= 0 && dist < 6) {
      this.slamT = 7 + Math.random() * 3;
      this.slamWind = 1.0;
      game.fx.ring(this.pos.x, this.pos.y, this.pos.z, 6.5, 0xff3311, 1.0);
      return;
    }
    this.chargeT -= dt;
    if (this.charging > 0) { this.charging -= dt; }
    else if (this.chargeT <= 0 && dist > 8 && dist < 22) {
      this.chargeT = 9; this.charging = 1.6; this.chargeDir = { x: dx / dist, y: dy / dist };
      game.audio.play('groan', { pos: this.pos, type: 'boss' });
    }
    if (this.charging > 0) this.speed = 9; else this.speed = this.stats.speed;
  }

  remove() {
    this.horde.scene.remove(this.mesh);
    this.skin.dispose(); this.cloth.dispose();
  }
}

function turn(a, b, k) {
  let d = b - a;
  while (d > Math.PI) d -= Math.PI * 2;
  while (d < -Math.PI) d += Math.PI * 2;
  return a + d * Math.min(1, k);
}

export class Horde {
  constructor(scene) {
    this.scene = scene;
    this.list = [];
    this.debris = [];
    this.bossHealthMult = 1;
    this.handlers = {};
  }

  on(name, fn) { this.handlers[name] = fn; }
  onDeath(z, head) { this.handlers.death?.(z, head); }
  onScream(z) { this.handlers.scream?.(z); }
  onArmorBroken(z) { this.handlers.armor?.(z); }
  onBossPhase(z, p) { this.handlers.phase?.(z, p); }
  onBossSummon(z) { this.handlers.summon?.(z); }

  spawn(type, x, y, z) {
    const zb = new Zombie(this, type, x, y, z);
    this.list.push(zb);
    return zb;
  }

  alive() { return this.list.filter((z) => !z.dead); }
  count() { let n = 0; for (const z of this.list) if (!z.dead) n++; return n; }

  update(dt, P, level, game) {
    const alive = this.list;
    for (let i = alive.length - 1; i >= 0; i--) {
      const z = alive[i];
      if (z.update(dt, P, level, alive, game)) { z.remove(); alive.splice(i, 1); }
    }
    // Too many bodies on the floor: clear the oldest.
    const deadOnes = alive.filter((z) => z.dead);
    if (deadOnes.length > 25) { const z = deadOnes[0]; z.remove(); alive.splice(alive.indexOf(z), 1); }
    for (let i = this.debris.length - 1; i >= 0; i--) {
      const d = this.debris[i];
      d.t += dt;
      d.v.y -= 9.8 * dt;
      d.m.position.addScaledVector(d.v, dt);
      d.m.rotation.x += d.spin.x * dt; d.m.rotation.y += d.spin.y * dt;
      if (d.m.position.y < d.floor + 0.12) { d.m.position.y = d.floor + 0.12; d.v.multiplyScalar(0.4); d.v.y = Math.abs(d.v.y) * 0.3; d.spin.multiplyScalar(0.5); }
      if (d.t > 10) { this.scene.remove(d.m); this.debris.splice(i, 1); }
    }
  }

  clear() {
    for (const z of this.list) z.remove();
    this.list.length = 0;
    for (const d of this.debris) this.scene.remove(d.m);
    this.debris.length = 0;
  }
}
