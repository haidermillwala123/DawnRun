// Missions, the sunrise clock, the spawn director and pickups (DawnRunGameMode.cpp), for one player.
import * as THREE from 'three';
import { envMap } from './assets.js';
import { Level, V, MARKERS } from './level.js';
import { Fx } from './fx.js';
import { Horde } from './zombies.js';
import { Player } from './player.js';
import { DIFFICULTY, WEAPONS, FIRST_FOUND_WEAPON, ZOMBIES } from './data.js';

const SOLO_CAP = 0.6;      // the Unreal director was tuned for a squad of four
const SOLO_INTERVAL = 1.3;

const fmt = (s) => { s = Math.max(0, Math.ceil(s)); return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`; };
const pick = (a) => a[(Math.random() * a.length) | 0];

export class Game {
  constructor(renderer, audio, hud, { hero, difficulty }) {
    this.renderer = renderer;
    this.audio = audio;
    this.hud = hud;
    this.diff = DIFFICULTY[difficulty];
    this.scene = new THREE.Scene();
    this.scene.fog = new THREE.FogExp2(0x0b0f17, 0.032);
    // A dim image-based light so metal, car paint and wet skin pick up reflections.
    this.scene.environment = envMap(renderer);
    this.scene.environmentIntensity = 0.14;
    this.scene.add(new THREE.HemisphereLight(0x5a6a8c, 0x1a1612, 1.25));
    this.ambient = new THREE.AmbientLight(0x3a4258, 0.7);
    this.scene.add(this.ambient);
    this.moon = new THREE.DirectionalLight(0x9db4ff, 0.6);
    this.level = new Level(this.scene);
    this.moon.position.copy(this.level.moonDir.clone().multiplyScalar(100));
    this.scene.add(this.moon);
    // Moonlight casts shadows on High and Ultra: a tight map that follows the camera.
    const gfx = renderer.userData.gfx || 'high';
    if (gfx !== 'low') this.level.addShafts();
    if (renderer.shadowMap.enabled) {
      const m = this.moon, size = gfx === 'ultra' ? 4096 : 2048, r = gfx === 'ultra' ? 45 : 34;
      m.castShadow = true;
      m.shadow.mapSize.set(size, size);
      Object.assign(m.shadow.camera, { left: -r, right: r, top: r, bottom: -r, near: 1, far: 260 });
      m.shadow.camera.updateProjectionMatrix();
      m.shadow.bias = -0.0004; m.shadow.normalBias = 0.05;
      this.scene.add(m.target);
    }
    this.fx = new Fx(this.scene);
    this.horde = new Horde(this.scene);
    this.horde.bossHealthMult = this.diff.bossHealth * 0.55;
    this.player = new Player(this, hero);
    this.time = 0;
    this.clock = this.diff.clock;
    this.paused = false;
    this.over = false;
    this.trauma = 0;
    this.hitStopT = 0;
    this.slowT = 0; this.slowDur = 0; this.slowScale = 1; this.slowCool = 0; this.winT = 0;
    this.stats = { kills: 0, heads: 0, shots: 0, start: 0 };
    this.pickups = [];
    this.pickupT = 0;
    this.spawnT = 3;
    this.missionT = 0;
    this.interactHold = 0;
    this.objects = [];
    this.vale = [];
    this.wireHorde();
    this.versions = { m1: Math.random() < 0.5 ? 'A' : 'B', m2: Math.random() < 0.5 ? 'A' : 'B', m3: Math.random() < 0.5 ? 'A' : 'B', m4: Math.random() < 0.5 ? 'A' : 'B' };
    this.baseFog = this.scene.fog.density;
    this.setupCine();
    this.startMission('M1');
    this.refillPickups(true);
  }

  wireHorde() {
    this.horde.on('death', (z, head) => {
      this.stats.kills++;
      if (head) this.stats.heads++;
      // Slow motion, kept rare: the boss always, then a headshot kill or the last one standing, at most every 25 s.
      if (z.type !== 'boss' && !this.over) {
        if (this.horde.count() === 0 && this.stats.kills > 3) this.slowMo(0.9, 0.3);
        else if (head && (z.type !== 'walker' || Math.random() < 0.35)) this.slowMo(0.55, 0.35);
      }
      this.audio.play('zdie', { pos: z.pos, type: z.type });
      this.fx.pool(z.pos.x, z.pos.y, z.pos.z, 1 + z.scale * 0.5);
      if (z === this.dorsey) {
        this.dorsey = null;
        this.spawnObject('keycard', z.pos.x, z.pos.y, z.pos.z);
        this.say("Dorsey's down. Grab his keycard.");
      }
      if (z.type === 'boss') this.bossDead();
    });
    this.horde.on('scream', (z) => {
      for (let i = 0; i < 5; i++) {
        const a = Math.random() * Math.PI * 2, d = 8 + Math.random() * 6;
        const x = z.pos.x + Math.cos(a) * d, y = z.pos.y + Math.sin(a) * d;
        if (this.level.walkable(x, y, z.pos.z) && this.horde.count() < this.cap() + 5) this.horde.spawn('walker', x, y, z.pos.z);
      }
    });
    this.horde.on('armor', () => { this.hud.flash('ARMOR BROKEN', 1.5); this.audio.play('objective'); this.say('Its armor is gone. Keep at it, and watch for its back.'); });
    this.horde.on('phase', (z, p) => {
      if (p === 2) this.say("It's calling the others! Watch the vents...");
      if (p === 3) this.say('Its back is open! Every gun on that glowing spot, now!');
    });
    this.horde.on('summon', () => {
      for (const [x, y] of [[63, 8], [63, -8], [76, 14], [76, -14]]) if (this.horde.count() < 40) this.horde.spawn(Math.random() < 0.3 ? 'runner' : 'walker', x + 1.2, y, 6);
      this.fx.wave(70, 0, 6, 12, 0xff4422);
    });
  }

  // ---------- Missions ----------
  startMission(id) {
    this.mission = id;
    this.missionT = 0;
    this.objective = null;
    this.progress = 0;
    this.holdTotal = 0;
    this.clearObjects();
    const v = this.versions;
    const P = this.player;
    switch (id) {
      case 'M1':
        if (v.m1 === 'A') {
          const [x, y, yaw] = MARKERS.insert.Wreck;
          P.spawnAt(x, y, yaw);
          this.setMission('M1  HOLD THE CRASH SITE FOR 60 SECONDS', { pos: [-62, 0, 0], radius: 9, hold: 60 });
          this.say("This is Dr. Vale. I hear you. Your bird went down in our yard. Hold there, they're coming to the noise.");
        } else {
          const [x, y, yaw] = MARKERS.insert[pick(['Street', 'CarPark', 'Lawn'])];
          P.spawnAt(x, y, yaw);
          this.setMission('M1  FIGHT TO THE HOSPITAL DOORS', { pos: [-37, 0, 0], radius: 4.5, reach: true });
          this.say('This is Dr. Vale. I hear you. Get to the hospital, the west doors are open.');
        }
        for (let i = 0; i < 6; i++) this.spawnZombie();
        break;
      case 'M2':
        if (v.m2 === 'A') {
          const [x, y] = pick(MARKERS.keycard);
          this.spawnObject('keycard', x, y, 0);
          this.setMission("M2  FIND DORSEY'S KEYCARD", { pos: [x, y, 0], radius: 1.6, item: 'keycard' });
          this.say('The lab keycard was on Dorsey, my security chief. He was in the offices when it started.');
        } else {
          const [x, y] = pick(MARKERS.keycard);
          this.dorsey = this.horde.spawn('brute', x, y, 0);
          this.dorsey.isDorsey = true;
          this.setMission('M2  DORSEY TURNED. HE HAS THE KEYCARD.', { track: () => this.dorsey ? [this.dorsey.pos.x, this.dorsey.pos.y, this.dorsey.pos.z] : this.objects[0] ? this.objects[0].p : null, item: 'keycard' });
          this.say("The lab keycard was on Dorsey, my security chief. He's one of them now. Big one. Shoot him in the back.");
        }
        break;
      case 'SAFE1': this.safeRoom(MARKERS.safeDrops[0], 'M3'); break;
      case 'M3':
        this.lab = pick(MARKERS.labs);
        if (v.m3 === 'A') {
          this.setMission('M3  DEFEND LAB B3 FOR 90 SECONDS', { pos: [this.lab[0], this.lab[1], 0], radius: 6.5, hold: 90 });
          this.say('The cure is synthesising in Lab B3. Keep them off it for ninety seconds.');
        } else {
          this.powerOff = true;
          const sw = pick(MARKERS.power);
          this.spawnObject('switch', sw[0], sw[1], 0);
          this.setMission('M3  THE LAB HAS NO POWER. FIND THE SWITCH.', { pos: [sw[0], sw[1], 0], radius: 2, use: 3, label: 'RESTORING POWER' });
          this.say("The lab has no power. There's a breaker in the north or south office wing. Hold it down.");
        }
        break;
      case 'M4': {
        this.spawnObject('cure', this.lab[0], this.lab[1], 0);
        const blockStairs = v.m4 === 'A';
        this.level.setBlocker(blockStairs ? 'stairs' : 'lift', true);
        this.level.lift.halfway = false;
        this.setMission('M4  GET THE CURE TO THE ROOF', { pos: [this.lab[0], this.lab[1], 0], radius: 1.8, item: 'cure' });
        this.say(blockStairs ? 'The cure is ready. The stair door is caved in, take the service lift up.' : "The cure is ready. The lift's door is jammed, take the outside stairs up.");
        break;
      }
      case 'SAFE2': this.safeRoom(MARKERS.safeDrops[2], 'M5'); break;
      case 'M5': {
        const [x, y, z] = MARKERS.bossSpawn;
        this.boss = this.horde.spawn('boss', x, y, z);
        this.setMission('M5  KILL SUBJECT SEVEN', { track: () => this.boss && !this.boss.dead ? [this.boss.pos.x, this.boss.pos.y, this.boss.pos.z] : null, boss: true });
        this.say("Something huge is on the roof... that's Subject Seven. Break its armor, then hit the back!");
        this.audio.play('groan', { pos: this.boss.pos, type: 'boss' });
        break;
      }
      case 'ESCAPE':
        this.setMission('ESCAPE  GET TO THE HELIPAD', { pos: [72, 0, 6], radius: 5, reach: true, needHeli: true });
        this.say('Bird is two minutes out... no, less. Get on that pad!');
        if (this.heli) this.scene.remove(this.heli.g);
        this.heli = this.makeHeli();
        break;
    }
    // Cutscenes go after the setup, so the shots can frame where everything now stands.
    const cut = this.hud.cut;
    if (id === 'M1') cut.play('intro');
    const scene = { M1: 'm1', M2: 'm2', M3: 'm3', M4: 'm4', M5: 'boss' }[id];
    if (scene) cut.play(scene);
    this.audio.play('objective');
  }

  setMission(title, obj) {
    this.objective = obj;
    this.missionTitle = title;
    this.hud.mission(title);
  }

  advance() {
    const order = ['M1', 'M2', 'SAFE1', 'M3', 'M4', 'SAFE2', 'M5', 'ESCAPE'];
    const i = order.indexOf(this.mission);
    this.startMission(order[i + 1]);
  }

  safeRoom(drop, next) {
    this.hud.cut.play('saferoom');
    this.safeNext = next;
    this.safeT = 25;
    this.spawnObject('crate', drop[0], drop[1], drop[2]);
    this.setMission('SAFE ROOM  RESUPPLY. MOVING ON IN 25 S (ENTER TO GO NOW)', { pos: drop, radius: 2 });
    this.say(next === 'M3' ? "You've got the card. Catch your breath, there's a supply drop by you." : 'You made the roof. Reload. Something up there is waking up.');
  }

  bossDead() {
    if (this.boss) this.bossFall = { x: this.boss.pos.x, y: this.boss.pos.y, z: this.boss.pos.z };
    this.say("It's down! Subject Seven is down! I'm calling the bird.");
    this.hud.flash('SUBJECT SEVEN IS DOWN', 3);
    this.shake(0.8);
    this.hitStop(0.15);
    this.slowMo(2.4, 0.18, true);
    setTimeout(() => { if (!this.over) this.hud.cut.play('bosskill', () => { if (!this.over) this.startMission('ESCAPE'); }); }, 2500);
  }

  win() {
    if (this.over || this.winT > 0) return;
    // A slow beat as the bird lifts off, then the win screen.
    this.winT = 1.0;
    this.slowMo(1.0, 0.3, true);
    this.shake(0.3);
  }

  finishWin() {
    if (this.over) return;
    this.over = true;
    this.audio.play('objective');
    this.hud.end(true, `Wheels up with ${fmt(this.clock)} of dark to spare.`, this.endStats());
  }

  lose(text) {
    if (this.over) return;
    if (this.player.carrying && text === 'The whole squad went down.') text = 'The cure cooler cracked open on the floor. Clean slate.';
    this.over = true;
    this.audio.play('fail');
    this.hud.end(false, text, this.endStats());
  }

  endStats() {
    const missions = { M1: 1, M2: 2, SAFE1: 2, M3: 3, M4: 4, SAFE2: 4, M5: 5, ESCAPE: 5 };
    return { kills: this.stats.kills, heads: this.stats.heads, time: fmt(this.time), mission: missions[this.mission], hero: this.player.hero.name, diff: this.diff.name };
  }

  say(text) {
    this.lastSay = text;
    this.hud.vale(text);
    this.audio.play('radio', { dur: Math.min(5, 1 + text.length * 0.045) });
  }

  // ---------- Objects in the world ----------
  spawnObject(kind, x, y, z) {
    const g = new THREE.Group();
    const add = (geo, color, basic = false, pos = [0, 0, 0]) => { const m = new THREE.Mesh(geo, basic ? new THREE.MeshBasicMaterial({ color }) : new THREE.MeshLambertMaterial({ color })); m.position.set(...pos); g.add(m); return m; };
    if (kind === 'keycard') { add(new THREE.BoxGeometry(0.22, 0.02, 0.32), 0xe0e8f0, true, [0, 0.9, 0]); add(new THREE.BoxGeometry(0.2, 0.025, 0.06), 0x2266ff, true, [0, 0.9, -0.08]); }
    if (kind === 'switch') { add(new THREE.BoxGeometry(0.8, 1.2, 0.25), 0x50565c, false, [0, 1.3, 0]); this.switchLight = add(new THREE.BoxGeometry(0.15, 0.15, 0.1), 0xff2200, true, [0, 1.6, 0.15]); }
    if (kind === 'cure') { add(new THREE.BoxGeometry(0.5, 0.4, 0.35), 0xdde4ea, false, [0, 1.1, 0]); add(new THREE.BoxGeometry(0.52, 0.06, 0.37), 0x22ffaa, true, [0, 1.2, 0]); }
    if (kind === 'crate') { add(new THREE.BoxGeometry(1.2, 0.7, 0.8), 0x3d4f3a, false, [0, 0.35, 0]); add(new THREE.BoxGeometry(1.22, 0.08, 0.82), 0xffcc33, true, [0, 0.55, 0]); }
    this.level.addGlow(g, kind === 'cure' ? 0x22ffaa : kind === 'switch' ? 0xff4400 : 0x88aaff, 6, 5, 1.2);
    g.position.copy(V(x, y, z));
    this.scene.add(g);
    const o = { kind, p: [x, y, z], g };
    this.objects.push(o);
    return o;
  }

  clearObjects() {
    for (const o of this.objects) this.scene.remove(o.g);
    this.objects = [];
  }

  // ---------- Pickups ----------
  refillPickups(first = false) {
    for (const [x, y, z] of MARKERS.pickups) {
      if (this.pickups.some((p) => p.x === x && p.y === y)) continue;
      if (Math.random() > (first ? 0.75 : 0.6)) continue;
      const r = Math.random();
      const kind = r < 0.15 ? 'gun' : r < 0.66 ? 'ammo' : 'medkit';
      this.addPickup(kind, x, y, z);
    }
  }

  addPickup(kind, x, y, z, gun) {
    const g = new THREE.Group();
    if (kind === 'ammo') {
      g.add(new THREE.Mesh(new THREE.BoxGeometry(0.55, 0.3, 0.35), new THREE.MeshLambertMaterial({ color: 0x3f5a2e })));
      const s = new THREE.Mesh(new THREE.BoxGeometry(0.56, 0.06, 0.36), new THREE.MeshBasicMaterial({ color: 0xffc23a })); s.position.y = 0.08; g.add(s);
    } else if (kind === 'medkit') {
      g.add(new THREE.Mesh(new THREE.BoxGeometry(0.5, 0.3, 0.35), new THREE.MeshLambertMaterial({ color: 0xe8e8e8 })));
      const c1 = new THREE.Mesh(new THREE.BoxGeometry(0.06, 0.31, 0.2), new THREE.MeshBasicMaterial({ color: 0xff2a2a })); g.add(c1);
      const c2 = new THREE.Mesh(new THREE.BoxGeometry(0.2, 0.31, 0.06), new THREE.MeshBasicMaterial({ color: 0xff2a2a })); g.add(c2);
    } else {
      gun = gun ?? FIRST_FOUND_WEAPON + ((Math.random() * 4) | 0);
      const m = this.player.vm.guns[gun].clone();
      m.visible = true;
      m.traverse((c) => { if (c.isSprite || c.isMesh && c.material.blending === THREE.AdditiveBlending) c.visible = false; });
      m.scale.setScalar(1.6);
      g.add(m);
    }
    this.level.addGlow(g, kind === 'gun' ? WEAPONS[gun].color : kind === 'ammo' ? 0xffc23a : 0xff5555, 3, 3.5, 0.5);
    g.position.copy(V(x, y, z + 0.45));
    this.scene.add(g);
    this.pickups.push({ kind, x, y, z, g, gun });
  }

  tryPickup() {
    const P = this.player;
    for (const p of this.pickups) {
      if (p.kind !== 'gun') continue;
      if (Math.hypot(p.x - P.pos.x, p.y - P.pos.y) > 1.8 || Math.abs(p.z - P.pos.z) > 1.5) continue;
      const old = P.slots[1].w;
      P.slots[1] = { w: p.gun, mag: WEAPONS[p.gun].mag, reserve: WEAPONS[p.gun].reserve };
      this.removePickup(p);
      this.addPickup('gun', p.x, p.y, p.z, old);
      P.slot = -1;
      P.select(1);
      this.audio.play('pickup');
      this.hud.flash(`PICKED UP ${WEAPONS[p.gun].name}`, 1.2);
      return;
    }
  }

  removePickup(p) { this.scene.remove(p.g); this.pickups.splice(this.pickups.indexOf(p), 1); }

  updatePickups(dt) {
    const P = this.player;
    this.pickupT += dt;
    if (this.pickupT > 45) { this.pickupT = 0; this.refillPickups(); }
    let prompt = null;
    for (const p of [...this.pickups]) {
      p.g.rotation.y += dt * 1.2;
      p.g.position.y = p.z + 0.45 + Math.sin(this.time * 2 + p.x) * 0.06;
      const d = Math.hypot(p.x - P.pos.x, p.y - P.pos.y);
      if (d > 1.6 || Math.abs(p.z - P.pos.z) > 1.5 || P.downed) continue;
      if (p.kind === 'ammo') {
        let took = false;
        for (const s of P.slots) { const max = WEAPONS[s.w].reserve; if (s.reserve < max) { s.reserve = Math.min(max, s.reserve + Math.ceil(max * 0.5)); took = true; } }
        if (took) { this.removePickup(p); this.audio.play('pickup'); this.hud.flash('AMMO', 0.8); }
      } else if (p.kind === 'medkit') {
        if (P.health < 100) { P.heal += 50; this.removePickup(p); this.audio.play('pickup'); this.hud.flash('+50 HEALTH', 0.8); }
      } else prompt = `E  TAKE ${WEAPONS[p.gun].name}`;
    }
    return prompt;
  }

  // ---------- Director ----------
  cap() { return Math.round(30 * this.diff.capScale * SOLO_CAP); }

  spawnInterval() {
    const m = this.mission;
    let iv;
    if (m === 'M1' && this.versions.m1 === 'A') iv = 2.6;
    else if (m === 'M3') iv = this.versions.m3 === 'B' && this.powerOff ? 2.2 : 1.1;
    else if (m === 'M4') iv = 1.6;
    else if (m === 'M5') iv = 5;
    else if (m === 'ESCAPE') iv = 1.4;
    else iv = 4 - Math.min(1, this.time / 240) * 1.6;
    if (this.player.downed) iv *= 1.6;
    else if (this.player.health > 75) iv *= 0.7;
    return iv * SOLO_INTERVAL;
  }

  rollType() {
    const t = this.time, hard = this.diff.name === 'HARD';
    const n = (type) => this.horde.list.filter((z) => !z.dead && z.type === type).length;
    if (t > 90 && Math.random() < 0.07 && n('grabber') < (hard ? 2 : 1)) return 'grabber';
    const w = { walker: 1, runner: t > 30 ? 0.35 : 0, screamer: t > 45 ? 0.12 : 0, brute: t > 120 && n('brute') - (this.dorsey ? 1 : 0) < (hard ? 2 : 1) ? 0.03 : 0 };
    let sum = 0;
    for (const k in w) sum += w[k];
    let r = Math.random() * sum;
    for (const k in w) { r -= w[k]; if (r <= 0) return k; }
    return 'walker';
  }

  spawnZombie(type) {
    const P = this.player;
    const candidates = MARKERS.zombieSpawns.filter(([x, y, z]) => {
      const d = Math.hypot(x - P.pos.x, y - P.pos.y);
      return d > 12 && d < 45 && Math.abs(z - P.pos.z) < 3.5;
    });
    if (!candidates.length) return null;
    // Prefer spots the player can't see.
    const e = P.eye();
    const hidden = candidates.filter(([x, y, z]) => {
      const dx = x - e.x, dy = y - e.y, dz = z + 1 - e.z, d = Math.hypot(dx, dy, dz);
      return this.level.raycast(e, { x: dx / d, y: dy / d, z: dz / d }, d) < d - 0.5;
    });
    const [x, y, z] = pick(hidden.length ? hidden : candidates);
    return this.horde.spawn(type || this.rollType(), x + (Math.random() - 0.5) * 2, y + (Math.random() - 0.5) * 2, z);
  }

  // ---------- Combat helpers ----------
  explode(p, radius, damage, big = 1) {
    this.fx.explosion(V(p.x, p.y, p.z + 0.3), radius);
    this.audio.play('explosion', { pos: p, big });
    const d = Math.hypot(p.x - this.player.pos.x, p.y - this.player.pos.y);
    this.shake(Math.max(0, 0.9 - d / 30) * big);
    let killed = 0;
    for (const z of this.horde.list) {
      if (z.dead) continue;
      const zd = Math.hypot(z.pos.x - p.x, z.pos.y - p.y, (z.pos.z - p.z) * 0.5);
      if (zd > radius + z.radius) continue;
      const wasHealth = z.health;
      z.hurt(damage * (1 - 0.5 * Math.min(1, zd / radius)), { kind: 'explosion', from: p });
      if (!z.dead && z.type !== 'boss') { z.vel.x += (z.pos.x - p.x) / (zd || 1) * 6; z.vel.y += (z.pos.y - p.y) / (zd || 1) * 6; z.stun = Math.max(z.stun, 0.6); }
      if (z.dead && wasHealth > 0) { killed++; this.player.onKill(z, false); }
    }
    if (killed) this.hud.hitmarker('kill');
    this.fx.decal(p.x, p.y, p.z, radius * 0.6);
    if (killed >= 3) { this.hitStop(0.06); this.slowMo(0.8, 0.3); }
  }

  shake(a) { this.trauma = Math.min(1, this.trauma + a); }
  shakeOffset() {
    const t = this.trauma * this.trauma, s = this.time * 30;
    const n = (k) => Math.sin(s * 1.3 + k) * 0.6 + Math.sin(s * 2.7 + k * 3) * 0.4;
    return { x: 0.035 * t * n(1), y: 0.035 * t * n(7), z: 0.04 * t * n(13) };
  }
  hitStop(d) { this.hitStopT = Math.max(this.hitStopT, d); }
  slowMo(dur, scale, force = false) {
    if (!force && (this.slowCool > 0 || this.slowT > 0)) return;
    this.slowT = this.slowDur = dur;
    this.slowScale = scale;
    this.slowCool = force ? 8 : 25;
    this.audio.slow?.(true);
  }
  timeScale(rawDt) {
    this.slowCool = Math.max(0, this.slowCool - rawDt);
    if (this.slowT <= 0) return 1;
    this.slowT -= rawDt;
    if (this.slowT <= 0) { this.audio.slow?.(false); return 1; }
    // Drop in fast, hold, then ease back to full speed over the last 40%.
    const k = this.slowT / this.slowDur;
    if (k > 0.4) return this.slowScale;
    const e = k / 0.4;
    return 1 - (1 - this.slowScale) * e * e;
  }
  noise() {}

  // ---------- Cinematics ----------
  // In-engine cutscenes, filmed live in the level. Each scene is a short list of camera shots;
  // the last shot of most scenes flies back into the player's eyes so play picks up without a cut.
  setupCine() {
    const cut = this.hud.cut;
    cut.director = (name) => (this.cineShots[name] ? () => this.cineShots[name]() : null);
    cut.onCue = (kind, shot) => {
      if (kind === 'open') this.audio.play('sting');
      else if (shot.dip !== false) this.audio.play('whoosh');
      if (shot.line) this.audio.play('radio', { dur: Math.min(4, 1 + shot.line.length * 0.04) });
    };
    const W = (x, y, z) => V(x, y, z);
    const P = this.player;
    const eye = () => W(P.pos.x, P.pos.y, P.pos.z + 1.62);
    const fwd = () => [Math.cos(P.yaw), Math.sin(P.yaw)];
    const objPos = () => { const o = this.objective; const p = o?.pos || o?.track?.(); return p ? [p[0], p[1], p[2] || 0] : null; };
    const missionCap = () => {
      const [id, ...rest] = (this.missionTitle || '').split('  ');
      const n = id.replace(/^M/, '');
      return [/^\d$/.test(n) ? `MISSION ${n}` : id, rest.join('  ')];
    };
    // Last shot: from over the shoulder into the player's own view.
    const handback = (dur = 1.8, extra = {}) => {
      const [fx, fy] = fwd();
      const back = this.clearDist(P.pos.x, P.pos.y, P.pos.z + 2.1, -fx, -fy, 0.25, 3.2);
      return { from: W(P.pos.x - fx * back, P.pos.y - fy * back, P.pos.z + 2.1 + back * 0.2), look: () => W(P.pos.x + fx * 6, P.pos.y + fy * 6, P.pos.z + 1.2), toCam: () => P.camera, dur, fov: 48, dip: false, ...extra };
    };
    // Frames a point from the clearest side, then drifts around it.
    const reveal = (p, dur, extra = {}) => {
      const [x, y, z] = p;
      let best = null;
      for (let i = 0; i < 12; i++) {
        const a = (i / 12) * Math.PI * 2;
        const d = this.clearDist(x, y, z + 1.0, Math.cos(a), Math.sin(a), 0.38, 6.5);
        const d2 = this.clearDist(x, y, z + 1.0, Math.cos(a + 0.5), Math.sin(a + 0.5), 0.38, 6.5);
        const s = Math.min(d, d2);
        if (!best || s > best.s) best = { a, s };
      }
      const r = Math.max(1.6, best.s);
      const c = (a, k) => W(x + Math.cos(a) * r * k, y + Math.sin(a) * r * k, z + 1.2 + r * k * 0.22);
      return { from: c(best.a, 1), to: c(best.a + 0.5, 0.82), look: () => { const q = objPos() || p; return W(q[0], q[1], q[2] + 1.0); }, dur, fov0: 46, fov1: 40, ...extra };
    };

    this.cineShots = {
      intro: () => [
        { from: W(-97, 23, 15), look0: W(-50, 0, 3), to: W(-90, 16, 10), look1: W(-56, 0, 2), dur: 4.2, fov: 46, fog: 0.011, dof: 0,
          cap: ['MIDNIGHT', 'The bird went down in the hospital yard.'] },
        { from: W(-53.5, 10, 5), look0: W(-62, 0, 0.6), to: W(-55.5, 6.5, 3.2), look1: W(-63, -1, 0.9), dur: 3.6, fov: 40, fog: 0.018,
          line: 'Is anyone alive on that bird? This is Dr. Vale. Answer me.' },
        (() => {
          const [fx, fy] = fwd(), b = this.clearDist(P.pos.x, P.pos.y, P.pos.z + 2, -fx, -fy, 0.1, 5);
          const ahead = W(P.pos.x + fx * 9, P.pos.y + fy * 9, P.pos.z + 1.1);
          return { from: W(P.pos.x - fx * b + fy * 1.6, P.pos.y - fy * b - fx * 1.6, P.pos.z + 2.4), look: ahead, to: W(P.pos.x - fx * b * 0.7 + fy * 0.8, P.pos.y - fy * b * 0.7 - fx * 0.8, P.pos.z + 2.0), dur: 3.4, fov: 46, dof: 0.35, cap: missionCap(), line: this.lastSay };
        })(),
        handback(1.7),
      ],
      m2: () => { const p = objPos(); return p ? [{ ...reveal(p, 3.6), cap: missionCap(), line: this.lastSay }, handback()] : null; },
      m3: () => { const p = objPos(); return p ? [{ ...reveal(p, 3.6), cap: missionCap(), line: this.lastSay }, handback()] : null; },
      m4: () => [
        { from: W(97, 27, 17), look0: W(67, 0, 6), to: W(90, 21, 12.5), look1: W(68, 0, 7), dur: 3.8, fov: 44, fog: 0.012, dof: 0, cap: missionCap(), line: this.lastSay },
        handback(),
      ],
      boss: () => {
        const b = this.boss; if (!b) return null;
        const dx = P.pos.x - b.pos.x, dy = P.pos.y - b.pos.y, l = Math.hypot(dx, dy) || 1;
        const ux = dx / l, uy = dy / l, sx = -uy, sy = ux;
        b.yaw = Math.atan2(uy, ux); b.sync?.();
        const head = () => { const h = b.headPos(); return W(h.x, h.y, h.z); };
        const at = (d, s, z) => W(b.pos.x + ux * d + sx * s, b.pos.y + uy * d + sy * s, b.pos.z + z);
        return [
          { from: at(15, 5, 1.3), look: head, to: at(11, 2.5, 1.0), dur: 2.8, fov: 40, fog: 0.016, cap: ['SUBJECT SEVEN', 'Break its armour. Then hit the back.'],
            enter: () => this.audio.play('groan', { type: 'boss' }) },
          { from: at(8, -2, 0.8), look0: () => head().add(new THREE.Vector3(0, -1.6, 0)), to: at(6.4, -1.2, 0.7), look1: head, dur: 2.6, fov0: 38, fov1: 33, roll0: 0.05, roll1: -0.03,
            line: this.lastSay, enter: () => { this.audio.play('groan', { type: 'boss' }); this.audio.play('sting'); } },
          handback(1.8),
        ];
      },
      bosskill: () => {
        const b = this.bossFall || { x: 76, y: -10, z: 6 };
        const orbit = (a, r, z) => W(b.x + Math.cos(a) * r, b.y + Math.sin(a) * r, b.z + z);
        const a0 = Math.atan2(P.pos.y - b.y, P.pos.x - b.x);
        return [
          { from: orbit(a0 + 0.6, 8.5, 3.4), to: orbit(a0 - 0.4, 6.5, 2.2), look: W(b.x, b.y, b.z + 1.0), dur: 3.6, fov: 44, track: true,
            cap: ['SUBJECT SEVEN IS DOWN', 'The roof is quiet for the first time tonight.'], line: this.lastSay,
            // Slow motion can leave the body mid-fall; let it finish falling before the camera arrives.
            enter: () => { const z = this.boss; if (z?.dead && z.deadT < 0.6) z.update(0.6 - z.deadT, P, this.level, [], this); } },
          { from: W(P.pos.x, P.pos.y, P.pos.z + 2.2), look0: W(P.pos.x + 30, P.pos.y + 6, P.pos.z + 3), to: W(P.pos.x - 1, P.pos.y - 0.5, P.pos.z + 2.4), look1: W(P.pos.x + 30, P.pos.y + 10, P.pos.z + 11), dur: 3.4, fov: 50, fog: 0.012, dof: 0,
            line: "Bird's in the air. Hold that roof, it's coming in from the east." },
          handback(1.6),
        ];
      },
      liftoff: () => {
        const h = this.heli; if (!h) return null;
        const pad = h.g.position.clone();
        const face = (pitch) => { const q = h.g.position; h.g.lookAt(2 * q.x - away.x, q.y, 2 * q.z - away.z); h.g.rotateX(-pitch); };
        const lift = (u) => { h.g.position.set(pad.x, pad.y + u * u * 6, pad.z); face(u * 0.06); };
        const away = W(125, -15, 30);
        const climb = pad.clone().add(new THREE.Vector3(0, 6, 0));
        const dawn0 = this.level.skyMat.uniforms.dawn.value;
        const heli = () => h.g.position;
        return [
          { from: W(60, -13, 7.4), look: () => heli().clone().add(new THREE.Vector3(0, 1.4, 0)), to: W(61.5, -11.5, 8.8), dur: 3.0, fov: 42, track: true, fog: 0.015,
            cap: ['WHEELS UP', 'The cure is on board.'], line: "That's the cure. You did it. Now get out of the dark.", tick: (u) => lift(u), skipTo: () => lift(1) },
          { from: W(38, -40, 13), look: heli, to: W(43, -37, 16), dur: 4.2, fov0: 46, fov1: 36, track: true, fog: 0.008, dof: 0, line: '',
            tick: (u) => { const k = u * u * (3 - 2 * u); h.g.position.lerpVectors(climb, away, k); face(0.06 + Math.sin(u * Math.PI) * 0.12); this.level.setDawn(dawn0 + (1 - dawn0) * u); } },
        ];
      },
    };
  }

  // How far you can go from a point along a direction before hitting level geometry (stops short of it).
  clearDist(x, y, z, dx, dy, dz, max) {
    const l = Math.hypot(dx, dy, dz) || 1; dx /= l; dy /= l; dz /= l;
    const S = this.level.solids, m = 0.35;
    for (let d = 0.3; d <= max; d += 0.2) {
      const px = x + dx * d, py = y + dy * d, pz = z + dz * d;
      for (const b of S) if (px > b.x0 - m && px < b.x1 + m && py > b.y0 - m && py < b.y1 + m && pz > b.z0 - m && pz < b.z1 + m) return Math.max(0.3, d - 0.4);
    }
    return max;
  }

  // While a cutscene plays, the world holds still but keeps its lights, sparks and fog alive.
  cineTick(dt) {
    const cut = this.hud.cut;
    this.player.updateCamera(dt, 0);
    if (!cut.engineActive) return;
    this.fx.update(dt);
    const P = this.player;
    this.level.updateLights(dt, P.pos.x, P.pos.y, P.pos.z, this.time);
    if (this.rotor) this.rotor.rotation.y += dt * 30;
    const shot = cut.active.shots?.[cut.shotIx];
    const want = shot?.fog ?? this.baseFog;
    this.scene.fog.density += (want - this.scene.fog.density) * Math.min(1, dt * 6);
    if (cut.t < 0.1) this.scene.fog.density = want;
    const c = cut.camera;
    this.followMoon(c.position.clone().add(new THREE.Vector3(0, 0, -15).applyQuaternion(c.quaternion)), dt);
  }

  // The moon's shadow map covers the area around whatever the camera is looking at.
  followMoon(p) {
    if (!this.moon.castShadow) return;
    this.moon.target.position.set(Math.round(p.x), 0, Math.round(p.z));
    this.moon.position.copy(this.moon.target.position).addScaledVector(this.level.moonDir, 120);
    this.moon.target.updateMatrixWorld();
  }

  makeHeli() {
    const g = new THREE.Group();
    const body = new THREE.MeshLambertMaterial({ color: 0x2f3a2c });
    const b = new THREE.Mesh(new THREE.BoxGeometry(2.4, 2, 5), body); b.position.y = 1.4; g.add(b);
    const tail = new THREE.Mesh(new THREE.BoxGeometry(0.5, 0.5, 5), body); tail.position.set(0, 1.9, 4.5); g.add(tail);
    const glass = new THREE.Mesh(new THREE.BoxGeometry(2.2, 1.2, 1.2), new THREE.MeshLambertMaterial({ color: 0x0d1820 })); glass.position.set(0, 1.6, -2.6); g.add(glass);
    this.rotor = new THREE.Mesh(new THREE.BoxGeometry(11, 0.06, 0.35), new THREE.MeshLambertMaterial({ color: 0x111111 })); this.rotor.position.y = 2.6; g.add(this.rotor);
    for (const x of [-1, 1]) { const s = new THREE.Mesh(new THREE.BoxGeometry(0.1, 0.1, 3.5), body); s.position.set(x, 0.1, 0); g.add(s); }
    const lamp = new THREE.SpotLight(0xffffff, 300, 60, 0.4, 0.6, 1); lamp.position.set(0, 0.5, -2); lamp.target.position.set(0, -10, -4); g.add(lamp); g.add(lamp.target);
    const beacon = new THREE.PointLight(0xff2222, 20, 15); beacon.position.y = 2.2; g.add(beacon);
    g.position.copy(V(150, 40, 45));
    this.scene.add(g);
    return { g, t: 0, landed: false };
  }

  // ---------- Frame ----------
  update(rawDt) {
    if (this.paused || this.over) { if (this.over) this.player.updateCamera(rawDt, 0); return; }
    // Cutscene still on screen: the world waits.
    if (this.hud.cut.playing) { for (const k in this.player.keys) this.player.keys[k] = false; this.player.mouse.left = false; this.cineTick(rawDt); return; }
    if (this.scene.fog.density !== this.baseFog) this.scene.fog.density = this.baseFog;
    this.followMoon(this.player.camera.position, rawDt);
    let dt = Math.min(rawDt, 0.05);
    const ts = this.timeScale(rawDt);
    this.slowNow = ts;
    dt *= ts;
    if (this.hitStopT > 0) { this.hitStopT -= rawDt; dt *= 0.08; }
    if (this.winT > 0) { this.winT -= rawDt; if (this.winT <= 0) { this.hud.cut.play('liftoff', () => this.finishWin()); return; } }
    this.time += dt;
    this.missionT += dt;
    this.clock -= dt;
    if (this.clock <= 0) { this.lose('The sun came up. Nobody walks out of here now.'); return; }
    this.trauma = Math.max(0, this.trauma - dt * 1.6);
    const P = this.player;
    this.level.setDawn(1 - Math.min(1, this.clock / (this.diff.clock * 0.55)));
    const half = this.level.updateLift(dt, [P.pos]);
    if (half && this.mission === 'M4') {
      for (let i = 0; i < 4; i++) this.horde.spawn(i % 2 ? 'runner' : 'walker', 43 + (i % 2) * 1.5, 14 + (i >> 1) * 1.5, this.level.lift.z + 2.2);
      this.say('Something is in the shaft! On the hatch!');
      this.shake(0.3);
    }
    if (this.level.lift.dz && Math.abs(P.pos.x - 44) < 2 && Math.abs(P.pos.y - 15) < 2 && Math.abs(P.pos.z - (this.level.lift.z - this.level.lift.dz)) < 0.3) P.pos.z = this.level.lift.z;
    P.update(dt);
    this.level.updateFlow(P.pos.x, P.pos.y, P.pos.z);
    this.horde.update(dt, P, this.level, this);
    this.fx.update(dt);
    this.level.updateLights(dt, P.pos.x, P.pos.y, P.pos.z, this.time);
    this.audio.setIndoorHum(this.mission !== 'M3' || !this.powerOff);

    // Director
    if (!this.mission.startsWith('SAFE')) {
      this.spawnT -= dt;
      if (this.spawnT <= 0) {
        this.spawnT = this.spawnInterval();
        if (this.horde.count() < this.cap() + (this.boss && !this.boss.dead ? 1 : 0)) this.spawnZombie();
      }
    }
    let prompt = this.updatePickups(dt);
    prompt = this.updateObjective(dt) || prompt;
    if (P.downed) prompt = `HOLD F TO GET UP  ${Math.ceil(P.bleed)}s`;
    this.hud.prompt(prompt);
    this.hud.timer(fmt(this.clock), this.clock < 120);
    for (const o of this.objects) o.g.rotation.y += dt;
    if (this.heli) this.updateHeli(dt);
  }

  updateObjective(dt) {
    const P = this.player, o = this.objective;
    if (!o) return null;
    let target = o.track ? o.track() : o.pos;
    this.hud.waypoint(target, this);
    let prompt = null;
    const near = (t, r) => t && Math.hypot(t[0] - P.pos.x, t[1] - P.pos.y) < r && Math.abs((t[2] || 0) - P.pos.z) < 2.5;
    const m = this.mission;
    if (m.startsWith('SAFE')) {
      this.safeT -= dt;
      const crate = this.objects.find((x) => x.kind === 'crate');
      if (crate && near(crate.p, 2.2)) {
        for (const s of P.slots) s.reserve = WEAPONS[s.w].reserve;
        P.heal += 100 - P.health;
        this.scene.remove(crate.g); this.objects.splice(this.objects.indexOf(crate), 1);
        this.audio.play('pickup'); this.hud.flash('RESUPPLIED: FULL AMMO AND HEALTH', 1.5);
      }
      this.hud.mission(`SAFE ROOM  RESUPPLY. MOVING ON IN ${Math.ceil(this.safeT)} S (ENTER TO GO NOW)`);
      if (this.safeT <= 0 || P.keys.Enter) { P.keys.Enter = false; this.startMission(this.safeNext); }
      return null;
    }
    if (o.hold) {
      const inside = near(o.pos, o.radius);
      if (inside) this.progress += dt;
      this.hud.objectiveBar(this.progress / o.hold, inside ? `${Math.ceil(o.hold - this.progress)} S` : 'GET BACK IN THE ZONE');
      if (this.progress >= o.hold) {
        this.hud.objectiveBar(null);
        if (m === 'M1') { this.setMission('M1  GET INSIDE THE HOSPITAL', { pos: [-37, 0, 0], radius: 4.5, reach: true }); this.say('Good. Now inside, west doors.'); this.audio.play('objective'); }
        else this.advance();
      }
      this.zoneRing(o.pos, o.radius);
      return null;
    }
    this.zoneRing(null);
    if (o.reach && near(o.pos, o.radius)) {
      if (o.needHeli) { if (this.heli?.landed) this.win(); else prompt = 'WAIT FOR THE BIRD'; }
      else this.advance();
      return prompt;
    }
    if (o.item) {
      const it = this.objects.find((x) => x.kind === o.item);
      if (it && near(it.p, 1.8)) {
        prompt = `F  TAKE ${o.item === 'cure' ? 'THE CURE' : 'THE KEYCARD'}`;
        if (P.keys.KeyF || P.keys.KeyE) {
          this.scene.remove(it.g); this.objects.splice(this.objects.indexOf(it), 1);
          this.audio.play('pickup');
          if (o.item === 'keycard') { this.hud.flash('KEYCARD', 1.2); this.advance(); }
          else {
            P.carrying = true;
            this.hud.flash('YOU HAVE THE CURE. G FOR A CURE PULSE', 2.5);
            this.setMission('M4  GET THE CURE TO THE ROOF', { pos: MARKERS.roofGoal, radius: 6.5, reach: true, deliver: true });
          }
        }
      }
      return prompt;
    }
    if (o.deliver && near(o.pos, o.radius)) { P.carrying = false; this.advance(); return null; }
    if (o.use) {
      if (near(o.pos, o.radius)) {
        if (P.keys.KeyF) {
          this.interactHold += dt;
          this.hud.progress(o.label, this.interactHold / o.use);
          if (this.interactHold >= o.use) {
            this.interactHold = 0; this.hud.progress(null);
            this.powerOff = false;
            if (this.switchLight) this.switchLight.material.color.setHex(0x22ff55);
            this.say('Power is back! Get to the lab, sixty seconds.');
            this.setMission('M3  DEFEND LAB B3 FOR 60 SECONDS', { pos: [this.lab[0], this.lab[1], 0], radius: 6.5, hold: 60 });
            this.audio.play('objective');
          }
        } else { if (this.interactHold > 0) this.hud.progress(null); this.interactHold = 0; prompt = `HOLD F  ${o.label === 'RESTORING POWER' ? 'TURN THE POWER ON' : 'USE'}`; }
      }
    }
    return prompt;
  }

  zoneRing(pos, radius) {
    if (!pos) { if (this.ringMesh) this.ringMesh.visible = false; return; }
    if (!this.ringMesh) {
      this.ringMesh = new THREE.Mesh(new THREE.RingGeometry(0.96, 1, 64), new THREE.MeshBasicMaterial({ color: 0x66ccff, transparent: true, opacity: 0.5, side: THREE.DoubleSide, depthWrite: false, blending: THREE.AdditiveBlending }));
      this.ringMesh.rotation.x = -Math.PI / 2;
      this.scene.add(this.ringMesh);
    }
    this.ringMesh.visible = true;
    this.ringMesh.position.copy(V(pos[0], pos[1], (pos[2] || 0) + 0.05));
    this.ringMesh.scale.setScalar(radius);
    this.ringMesh.material.opacity = 0.35 + 0.15 * Math.sin(this.time * 4);
  }

  updateHeli(dt) {
    const h = this.heli;
    h.t += dt;
    this.rotor.rotation.y += dt * 30;
    const target = V(72, 0, 6.1);
    const start = V(150, 40, 45);
    const k = Math.min(1, h.t / 18);
    const e = 1 - Math.pow(1 - k, 3);
    h.g.position.lerpVectors(start, target, e);
    h.g.position.y += (1 - e) * 10 * Math.sin(k * Math.PI);
    h.g.lookAt(target.x - 10, h.g.position.y, target.z);
    if (k >= 1 && !h.landed) { h.landed = true; this.hud.flash('THE BIRD IS DOWN. GET ON!', 2); }
    h.rotorT = (h.rotorT || 0) - dt;
    if (h.rotorT <= 0) { h.rotorT = 0.72; this.audio.play('rotor', { pos: { x: -h.g.position.z * 0 + h.g.position.x, y: -h.g.position.z } }); }
  }
}
