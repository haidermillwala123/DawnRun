// First-person gun models drawn in their own pass so they never clip into walls.
// Bob, sway and inertia give the weapon some weight; recoil kicks it back and up.
import * as THREE from 'three';
import { envMap, modelParts, AXIS_GUN } from './assets.js';
import { WEAPONS } from './data.js';
import { radialTexture } from './textures.js';

const metal = new THREE.MeshStandardMaterial({ color: 0x3a4047, roughness: 0.38, metalness: 0.85 });
const dark = new THREE.MeshStandardMaterial({ color: 0x24282d, roughness: 0.55, metalness: 0.6 });
const grip = new THREE.MeshStandardMaterial({ color: 0x3b352e, roughness: 0.85, metalness: 0 });
const wood = new THREE.MeshStandardMaterial({ color: 0x5a3a22, roughness: 0.6, metalness: 0 });
const steel = new THREE.MeshStandardMaterial({ color: 0x8b9298, roughness: 0.25, metalness: 1 });
const skin = new THREE.MeshStandardMaterial({ color: 0x8a6a55, roughness: 0.6, metalness: 0 });
const glove = new THREE.MeshStandardMaterial({ color: 0x1e2126, roughness: 0.8, metalness: 0 });

function part(parent, mat, w, h, d, x, y, z) {
  const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat);
  m.position.set(x, y, z);
  parent.add(m);
  return m;
}
function barrel(parent, mat, r, len, x, y, z) {
  const g = new THREE.CylinderGeometry(r, r, len, 10);
  g.rotateX(Math.PI / 2);
  const m = new THREE.Mesh(g, mat);
  m.position.set(x, y, z - len / 2);
  parent.add(m);
  return m;
}

// The Unreal project's gun meshes (SM_Gun_*), by weapon slot, and their separate magazines.
const GUN_MODEL = ['SM_Gun_Rifle', 'SM_Gun_SMG', 'SM_Gun_Shotgun', 'SM_Gun_Marksman', 'SM_Gun_LMG', 'SM_Gun_Magnum', 'SM_Gun_AutoShotgun', 'SM_Gun_Sniper', 'SM_Gun_Pistol'];
const MAG_MODEL = ['SM_Mag_Rifle', 'SM_Mag_SMG', null, null, 'SM_Mag_LMG', null, 'SM_Mag_AutoShotgun', null, 'SM_Mag_SMG'];
const gunMetal = new THREE.MeshStandardMaterial({ color: 0x2a2e33, roughness: 0.42, metalness: 0.9 });
const polymer = new THREE.MeshStandardMaterial({ color: 0x2b2b28, roughness: 0.75, metalness: 0.05 });
const magMat = new THREE.MeshStandardMaterial({ color: 0x1b1d20, roughness: 0.5, metalness: 0.7 });

function modelGun(i, accent) {
  const parts = modelParts(GUN_MODEL[i], AXIS_GUN);
  if (!parts) return null;
  const g = new THREE.Group();
  const slotMat = [gunMetal, polymer, wood, accent];
  const box = new THREE.Box3();
  for (const p of parts) { g.add(new THREE.Mesh(p.geometry, slotMat[p.index] || gunMetal)); p.geometry.computeBoundingBox(); box.union(p.geometry.boundingBox); }
  // Muzzle: the front face of the barrel, at the height of the geometry near the front.
  let ySum = 0, n = 0;
  for (const p of parts) { const a = p.geometry.attributes.position; for (let k = 0; k < a.count; k++) if (a.getZ(k) < box.min.z + 0.03) { ySum += a.getY(k); n++; } }
  const muzzle = new THREE.Vector3(0, n ? ySum / n : 0.05, box.min.z - 0.01);
  let magMesh = null;
  const mp = MAG_MODEL[i] && modelParts(MAG_MODEL[i], AXIS_GUN);
  if (mp) {
    magMesh = new THREE.Group();
    for (const p of mp) magMesh.add(new THREE.Mesh(p.geometry, p.index === 0 ? magMat : polymer));
    // Magazine well, as in DawnRunVisuals.cpp (MagHome), in this gun's axes.
    if (i === 4) magMesh.position.set(0, 0, -0.08); else magMesh.position.set(0, 0.03, -0.11);
    g.add(magMesh);
  }
  part(g, glove, 0.07, 0.07, 0.09, 0.0, -0.06, 0.0);
  const support = part(g, glove, 0.075, 0.06, 0.1, -0.01, -0.02, muzzle.z * 0.5);
  part(g, skin, 0.06, 0.06, 0.3, 0.04, -0.1, 0.18).rotation.y = -0.2;
  part(g, skin, 0.06, 0.06, 0.32, -0.06, -0.06, muzzle.z * 0.5 + 0.2).rotation.y = 0.5;
  g.userData = { muzzle, mag: magMesh, magHome: magMesh ? magMesh.position.clone() : null, support };
  return g;
}

// Gun points down -z; the origin is roughly the grip.
function buildGun(i) {
  const W = WEAPONS[i];
  const accent = new THREE.MeshStandardMaterial({ color: W.color, emissive: W.color, emissiveIntensity: 0.35, roughness: 0.4, metalness: 0.3 });
  const fromModel = modelGun(i, accent);
  if (fromModel) return fromModel;
  const g = new THREE.Group();
  let muzzle = -0.6, magMesh;
  switch (i) {
    case 0: case 4: { // assault rifle / LMG
      part(g, metal, 0.07, 0.09, 0.5, 0, 0.04, -0.2);
      part(g, dark, 0.075, 0.07, 0.25, 0, 0.02, -0.52);
      barrel(g, dark, 0.016, 0.22, 0, 0.04, -0.64); muzzle = -0.86;
      part(g, grip, 0.05, 0.13, 0.06, 0, -0.07, -0.02).rotation.x = -0.25;
      magMesh = part(g, dark, 0.05, i === 4 ? 0.12 : 0.16, i === 4 ? 0.14 : 0.07, 0, -0.07, -0.2);
      if (i === 0) magMesh.rotation.x = 0.2;
      part(g, metal, 0.06, 0.08, 0.24, 0, 0.0, 0.14);
      part(g, dark, 0.02, 0.04, 0.12, 0, 0.11, -0.12);
      part(g, accent, 0.072, 0.012, 0.3, 0, 0.088, -0.25);
      if (i === 4) { part(g, metal, 0.02, 0.1, 0.02, 0.03, -0.04, -0.6); part(g, metal, 0.02, 0.1, 0.02, -0.03, -0.04, -0.6); }
      break;
    }
    case 1: case 8: { // SMG / machine pistol
      const s = i === 8 ? 0.75 : 1;
      part(g, metal, 0.065 * s, 0.09 * s, 0.34 * s, 0, 0.03, -0.15 * s);
      barrel(g, dark, 0.014, 0.1 * s, 0, 0.04, -0.32 * s); muzzle = -0.42 * s;
      part(g, grip, 0.05, 0.13, 0.06, 0, -0.07, -0.02).rotation.x = -0.2;
      magMesh = part(g, dark, 0.04, 0.2 * s, 0.05, 0, -0.1, -0.14 * s);
      if (i === 1) part(g, metal, 0.04, 0.05, 0.18, 0, 0.0, 0.1);
      part(g, accent, 0.067 * s, 0.012, 0.2 * s, 0, 0.078, -0.15 * s);
      break;
    }
    case 2: case 6: { // shotgun / auto shotgun
      part(g, metal, 0.075, 0.09, 0.4, 0, 0.04, -0.15);
      barrel(g, dark, 0.022, 0.5, 0, 0.06, -0.33); muzzle = -0.83;
      barrel(g, metal, 0.018, 0.38, 0, 0.015, -0.35);
      const pump = part(g, i === 2 ? wood : grip, 0.07, 0.06, 0.16, 0, 0.015, -0.5); g.userData.pump = pump;
      part(g, i === 2 ? wood : grip, 0.06, 0.1, 0.28, 0, -0.01, 0.17);
      part(g, grip, 0.05, 0.12, 0.06, 0, -0.07, 0.0).rotation.x = -0.3;
      if (i === 6) magMesh = barrel(g, dark, 0.06, 0.08, 0, -0.07, -0.18);
      part(g, accent, 0.077, 0.012, 0.25, 0, 0.088, -0.15);
      break;
    }
    case 3: case 7: { // marksman / sniper
      const L = i === 7 ? 1.25 : 1;
      part(g, metal, 0.065, 0.09, 0.5, 0, 0.03, -0.18);
      barrel(g, dark, 0.016, 0.4 * L, 0, 0.05, -0.43); muzzle = -0.43 - 0.4 * L;
      barrel(g, dark, 0.03, 0.26, 0, 0.13, -0.08);
      part(g, steel, 0.02, 0.04, 0.04, 0, 0.09, -0.1);
      part(g, i === 7 ? wood : metal, 0.055, 0.11, 0.26, 0, -0.01, 0.17);
      part(g, grip, 0.05, 0.12, 0.06, 0, -0.07, -0.02).rotation.x = -0.25;
      magMesh = part(g, dark, 0.045, 0.1, 0.08, 0, -0.06, -0.18);
      part(g, accent, 0.067, 0.012, 0.28, 0, 0.078, -0.25);
      break;
    }
    case 5: { // magnum
      part(g, steel, 0.045, 0.06, 0.18, 0, 0.05, -0.1);
      barrel(g, steel, 0.018, 0.18, 0, 0.065, -0.18); muzzle = -0.37;
      magMesh = barrel(g, metal, 0.035, 0.07, 0, 0.04, -0.02);
      part(g, wood, 0.045, 0.13, 0.06, 0, -0.06, 0.04).rotation.x = -0.35;
      part(g, accent, 0.047, 0.01, 0.12, 0, 0.084, -0.1);
      break;
    }
  }
  // Hands
  part(g, glove, 0.07, 0.07, 0.09, 0.0, -0.06, 0.0);
  const support = part(g, glove, 0.075, 0.06, 0.1, -0.01, -0.02, muzzle * 0.55);
  part(g, skin, 0.06, 0.06, 0.3, 0.04, -0.1, 0.18).rotation.y = -0.2;
  part(g, skin, 0.06, 0.06, 0.32, -0.06, -0.06, muzzle * 0.55 + 0.2).rotation.y = 0.5;
  g.userData = { ...g.userData, muzzle: new THREE.Vector3(0, 0.05, muzzle), mag: magMesh, magHome: magMesh ? magMesh.position.clone() : null, support };
  return g;
}

function buildKnife() {
  const g = new THREE.Group();
  const blade = new THREE.Mesh(new THREE.BoxGeometry(0.012, 0.045, 0.26), steel);
  blade.position.set(0, 0.0, -0.17);
  g.add(blade);
  part(g, grip, 0.03, 0.04, 0.12, 0, 0, 0.0);
  part(g, metal, 0.06, 0.012, 0.02, 0, 0, -0.06);
  part(g, glove, 0.07, 0.08, 0.1, 0, -0.01, 0.03);
  part(g, skin, 0.06, 0.06, 0.3, 0.03, -0.04, 0.2);
  g.userData = { muzzle: new THREE.Vector3(0, 0, -0.3) };
  return g;
}

export class ViewModel {
  constructor(renderer) {
    this.scene = new THREE.Scene();
    if (renderer) { this.scene.environment = envMap(renderer); this.scene.environmentIntensity = 0.55; }
    this.camera = new THREE.PerspectiveCamera(58, 1, 0.01, 10);
    this.scene.add(new THREE.HemisphereLight(0x8fa3c4, 0x2a2420, 1.0));
    const key = new THREE.DirectionalLight(0xffe6c8, 1.4);
    key.position.set(0.5, 1, 0.6);
    this.scene.add(key);
    this.muzzleLight = new THREE.PointLight(0xffb060, 0, 3, 2);
    this.scene.add(this.muzzleLight);
    this.root = new THREE.Group();
    this.scene.add(this.root);
    this.guns = WEAPONS.map((_, i) => buildGun(i));
    this.knife = buildKnife();
    for (const g of this.guns.concat([this.knife])) { g.visible = false; this.root.add(g); }
    const flashTex = radialTexture('rgba(255,240,200,1)', 'rgba(255,140,40,0)');
    this.flash = new THREE.Sprite(new THREE.SpriteMaterial({ map: flashTex, blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }));
    this.flash.visible = false;
    this.flashStar = new THREE.Mesh(new THREE.PlaneGeometry(0.3, 0.3), new THREE.MeshBasicMaterial({ map: flashTex, blending: THREE.AdditiveBlending, depthWrite: false, transparent: true, side: THREE.DoubleSide }));
    this.current = null;
    this.state = { bobT: 0, swayX: 0, swayY: 0, kick: 0, kickRot: 0, ads: 0, sprint: 0, reload: 0, reloadDur: 1, swap: 0, knife: 0, flashT: 0, land: 0, pump: 0, inspect: 0 };
  }

  show(slot) {
    for (const g of this.guns) g.visible = false;
    this.knife.visible = false;
    this.current = slot === 'knife' ? this.knife : this.guns[slot];
    this.current.visible = true;
    if (this.flash.parent) this.flash.parent.remove(this.flash);
    if (this.flashStar.parent) this.flashStar.parent.remove(this.flashStar);
    this.current.add(this.flash);
    this.current.add(this.flashStar);
    const m = this.current.userData.muzzle;
    this.flash.position.copy(m);
    this.flashStar.position.copy(m);
    this.state.swap = 1;
  }

  fire(recoil) {
    const s = this.state;
    s.kick = Math.min(1.5, s.kick + 0.35 + recoil * 0.25);
    s.kickRot = Math.min(1.5, s.kickRot + 0.3 + recoil * 0.3);
    s.flashT = 0.045;
    this.flash.scale.setScalar(0.22 + Math.random() * 0.12);
    this.flashStar.rotation.z = Math.random() * Math.PI;
    this.flashStar.scale.setScalar(0.7 + Math.random() * 0.5);
    this.muzzleLight.intensity = 6;
    if (this.current?.userData.pump) s.pump = 0.5;
  }

  update(dt, { moveSpeed, grounded, lookDX, lookDY, ads, sprint, reloading, reloadDur, knifeSwing, aspect, crouch, scope }) {
    const s = this.state;
    this.camera.aspect = aspect;
    this.camera.updateProjectionMatrix();
    s.bobT += dt * (sprint ? 13 : 9) * Math.min(1, moveSpeed / 5);
    s.ads += ((ads ? 1 : 0) - s.ads) * Math.min(1, dt * 14);
    s.sprint += ((sprint ? 1 : 0) - s.sprint) * Math.min(1, dt * 10);
    s.swayX += (-lookDX * 0.0009 - s.swayX) * Math.min(1, dt * 10);
    s.swayY += (lookDY * 0.0009 - s.swayY) * Math.min(1, dt * 10);
    s.kick += -s.kick * Math.min(1, dt * 16);
    s.kickRot += -s.kickRot * Math.min(1, dt * 11);
    s.swap = Math.max(0, s.swap - dt * 4);
    s.land = Math.max(0, s.land - dt * 4);
    s.pump = Math.max(0, s.pump - dt);
    s.flashT -= dt;
    this.flash.visible = this.flashStar.visible = s.flashT > 0;
    this.muzzleLight.intensity = s.flashT > 0 ? 6 : 0;

    const g = this.current;
    if (!g) return;
    const adsK = 1 - s.ads;
    const bob = moveSpeed > 0.5 && grounded ? 1 : 0;
    const bx = Math.sin(s.bobT) * 0.012 * bob * (adsK * 0.9 + 0.1) * (1 + s.sprint);
    const by = -Math.abs(Math.cos(s.bobT)) * 0.012 * bob * (adsK * 0.9 + 0.1) * (1 + s.sprint);
    const idle = Math.sin(performance.now() / 900) * 0.003;
    const hip = new THREE.Vector3(0.17, -0.16, -0.56), aim = new THREE.Vector3(0, -0.073, -0.42);
    const pos = hip.lerp(aim, s.ads);
    pos.x += bx + s.swayX * adsK + s.sprint * -0.05;
    pos.y += by + idle + s.swayY * adsK - s.swap * 0.25 - s.land * 0.04 - (crouch ? 0.01 : 0) + s.sprint * -0.03;
    pos.z += s.kick * 0.05 * (0.5 + 0.5 * adsK);
    g.position.copy(pos);
    g.rotation.set(s.kickRot * 0.07 + s.sprint * -0.45 + s.swap * -0.6 + s.swayY * 3 * adsK, s.swayX * 3 * adsK + s.sprint * 0.7, s.sprint * 0.35 + bx * 2);
    // Reload: tilt the gun and drop the magazine out and back.
    const u = g.userData;
    if (reloading) {
      const k = 1 - reloading / reloadDur;
      const tilt = Math.sin(Math.min(1, k * 1.2) * Math.PI);
      g.rotation.z += tilt * 0.5;
      g.rotation.x += tilt * 0.25;
      g.position.y -= tilt * 0.04;
      if (u.mag) { const drop = k < 0.5 ? Math.min(1, k * 4) : Math.max(0, (0.85 - k) * 4); u.mag.position.y = u.magHome.y - drop * 0.25; u.mag.visible = drop < 0.95; }
    } else if (u.mag) { u.mag.position.copy(u.magHome); u.mag.visible = true; }
    if (u.pump) u.pump.position.z = -0.5 + Math.sin(Math.min(1, s.pump * 2) * Math.PI) * 0.08 * (s.pump > 0 ? 1 : 0);
    if (g === this.knife) {
      const k = knifeSwing;
      g.rotation.y += Math.sin(k * Math.PI) * 1.4;
      g.rotation.z += -Math.sin(k * Math.PI) * 0.6;
      g.position.x -= Math.sin(k * Math.PI) * 0.2;
      g.position.z -= Math.sin(k * Math.PI) * 0.12;
    }
    g.visible = !scope;
    const mw = new THREE.Vector3();
    this.flash.getWorldPosition(mw);
    this.muzzleLight.position.copy(mw);
  }

  muzzleWorld(camera) {
    // Muzzle position in the main scene, for tracers: offset from the main camera like the gun is from its camera.
    const m = new THREE.Vector3();
    if (!this.current) return camera.position.clone();
    this.flash.getWorldPosition(m);
    m.applyMatrix4(this.camera.matrixWorldInverse);
    m.applyMatrix4(camera.matrixWorld);
    return m;
  }
}
