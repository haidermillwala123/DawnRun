// The player: movement, guns, knife, abilities and ultimates (DawnRunCharacter*.cpp), played solo.
import * as THREE from 'three';
import { V } from './level.js';
import { WEAPONS, PATTERNS, KNIFE, PLAYER as PL, HEROES, MACHINE_PISTOL } from './data.js';
import { ViewModel } from './viewmodel.js';

const D2R = Math.PI / 180;

export class Player {
  constructor(game, heroIndex) {
    this.game = game;
    this.hero = HEROES[heroIndex];
    this.heroIndex = heroIndex;
    this.camera = new THREE.PerspectiveCamera(75, 1, 0.05, 1200);
    this.camera.rotation.order = 'YXZ';
    this.vm = new ViewModel(game.renderer);
    this.pos = { x: 0, y: 0, z: 0 };
    this.vel = { x: 0, y: 0, z: 0 };
    this.yaw = 0; this.pitch = 0;
    this.health = PL.maxHealth;
    this.grounded = true;
    this.crouch = 0;
    this.keys = {};
    this.mouse = { left: false, right: false };
    this.look = { dx: 0, dy: 0 };
    this.slots = [
      { w: this.hero.weapon, mag: WEAPONS[this.hero.weapon].mag, reserve: WEAPONS[this.hero.weapon].reserve },
      { w: MACHINE_PISTOL, mag: WEAPONS[MACHINE_PISTOL].mag, reserve: WEAPONS[MACHINE_PISTOL].reserve },
    ];
    this.slot = 0; // 0, 1 or 'knife'
    this.fireT = 0; this.lastShot = -10; this.shotIndex = 0;
    this.recoil = { p: 0, y: 0 };
    this.punch = { p: 0, y: 0, vp: 0, vy: 0 };
    this.reloading = 0; this.reloadDur = 1;
    this.knifeT = 0; this.knifeSwing = 0;
    this.abilityCd = 0; this.ult = 0;
    this.shoveCharges = PL.shoveCharges; this.shoveT = 0;
    this.cureCd = 0;
    this.downed = false; this.dead = false; this.bleed = 0; this.reviveHold = 0;
    this.revives = game.diff.revives;
    this.invuln = 0;
    this.stepDist = 0;
    this.landDip = 0;
    this.sprintBlock = 0;
    this.heal = 0;
    this.sticky = null;
    this.shield = null;
    this.carrying = false;
    this.pinnedBy = null;
    this.flashlightOn = true;
    this.lowAmmoWarned = false;
    this.heartT = 0;
    this.camOffset = new THREE.Vector3();
    this.flashlight = new THREE.SpotLight(0xfff1dc, 40, 38, 0.42, 0.55, 1.2);
    this.flashlight.position.set(0.25, -0.2, 0);
    this.flashlight.target.position.set(0, 0, -1);
    // Shadows from the flashlight: zombies throw long shapes on the walls behind them.
    this.flashlight.castShadow = game.renderer.shadowMap.enabled;
    this.flashlight.shadow.mapSize.set(1024, 1024);
    this.flashlight.shadow.camera.near = 0.3;
    this.flashlight.shadow.camera.far = 38;
    this.flashlight.shadow.bias = -0.0004;
    this.flashlight.shadow.normalBias = 0.03;
    this.camera.add(this.flashlight);
    this.camera.add(this.flashlight.target);
    game.scene.add(this.camera);
    this.vm.show(0);
  }

  get weapon() { return this.slot === 'knife' ? null : WEAPONS[this.slots[this.slot].w]; }
  get ammo() { return this.slot === 'knife' ? null : this.slots[this.slot]; }

  spawnAt(x, y, yawDeg) {
    this.pos = { x, y, z: 0 };
    this.yaw = yawDeg * D2R;
    this.pitch = 0;
  }

  // ---------- Input ----------
  key(code, down) {
    this.keys[code] = down;
    if (!down || this.game.paused) return;
    if (this.dead) return;
    switch (code) {
      case 'KeyR': this.startReload(); break;
      case 'Digit1': this.select(0); break;
      case 'Digit2': this.select(1); break;
      case 'Digit3': this.select('knife'); break;
      case 'KeyQ': this.ability(); break;
      case 'KeyX': this.ultimate(); break;
      case 'KeyV': this.shove(); break;
      case 'KeyG': this.curePulse(); break;
      case 'KeyL': this.flashlightOn = !this.flashlightOn; break;
      case 'KeyE': this.game.tryPickup(); break;
    }
  }

  wheel(dy) {
    const order = [0, 1, 'knife'];
    const i = order.indexOf(this.slot);
    this.select(order[(i + (dy > 0 ? 1 : 2)) % 3]);
  }

  select(s) {
    if (s === this.slot || this.downed) return;
    this.slot = s;
    this.reloading = 0;
    this.shotIndex = 0;
    this.fireT = Math.max(this.fireT, 0.35);
    this.vm.show(s === 'knife' ? 'knife' : this.slots[s].w);
    this.game.audio.play('swap');
  }

  // ---------- Damage ----------
  damage(amount, from, silent = false) {
    if (this.dead || this.invuln > 0) return;
    if (this.downed) { this.bleed -= amount * 0.05; return; }
    this.health -= amount;
    if (!silent || Math.random() < 0.05) {
      this.game.audio.play('hurt');
      if (from) this.game.hud.damageFrom(Math.atan2(from.y - this.pos.y, from.x - this.pos.x) - this.yaw);
      this.game.shake(Math.min(0.5, 0.12 + amount / 60));
      this.punch.vp -= 2.5; this.punch.vy += (Math.random() - 0.5) * 4;
    }
    this.game.hud.hurt(amount);
    if (this.health <= 0) this.goDown();
  }

  knock(vx, vy, vz) { this.vel.x += vx; this.vel.y += vy; this.vel.z = Math.max(this.vel.z, vz); this.grounded = false; }

  goDown() {
    this.health = 0;
    if (this.pinnedBy) this.pinnedBy.releasePin(this);
    if (this.revives <= 0) { this.die(); return; }
    this.downed = true;
    this.bleed = PL.bleedOut;
    this.reviveHold = 0;
    this.select(this.slot === 'knife' ? 1 : this.slot);
    this.game.audio.play('down');
    this.game.hud.flash(`YOU'RE DOWN. HOLD F TO GET BACK UP (${this.revives} LEFT)`, 4);
  }

  die() {
    this.dead = true;
    this.downed = false;
    this.game.lose('The whole squad went down.');
  }

  revive() {
    this.downed = false;
    this.revives -= 1;
    this.health = 30;
    this.invuln = 1.5;
    this.game.hud.flash(this.revives > 0 ? `BACK UP. ${this.revives} SELF-REVIVE${this.revives > 1 ? 'S' : ''} LEFT` : 'BACK UP. NO SELF-REVIVES LEFT', 2.5);
    this.game.audio.play('ability');
    // Shove everything nearby off you.
    for (const z of this.game.horde.list) {
      if (z.dead) continue;
      const d = Math.hypot(z.pos.x - this.pos.x, z.pos.y - this.pos.y);
      if (d < 4 && z.type !== 'boss') { z.stun = Math.max(z.stun, 1.2); z.vel.x = (z.pos.x - this.pos.x) / d * 6; z.vel.y = (z.pos.y - this.pos.y) / d * 6; }
    }
  }

  // ---------- Update ----------
  update(dt) {
    const g = this.game;
    if (this.dead) { this.updateCamera(dt, 0); return; }
    this.invuln = Math.max(0, this.invuln - dt);
    const prevCd = this.abilityCd;
    this.abilityCd = Math.max(0, this.abilityCd - dt);
    if (prevCd > 0 && prevCd < 900 && this.abilityCd <= 0) g.audio.play('ready');
    this.cureCd = Math.max(0, this.cureCd - dt);
    this.fireT -= dt;
    this.knifeT -= dt;
    this.knifeSwing = Math.max(0, this.knifeSwing - dt / 0.3);
    this.sprintBlock = Math.max(0, this.sprintBlock - dt);
    if (this.shoveCharges < PL.shoveCharges) { this.shoveT += dt; if (this.shoveT >= PL.shoveRecharge) { this.shoveT = 0; this.shoveCharges++; } }
    if (this.heal > 0) { const h = Math.min(this.heal, 15 * dt); this.heal -= h; this.health = Math.min(PL.maxHealth, this.health + h); }

    // Downed: crawl, bleed out, hold F to get up.
    if (this.downed) {
      this.bleed -= dt;
      if (this.keys.KeyF) {
        this.reviveHold += dt;
        g.hud.progress('GETTING UP', this.reviveHold / PL.selfRevive);
        if (this.reviveHold >= PL.selfRevive) this.revive();
      } else { if (this.reviveHold > 0) g.hud.progress(null); this.reviveHold = 0; }
      if (this.bleed <= 0) { this.die(); return; }
    }

    // Movement
    const f = (this.keys.KeyW ? 1 : 0) - (this.keys.KeyS ? 1 : 0);
    const s = (this.keys.KeyD ? 1 : 0) - (this.keys.KeyA ? 1 : 0);
    const ads = this.mouse.right && this.slot !== 'knife' && !this.downed;
    this.ads = ads;
    const wantCrouch = (this.keys.KeyC || this.keys.ControlLeft) && !this.downed;
    this.crouch += ((wantCrouch ? 1 : 0) - this.crouch) * Math.min(1, dt * 10);
    const sprint = this.keys.ShiftLeft && f > 0 && !ads && !this.downed && !this.mouse.left && !this.reloadingBlocksSprint() && this.crouch < 0.3 && !this.carrying;
    this.sprinting = sprint;
    let speed = PL.walk * (sprint ? PL.sprintMult : 1) * (ads ? PL.adsMult : 1) * (1 - this.crouch * (1 - PL.crouchMult));
    if (this.downed) speed = 1.0;
    if (this.carrying) speed *= 0.9;
    if (this.pinnedBy) speed = 0;
    const cy = Math.cos(this.yaw), sy = Math.sin(this.yaw);
    let wx = cy * f + sy * s, wy = sy * f - cy * s;
    const wl = Math.hypot(wx, wy);
    if (wl > 0) { wx /= wl; wy /= wl; }
    const accel = this.grounded ? 14 : 3;
    this.vel.x += (wx * speed - this.vel.x) * Math.min(1, accel * dt);
    this.vel.y += (wy * speed - this.vel.y) * Math.min(1, accel * dt);
    if (this.keys.Space && this.grounded && !this.downed && !this.pinnedBy) {
      this.vel.z = PL.jump; this.grounded = false; g.audio.play('jump');
    }
    this.vel.z -= PL.gravity * dt;
    const L = g.level;
    const prevZ = this.pos.z, prevX = this.pos.x, prevY = this.pos.y;
    this.pos.x += this.vel.x * dt;
    this.pos.y += this.vel.y * dt;
    const h = PL.height - this.crouch * 0.6;
    L.collide(this.pos, PL.radius, h);
    let nz = this.pos.z + this.vel.z * dt;
    const floor = L.floorAt(this.pos.x, this.pos.y, this.pos.z, PL.radius * 0.8);
    const ceil = L.ceilingAt(this.pos.x, this.pos.y, this.pos.z, PL.radius * 0.8);
    if (nz + h > ceil && this.vel.z > 0) { nz = ceil - h; this.vel.z = 0; }
    if (nz <= floor) {
      if (!this.grounded && this.vel.z < -5) { g.audio.play('land', { v: -this.vel.z }); this.landDip = Math.min(0.25, -this.vel.z * 0.02); this.vm.state.land = 1; }
      nz = floor; this.vel.z = 0; this.grounded = true;
    } else if (nz > floor + 0.05) {
      // Walking down steps: stay glued when the drop is small.
      if (this.grounded && this.vel.z <= 0 && this.pos.z - floor < STEP_DOWN) { nz = floor; this.vel.z = 0; }
      else this.grounded = false;
    }
    this.pos.z = nz;
    const moved = Math.hypot(this.pos.x - prevX, this.pos.y - prevY);
    this.moveSpeed = moved / Math.max(dt, 1e-4);
    if (this.grounded && moved > 0) {
      this.stepDist += moved;
      if (this.stepDist > (sprint ? 2.6 : 2.0)) { this.stepDist = 0; g.audio.play('step', { run: sprint, vol: this.crouch > 0.5 ? 0.4 : 1 }); }
    }

    // Recoil recovers toward where you were aiming once you stop shooting.
    if (g.time - this.lastShot > 0.12) {
      const k = Math.min(1, dt * 7);
      const rp = this.recoil.p * k, ry = this.recoil.y * k;
      this.recoil.p -= rp; this.recoil.y -= ry;
      this.pitch -= rp; this.yaw -= ry;
    }
    if (g.time - this.lastShot > 0.35) this.shotIndex = 0;
    // View punch is a spring: kicks fast, settles fast, never moves the aim.
    this.punch.vp += (-this.punch.p * 160 - this.punch.vp * 18) * dt;
    this.punch.vy += (-this.punch.y * 160 - this.punch.vy * 18) * dt;
    this.punch.p += this.punch.vp * dt; this.punch.y += this.punch.vy * dt;

    // Shooting
    if (this.reloading > 0) {
      this.reloading -= dt;
      if (this.reloading <= 0) this.finishReload();
    }
    if (this.mouse.left && !this.pinnedBy) {
      if (this.slot === 'knife') this.stab();
      else this.tryFire();
    }
    if (this.slot !== 'knife' && this.ammo.mag === 0 && this.ammo.reserve > 0 && this.reloading <= 0 && this.fireT <= 0 && !this.mouse.left) this.startReload();

    // Sticky bomb flight
    if (this.sticky) this.updateSticky(dt);
    if (this.shield) { this.shield.t -= dt; if (this.shield.t <= 0) this.removeShield(); }
    if (this.strike) { this.strike.t -= dt; if (this.strike.t <= 0) this.landStrike(); }

    // Low health heartbeat
    if (this.health < 30 && !this.downed) { this.heartT -= dt; if (this.heartT <= 0) { this.heartT = 0.9; g.audio.play('heartbeat'); } }

    this.updateCamera(dt, h);
  }

  reloadingBlocksSprint() { return false; }

  updateCamera(dt, h) {
    const g = this.game;
    this.pitch = Math.max(-1.5, Math.min(1.5, this.pitch));
    this.landDip += -this.landDip * Math.min(1, dt * 6);
    const eyeH = this.dead ? 0.3 : this.downed ? 0.55 : PL.eye - this.crouch * (PL.eye - PL.crouchEye);
    this.eyeSmooth = this.eyeSmooth === undefined ? eyeH : this.eyeSmooth + (eyeH - this.eyeSmooth) * Math.min(1, dt * 10);
    // Smooth the camera over steps.
    this.camZ = this.camZ === undefined ? this.pos.z : this.camZ + (this.pos.z - this.camZ) * Math.min(1, dt * 16);
    if (Math.abs(this.camZ - this.pos.z) > 1) this.camZ = this.pos.z;
    const bob = this.grounded && this.moveSpeed > 0.5 ? Math.abs(Math.sin(this.vm.state.bobT)) * 0.03 * (this.ads ? 0.3 : 1) : 0;
    const shake = g.shakeOffset();
    this.camera.position.copy(V(this.pos.x, this.pos.y, this.camZ + this.eyeSmooth - this.landDip + bob));
    this.camera.rotation.y = this.yaw - Math.PI / 2 + this.punch.y * D2R + shake.y;
    this.camera.rotation.x = this.pitch + this.punch.p * D2R + shake.x;
    this.camera.rotation.z = shake.z + (this.downed ? 0.25 : 0) + (this.dead ? 0.6 : 0);
    const w = this.weapon;
    const targetFov = this.ads && w ? (w.scope ? 22 : w.pellets > 1 ? 62 : 55) : (this.sprinting ? 80 : 75);
    this.camera.fov += (targetFov - this.camera.fov) * Math.min(1, dt * 14);
    this.camera.updateProjectionMatrix();
    this.flashlight.intensity = this.flashlightOn ? 40 : 0;
    this.scoped = !!(w && w.scope && this.ads && this.camera.fov < 30);
    this.vm.update(dt, {
      moveSpeed: this.moveSpeed || 0, grounded: this.grounded, lookDX: this.look.dx, lookDY: this.look.dy, ads: this.ads, sprint: this.sprinting,
      reloading: this.reloading > 0 ? this.reloading : 0, reloadDur: this.reloadDur, knifeSwing: this.knifeSwing, aspect: this.camera.aspect,
      crouch: this.crouch > 0.5, scope: this.scoped,
    });
    this.look.dx = this.look.dy = 0;
    g.audio.setListener(this.pos.x, this.pos.y, this.yaw, this.pos.x > -40 && this.pos.x < 40 && Math.abs(this.pos.y) < 25 && this.pos.z < 3);
  }

  aimDir(extraPitch = 0, extraYaw = 0) {
    const p = this.pitch + extraPitch, y = this.yaw + extraYaw;
    return { x: Math.cos(p) * Math.cos(y), y: Math.cos(p) * Math.sin(y), z: Math.sin(p) };
  }

  eye() { return { x: this.pos.x, y: this.pos.y, z: this.camZ + this.eyeSmooth - this.landDip }; }

  // ---------- Guns ----------
  tryFire() {
    const g = this.game, w = this.weapon, a = this.ammo;
    if (this.fireT > 0 || this.reloading > 0 || this.sprintBlock > 0) return;
    if (this.sprinting) { this.sprintBlock = 0.12; return; }
    if (a.mag <= 0) {
      if (!this.dryClicked) { g.audio.play('dry'); this.dryClicked = true; this.fireT = 0.25; }
      if (a.reserve > 0) this.startReload();
      return;
    }
    if (!w.auto && this.triggerHeld) return;
    this.triggerHeld = true;
    this.dryClicked = false;
    this.fireT = w.interval;
    a.mag--;
    const first = g.time - this.lastShot > w.interval * 2.5;
    this.lastShot = g.time;

    // Spread: tight first shot, wider when moving, jumping or hip firing; tighter crouched and aimed.
    let spread = w.spread;
    const moving = Math.min(1, (this.moveSpeed || 0) / PL.walk);
    spread *= 1 + moving * 1.6;
    if (!this.grounded) spread *= 3;
    if (this.crouch > 0.5) spread *= 0.7;
    if (this.ads) spread *= w.pellets > 1 ? 0.75 : 0.35;
    else if (w.scope) spread += 4;
    if (first && w.pellets === 1) spread *= 0.15;
    if (this.downed) spread *= 1.5;

    // Learnable spray pattern: each shot climbs by a fixed amount that you can pull against.
    const pat = PATTERNS[w.pattern];
    const step = pat[Math.min(this.shotIndex, pat.length - 1)];
    const kickScale = w.recoil * (this.ads ? 0.75 : 1) * (this.crouch > 0.5 ? 0.8 : 1);
    if (this.shotIndex > 0 || w.pattern === 'kick') {
      const dp = step[0] * kickScale * D2R, dy = step[1] * kickScale * D2R * (w.pattern === 'kick' ? (Math.random() - 0.5) * 2 : 1);
      this.pitch += dp; this.yaw += dy;
      this.recoil.p += dp; this.recoil.y += dy;
    }
    this.shotIndex++;
    // Camera punch: a fraction of the recoil that springs back (looks heavy, keeps the aim honest).
    this.punch.vp += 18 * w.recoil * (this.ads ? 0.6 : 1);
    this.punch.vy += (Math.random() - 0.5) * 8 * w.recoil;
    this.vm.fire(w.recoil);
    g.shake(Math.min(0.12, 0.03 + w.recoil * 0.035));
    g.audio.play('shot', { kind: w.sound, pitch: w.pitch });
    if (w.pellets > 1) setTimeout(() => g.audio.play('pump'), w.interval * 450);
    g.noise(this.pos, 30);

    const eye = this.eye();
    const muzzle = this.vm.muzzleWorld(this.camera);
    g.fx.muzzleLight(muzzle, 0xffaa55);
    let result = { hit: false, head: false, kill: false, armor: false };
    for (let i = 0; i < w.pellets; i++) {
      const r = Math.sqrt(Math.random()) * spread * D2R, a2 = Math.random() * Math.PI * 2;
      const d = this.aimDir(Math.sin(a2) * r, Math.cos(a2) * r);
      this.bullet(eye, d, w, muzzle, result, w.pellets > 1, i === 0 || i % 3 === 0);
    }
    if (result.hit) g.hud.hitmarker(result.kill ? 'kill' : result.head ? 'head' : result.armor ? 'armor' : 'hit');
    if (result.armor) g.audio.play('armor');
    else if (result.kill) g.audio.play('kill', { head: result.head });
    else if (result.head) g.audio.play('headshot');
    else if (result.hit) g.audio.play('hit');
    // Low-ammo warning ticks
    const left = this.ammo.mag;
    if (left > 0 && left <= Math.max(3, Math.ceil(w.mag * 0.2))) g.audio.play('lowammo', { left });
    if (left === 0) g.hud.flash(this.ammo.reserve > 0 ? 'RELOADING' : 'OUT OF AMMO. PRESS 2 OR 3', 1.2);
  }

  bullet(o, d, w, muzzle, result, pellet, tracer) {
    const g = this.game;
    const wallT = g.level.raycast(o, d, w.range);
    const hits = [];
    for (const z of g.horde.list) {
      if (z.dead) continue;
      const h = z.rayHit(o, d, wallT);
      if (h) hits.push([h, z]);
    }
    hits.sort((a, b) => a[0].t - b[0].t);
    let pen = w.pen, dmg = w.damage, endT = wallT, hitWall = wallT < w.range;
    for (const [h, z] of hits) {
      if (pen <= 0) break;
      const p = { x: o.x + d.x * h.t, y: o.y + d.y * h.t, z: o.z + d.z * h.t };
      const armored = z.type === 'boss' && z.armor > 0;
      const wasHealth = z.health;
      z.hurt(dmg, { head: h.head, from: this.pos, pellet });
      result.hit = true;
      if (h.head) result.head = true;
      if (armored) result.armor = true;
      if (z.dead && wasHealth > 0) { result.kill = true; this.onKill(z, h.head); }
      const bp = V(p.x, p.y, p.z);
      if (!armored) g.fx.blood(bp, new THREE.Vector3(d.x, d.z, -d.y), h.head ? 1.6 : 1, z.pos.z);
      else g.fx.impact(bp, true);
      g.audio.play('impact', { pos: p, flesh: !armored });
      // Shoving them a bit sells the hit.
      if (z.type !== 'boss' && z.type !== 'brute' && !z.dead) { z.vel.x += d.x * 0.6; z.vel.y += d.y * 0.6; }
      pen--; dmg *= 0.7; endT = h.t; hitWall = false;
    }
    if (pen > 0) { endT = wallT; hitWall = wallT < w.range; }
    const end = { x: o.x + d.x * endT, y: o.y + d.y * endT, z: o.z + d.z * endT };
    if (hitWall) { g.fx.impact(V(end.x, end.y, end.z)); g.audio.play('impact', { pos: end, flesh: false }); }
    if (tracer) g.fx.tracer(muzzle, V(end.x, end.y, end.z));
  }

  onKill(z, head) {
    const g = this.game;
    this.ult = Math.min(1, this.ult + 0.04);
    g.hud.kill(z.type, this.slot === 'knife' ? 'KNIFE' : this.weapon.name, head);
    if (z.type === 'brute' || z.type === 'boss' || z.type === 'grabber') { g.hitStop(0.06); g.shake(0.2); }
  }

  startReload() {
    const a = this.ammo, w = this.weapon;
    if (!a || this.reloading > 0 || a.mag >= w.mag || a.reserve <= 0) return;
    this.reloadDur = w.reload * (this.carrying ? 2 : 1);
    this.reloading = this.reloadDur;
    this.shotIndex = 0;
    this.game.audio.play('reload', { dur: this.reloadDur });
  }

  finishReload() {
    const a = this.ammo, w = this.weapon;
    if (!a) return;
    const take = Math.min(w.mag - a.mag, a.reserve);
    a.mag += take; a.reserve -= take;
    this.reloading = 0;
  }

  stab() {
    if (this.knifeT > 0) return;
    const g = this.game;
    this.knifeT = KNIFE.cooldown;
    this.knifeSwing = 1;
    g.audio.play('knife');
    const best = this.nearestInFront(KNIFE.range + 0.3, 0.8);
    if (best) {
      const z = best.z;
      const back = z.isBehind(this.pos);
      const wasHealth = z.health;
      if (z.pinning) z.releasePin(this);
      z.hurt(KNIFE.damage * (back ? 2 : 1), { from: this.pos, kind: 'knife' });
      g.fx.blood(V(z.pos.x, z.pos.y, z.pos.z + 1.2 * z.scale), new THREE.Vector3(Math.cos(this.yaw), 0.2, -Math.sin(this.yaw)), 1.5, z.pos.z);
      g.audio.play('stab');
      g.hud.hitmarker(z.dead ? 'kill' : 'hit');
      this.punch.vy += 6;
      g.hitStop(0.03);
      if (z.dead && wasHealth > 0) this.onKill(z, false);
    }
  }

  nearestInFront(range, cone) {
    let best = null;
    for (const z of this.game.horde.list) {
      if (z.dead) continue;
      const dx = z.pos.x - this.pos.x, dy = z.pos.y - this.pos.y;
      const d = Math.hypot(dx, dy) - z.radius;
      if (d > range || Math.abs(z.pos.z - this.pos.z) > 1.6) continue;
      let a = Math.atan2(dy, dx) - this.yaw;
      while (a > Math.PI) a -= Math.PI * 2;
      while (a < -Math.PI) a += Math.PI * 2;
      if (Math.abs(a) > cone && d > 0.4) continue;
      if (!best || d < best.d) best = { z, d };
    }
    return best;
  }

  // ---------- Shove, abilities, ultimates ----------
  shove() {
    const g = this.game;
    if (this.pinnedBy) { const z = this.pinnedBy; z.releasePin(this); z.stun = 1.5; z.vel.x = Math.cos(this.yaw) * 5; z.vel.y = Math.sin(this.yaw) * 5; g.audio.play('shove'); g.shake(0.15); return; }
    if (this.shoveCharges <= 0 || this.downed) return;
    this.shoveCharges--;
    g.audio.play('shove');
    this.vm.state.kick = 1;
    for (const z of g.horde.list) {
      if (z.dead || z.type === 'boss') continue;
      const dx = z.pos.x - this.pos.x, dy = z.pos.y - this.pos.y, d = Math.hypot(dx, dy);
      if (d > PL.shoveRange + z.radius || Math.abs(z.pos.z - this.pos.z) > 1.5) continue;
      let a = Math.atan2(dy, dx) - this.yaw;
      while (a > Math.PI) a -= Math.PI * 2;
      while (a < -Math.PI) a += Math.PI * 2;
      if (Math.abs(a) > 1.0) continue;
      if (z.health < z.maxHealth * 0.2) {
        // Finisher: kill, a bullet back, cooldowns shorter.
        z.hurt(z.health + 1, { from: this.pos, kind: 'knife' });
        this.onKill(z, false);
        if (this.ammo) this.ammo.mag = Math.min(this.weapon.mag, this.ammo.mag + 1);
        this.abilityCd = Math.max(0, this.abilityCd - 1);
        this.cureCd = Math.max(0, this.cureCd - 1);
        g.hud.flash('FINISHER', 0.8);
        g.fx.blood(V(z.pos.x, z.pos.y, z.pos.z + 1.2), new THREE.Vector3(dx / d, 0.3, -dy / d), 2, z.pos.z);
      } else {
        z.stun = Math.max(z.stun, z.type === 'brute' ? 0.4 : 0.9);
        const k = z.type === 'brute' ? 2 : 5;
        z.vel.x = dx / d * k; z.vel.y = dy / d * k;
      }
    }
  }

  ability() {
    const g = this.game;
    if (this.downed) return;
    if (this.hero.id === 'cinder' && this.sticky && this.sticky.stuck) { this.detonate(); return; }
    if (this.abilityCd > 0) return;
    g.audio.play('ability');
    switch (this.hero.id) {
      case 'cinder': {
        const d = this.aimDir(0.12);
        const e = this.eye();
        const m = new THREE.Mesh(new THREE.SphereGeometry(0.1, 10, 8), new THREE.MeshBasicMaterial({ color: 0xff7a2e }));
        g.scene.add(m);
        this.sticky = { p: { x: e.x, y: e.y, z: e.z - 0.2 }, v: { x: d.x * 18, y: d.y * 18, z: d.z * 18 + 2 }, m, t: 0, stuck: false, on: null, beep: 0 };
        this.abilityCd = 999; // starts after it blows
        break;
      }
      case 'sol': {
        this.heal += PL.maxHealth * 0.3;
        this.solAura = 6;
        g.fx.wave(this.pos.x, this.pos.y, this.pos.z, 6, 0x3ddb85);
        this.abilityCd = this.hero.cooldown;
        break;
      }
      case 'anvil': {
        const cx = this.pos.x + Math.cos(this.yaw) * 2.5, cy = this.pos.y + Math.sin(this.yaw) * 2.5;
        const m = new THREE.Mesh(new THREE.BoxGeometry(4, 2.2, 0.15), new THREE.MeshBasicMaterial({ color: 0x8fc8ff, transparent: true, opacity: 0.35, side: THREE.DoubleSide, blending: THREE.AdditiveBlending, depthWrite: false }));
        m.position.copy(V(cx, cy, this.pos.z + 1.1));
        m.rotation.y = this.yaw - Math.PI / 2;
        g.scene.add(m);
        // Solid for zombies (as a short row of boxes)
        const solids = [];
        for (let i = -2; i <= 2; i++) {
          const px = cx - Math.sin(this.yaw) * i * 0.85, py = cy + Math.cos(this.yaw) * i * 0.85;
          solids.push({ x0: px - 0.45, x1: px + 0.45, y0: py - 0.45, y1: py + 0.45, z0: this.pos.z, z1: this.pos.z + 2.2, shoot: false });
        }
        g.level.dynamic.push(...solids);
        this.removeShield();
        this.shield = { m, solids, t: 6 };
        this.abilityCd = this.hero.cooldown;
        break;
      }
      case 'kite': {
        let n = 0;
        for (const z of g.horde.list) if (!z.dead && Math.hypot(z.pos.x - this.pos.x, z.pos.y - this.pos.y) < 30) { z.marked = 6; n++; }
        g.fx.wave(this.pos.x, this.pos.y, this.pos.z, 30, 0x59a8ff);
        g.hud.flash(`${n} MARKED`, 1.2);
        this.abilityCd = this.hero.cooldown;
        break;
      }
    }
  }

  updateSticky(dt) {
    const g = this.game, s = this.sticky;
    s.t += dt;
    if (!s.stuck) {
      s.v.z -= 9.8 * dt;
      const sp = Math.hypot(s.v.x, s.v.y, s.v.z);
      const d = { x: s.v.x / sp, y: s.v.y / sp, z: s.v.z / sp };
      const stepLen = sp * dt;
      const wall = g.level.raycast(s.p, d, stepLen);
      let hitZ = null;
      for (const z of g.horde.list) { if (z.dead) continue; const h = z.rayHit(s.p, d, stepLen + 0.2); if (h) { hitZ = z; break; } }
      if (hitZ) { s.stuck = true; s.on = hitZ; s.off = { x: s.p.x - hitZ.pos.x, y: s.p.y - hitZ.pos.y, z: s.p.z - hitZ.pos.z }; }
      else if (wall < stepLen) { s.p.x += d.x * wall; s.p.y += d.y * wall; s.p.z += d.z * wall; s.stuck = true; }
      else { s.p.x += s.v.x * dt; s.p.y += s.v.y * dt; s.p.z += s.v.z * dt; if (s.p.z < 0) { s.p.z = 0.05; s.stuck = true; } }
      if (s.stuck) g.hud.flash('PRESS Q TO BLOW IT', 1.5);
    } else if (s.on) {
      if (s.on.dead && s.t > 0) { /* stays where it fell */ s.on = null; }
      else { s.p.x = s.on.pos.x + s.off.x; s.p.y = s.on.pos.y + s.off.y; s.p.z = s.on.pos.z + s.off.z; }
    }
    s.beep -= dt;
    if (s.stuck && s.beep <= 0) { s.beep = 0.5; g.audio.play('beep', { pos: s.p }); }
    s.m.position.copy(V(s.p.x, s.p.y, s.p.z));
    s.m.material.color.setHex(Math.sin(s.t * 20) > 0 ? 0xff3311 : 0xffaa55);
    if (s.t > 8) this.detonate();
  }

  detonate() {
    const s = this.sticky;
    if (!s) return;
    this.game.explode(s.p, 4.5, 160);
    this.game.scene.remove(s.m);
    this.sticky = null;
    this.abilityCd = this.hero.cooldown;
  }

  removeShield() {
    if (!this.shield) return;
    const L = this.game.level;
    L.dynamic = L.dynamic.filter((d) => !this.shield.solids.includes(d));
    this.game.scene.remove(this.shield.m);
    this.shield = null;
  }

  ultimate() {
    const g = this.game;
    if (this.ult < 1 || this.downed) { if (this.ult < 1) g.hud.flash(`ULTIMATE ${Math.floor(this.ult * 100)}%`, 0.8); return; }
    this.ult = 0;
    g.audio.play('ult');
    g.shake(0.2);
    switch (this.hero.id) {
      case 'cinder': {
        const e = this.eye(), d = this.aimDir();
        const t = Math.min(60, g.level.raycast(e, d, 60));
        const p = { x: e.x + d.x * t, y: e.y + d.y * t, z: 0 };
        p.z = g.level.floorAt(p.x, p.y, e.z + d.z * t + 0.3, 0.2);
        g.fx.ring(p.x, p.y, p.z, 7, 0xff5522, 1.0);
        this.strike = { p, t: 1.0 };
        g.hud.flash('AIRSTRIKE INBOUND', 1.2);
        break;
      }
      case 'sol': {
        this.health = PL.maxHealth;
        this.revives += 1;
        this.invuln = 3;
        g.fx.wave(this.pos.x, this.pos.y, this.pos.z, 10, 0x3ddb85);
        g.hud.flash('LAST LIGHT: FULL HEALTH AND A SECOND WIND', 2);
        break;
      }
      case 'anvil': {
        for (const z of g.horde.list) {
          if (z.dead) continue;
          const dx = z.pos.x - this.pos.x, dy = z.pos.y - this.pos.y, d = Math.hypot(dx, dy);
          if (d > 10) continue;
          z.stun = z.type === 'boss' ? 1 : 4;
          if (z.type !== 'boss') { z.vel.x = dx / (d || 1) * 10; z.vel.y = dy / (d || 1) * 10; z.vz = 4; z.pos.z += 0.1; }
        }
        g.fx.wave(this.pos.x, this.pos.y, this.pos.z, 10, 0xe6edf5);
        g.shake(0.6);
        g.audio.play('slam', { pos: null });
        break;
      }
      case 'kite': {
        for (const z of g.horde.list) if (!z.dead && Math.hypot(z.pos.x - this.pos.x, z.pos.y - this.pos.y) < 60) z.marked = 10;
        this.ammo && (this.ammo.mag = this.weapon.mag);
        g.fx.wave(this.pos.x, this.pos.y, this.pos.z, 60, 0x59a8ff);
        g.hud.flash('DEADEYE: EVERYTHING MARKED', 1.5);
        break;
      }
    }
  }

  landStrike() {
    const p = this.strike.p;
    this.strike = null;
    this.game.explode(p, 7, 400, 1.6);
  }

  curePulse() {
    const g = this.game;
    if (!this.carrying || this.cureCd > 0 || this.downed) return;
    this.cureCd = PL.curePulseCooldown;
    g.fx.wave(this.pos.x, this.pos.y, this.pos.z, PL.curePulseRadius, 0x66ffcc);
    g.audio.play('ability');
    for (const z of g.horde.list) if (!z.dead && Math.hypot(z.pos.x - this.pos.x, z.pos.y - this.pos.y) < PL.curePulseRadius) z.stun = Math.max(z.stun, z.type === 'boss' ? 1 : 3);
  }
}

const STEP_DOWN = 0.5;
