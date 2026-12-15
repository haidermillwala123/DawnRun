// Particles, tracers, blood, explosions and telegraph rings.
import * as THREE from 'three';
import { V } from './level.js';
import { radialTexture, bloodTexture } from './textures.js';

const MAX = 1500;

export class Fx {
  constructor(scene) {
    this.scene = scene;
    // One points cloud for every particle, with per-particle size, colour and fade.
    const g = new THREE.BufferGeometry();
    this.pos = new Float32Array(MAX * 3);
    this.col = new Float32Array(MAX * 4);
    this.size = new Float32Array(MAX);
    g.setAttribute('position', new THREE.BufferAttribute(this.pos, 3).setUsage(THREE.DynamicDrawUsage));
    g.setAttribute('pcolor', new THREE.BufferAttribute(this.col, 4).setUsage(THREE.DynamicDrawUsage));
    g.setAttribute('size', new THREE.BufferAttribute(this.size, 1).setUsage(THREE.DynamicDrawUsage));
    this.geo = g;
    const mat = (blend) => new THREE.ShaderMaterial({
      transparent: true, depthWrite: false, blending: blend,
      uniforms: { map: { value: radialTexture() }, scale: { value: 600 } },
      vertexShader: `attribute float size; attribute vec4 pcolor; varying vec4 vC;
        uniform float scale;
        void main(){ vC = pcolor; vec4 mv = modelViewMatrix * vec4(position,1.0); gl_PointSize = size * scale / -mv.z; gl_Position = projectionMatrix * mv; }`,
      fragmentShader: `uniform sampler2D map; varying vec4 vC;
        void main(){ vec4 t = texture2D(map, gl_PointCoord); gl_FragColor = vec4(vC.rgb, vC.a * t.a); if (gl_FragColor.a < 0.01) discard; }`,
    });
    this.points = new THREE.Points(g, mat(THREE.NormalBlending));
    this.points.frustumCulled = false;
    this.points.renderOrder = 5;
    scene.add(this.points);
    // A second cloud for glowing particles (sparks, fire).
    const g2 = new THREE.BufferGeometry();
    this.pos2 = new Float32Array(MAX * 3); this.col2 = new Float32Array(MAX * 4); this.size2 = new Float32Array(MAX);
    g2.setAttribute('position', new THREE.BufferAttribute(this.pos2, 3).setUsage(THREE.DynamicDrawUsage));
    g2.setAttribute('pcolor', new THREE.BufferAttribute(this.col2, 4).setUsage(THREE.DynamicDrawUsage));
    g2.setAttribute('size', new THREE.BufferAttribute(this.size2, 1).setUsage(THREE.DynamicDrawUsage));
    this.geo2 = g2;
    this.glow = new THREE.Points(g2, mat(THREE.AdditiveBlending));
    this.glow.frustumCulled = false;
    this.glow.renderOrder = 6;
    scene.add(this.glow);
    this.parts = [];
    this.glows = [];

    this.tracers = [];
    this.tracerMat = new THREE.MeshBasicMaterial({ color: 0xffd9a0, transparent: true, blending: THREE.AdditiveBlending, depthWrite: false });
    this.tracerGeo = new THREE.BoxGeometry(0.025, 0.025, 1);
    this.tracerGeo.translate(0, 0, 0.5);

    this.decals = [];
    this.bloodMats = [1, 2, 3, 4].map((s) => new THREE.MeshBasicMaterial({ map: bloodTexture(s * 17), transparent: true, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -2 }));
    this.rings = [];
    this.flashes = [];
    this.flashLight = new THREE.PointLight(0xffaa55, 0, 30, 1.5);
    scene.add(this.flashLight);
  }

  // p is a THREE.Vector3 in world space; v is velocity.
  add(p, v, life, size, r, g, b, a = 1, grav = 9.8, drag = 1.5, glow = false) {
    const list = glow ? this.glows : this.parts;
    if (list.length >= MAX) list.shift();
    list.push({ p: p.clone(), v: v.clone(), life, t: 0, size, r, g, b, a, grav, drag, grow: 0 });
    return list[list.length - 1];
  }

  rnd(s) { return new THREE.Vector3((Math.random() - 0.5) * s, (Math.random() - 0.5) * s, (Math.random() - 0.5) * s); }

  blood(p, dir, amount = 1, floorZ = 0) {
    for (let i = 0; i < 10 * amount; i++) {
      const v = dir.clone().multiplyScalar(1.5 + Math.random() * 3).add(this.rnd(3)).add(new THREE.Vector3(0, 1.2, 0));
      this.add(p, v, 0.4 + Math.random() * 0.5, 0.06 + Math.random() * 0.08, 0.35 + Math.random() * 0.15, 0.01, 0.01, 0.95, 9.8, 0.8);
    }
    for (let i = 0; i < 3 * amount; i++) this.add(p, this.rnd(0.6), 0.5, 0.25 + Math.random() * 0.2, 0.3, 0.02, 0.02, 0.5, 0, 3).grow = 0.6;
    if (Math.random() < 0.5 * amount) this.decal(p.x + (Math.random() - 0.5) * 0.8, -p.z + (Math.random() - 0.5) * 0.8, floorZ, 0.4 + Math.random() * 0.6 * amount);
  }

  decal(x, y, z, size) {
    const m = new THREE.Mesh(new THREE.PlaneGeometry(size, size), this.bloodMats[(Math.random() * 4) | 0]);
    m.rotation.x = -Math.PI / 2;
    m.rotation.z = Math.random() * 6.28;
    m.position.copy(V(x, y, z + 0.02 + Math.random() * 0.01));
    m.renderOrder = 1;
    this.scene.add(m);
    this.decals.push(m);
    if (this.decals.length > 120) { const o = this.decals.shift(); this.scene.remove(o); o.geometry.dispose(); }
  }

  pool(x, y, z, size) { this.decal(x, y, z, size); }

  impact(p, metal = false) {
    for (let i = 0; i < 6; i++) this.add(p, this.rnd(4).add(new THREE.Vector3(0, 1.5, 0)), 0.15 + Math.random() * 0.2, 0.025, 1, 0.75, 0.4, 1, 9.8, 1, true);
    for (let i = 0; i < 3; i++) this.add(p, this.rnd(0.8).add(new THREE.Vector3(0, 0.4, 0)), 0.6 + Math.random() * 0.4, 0.12, 0.45, 0.43, 0.4, 0.35, -0.3, 2).grow = 0.8;
  }

  tracer(from, to) {
    const d = to.clone().sub(from);
    const len = d.length();
    if (len < 1) return;
    const m = new THREE.Mesh(this.tracerGeo, this.tracerMat.clone());
    m.position.copy(from);
    m.lookAt(to);
    m.scale.set(1, 1, Math.min(len, 6));
    m.userData = { from: from.clone(), dir: d.normalize(), len, t: 0 };
    this.scene.add(m);
    this.tracers.push(m);
  }

  explosion(p, radius = 4) {
    this.flashLight.position.copy(p);
    this.flashLight.intensity = 400;
    this.flashT = 0.25;
    for (let i = 0; i < 40; i++) this.add(p, this.rnd(radius * 3).add(new THREE.Vector3(0, radius, 0)), 0.3 + Math.random() * 0.4, 0.3 + Math.random() * 0.4, 1, 0.5 + Math.random() * 0.3, 0.15, 1, 2, 3, true).grow = 2;
    for (let i = 0; i < 30; i++) this.add(p, this.rnd(radius * 6).add(new THREE.Vector3(0, radius * 2, 0)), 0.5 + Math.random() * 0.6, 0.04, 1, 0.8, 0.4, 1, 9.8, 0.5, true);
    for (let i = 0; i < 18; i++) this.add(p.clone().add(this.rnd(radius * 0.6)), this.rnd(2).add(new THREE.Vector3(0, 1.5, 0)), 1.5 + Math.random(), 0.8 + Math.random() * 0.6, 0.12, 0.11, 0.1, 0.6, -0.4, 1.2).grow = 1.5;
  }

  muzzleLight(p, color = 0xffaa55) {
    this.flashLight.color.setHex(color);
    this.flashLight.position.copy(p);
    this.flashLight.intensity = Math.max(this.flashLight.intensity, 60);
    this.flashT = Math.max(this.flashT || 0, 0.05);
  }

  // Telegraph ring on the ground (airstrike target, boss slam).
  ring(x, y, z, radius, color, life) {
    const m = new THREE.Mesh(new THREE.RingGeometry(radius * 0.9, radius, 48), new THREE.MeshBasicMaterial({ color, transparent: true, opacity: 0.8, side: THREE.DoubleSide, depthWrite: false, blending: THREE.AdditiveBlending }));
    m.rotation.x = -Math.PI / 2;
    m.position.copy(V(x, y, z + 0.06));
    const fill = new THREE.Mesh(new THREE.CircleGeometry(radius, 48), new THREE.MeshBasicMaterial({ color, transparent: true, opacity: 0.12, depthWrite: false, blending: THREE.AdditiveBlending, side: THREE.DoubleSide }));
    fill.position.z = 0.005;
    m.add(fill);
    this.scene.add(m);
    this.rings.push({ m, t: 0, life, fill });
    return m;
  }

  // Expanding shockwave
  wave(x, y, z, radius, color) {
    const m = new THREE.Mesh(new THREE.RingGeometry(0.8, 1, 48), new THREE.MeshBasicMaterial({ color, transparent: true, opacity: 0.9, side: THREE.DoubleSide, depthWrite: false, blending: THREE.AdditiveBlending }));
    m.rotation.x = -Math.PI / 2;
    m.position.copy(V(x, y, z + 0.1));
    this.scene.add(m);
    this.rings.push({ m, t: 0, life: 0.5, wave: radius });
  }

  update(dt) {
    const step = (list, pos, col, size, geo) => {
      let n = 0;
      for (let i = list.length - 1; i >= 0; i--) {
        const q = list[i];
        q.t += dt;
        if (q.t >= q.life) { list.splice(i, 1); continue; }
      }
      for (const q of list) {
        q.v.y -= q.grav * dt;
        q.v.multiplyScalar(Math.max(0, 1 - q.drag * dt));
        q.p.addScaledVector(q.v, dt);
        if (q.p.y < 0.02 && q.grav > 0) { q.p.y = 0.02; q.v.y *= -0.2; q.v.x *= 0.5; q.v.z *= 0.5; }
        const f = 1 - q.t / q.life;
        pos[n * 3] = q.p.x; pos[n * 3 + 1] = q.p.y; pos[n * 3 + 2] = q.p.z;
        col[n * 4] = q.r; col[n * 4 + 1] = q.g; col[n * 4 + 2] = q.b; col[n * 4 + 3] = q.a * Math.min(1, f * 2);
        size[n] = q.size * (1 + q.grow * (q.t / q.life));
        n++;
      }
      geo.setDrawRange(0, n);
      geo.attributes.position.needsUpdate = true;
      geo.attributes.pcolor.needsUpdate = true;
      geo.attributes.size.needsUpdate = true;
    };
    step(this.parts, this.pos, this.col, this.size, this.geo);
    step(this.glows, this.pos2, this.col2, this.size2, this.geo2);

    for (let i = this.tracers.length - 1; i >= 0; i--) {
      const m = this.tracers[i], u = m.userData;
      u.t += dt;
      const travel = u.t * 400;
      if (travel > u.len || u.t > 0.15) { this.scene.remove(m); m.material.dispose(); this.tracers.splice(i, 1); continue; }
      m.position.copy(u.from).addScaledVector(u.dir, travel);
      m.scale.z = Math.min(6, u.len - travel);
      m.material.opacity = 1 - u.t / 0.15;
    }
    for (let i = this.rings.length - 1; i >= 0; i--) {
      const r = this.rings[i];
      r.t += dt;
      if (r.t >= r.life) { this.scene.remove(r.m); r.m.geometry.dispose(); r.m.material.dispose(); this.rings.splice(i, 1); continue; }
      if (r.wave) { const s = 1 + r.wave * (r.t / r.life); r.m.scale.set(s, s, s); r.m.material.opacity = 0.9 * (1 - r.t / r.life); }
      else { r.m.material.opacity = 0.5 + 0.4 * Math.sin(r.t * 18); if (r.fill) r.fill.material.opacity = 0.1 + 0.25 * (r.t / r.life); }
    }
    if (this.flashT > 0) { this.flashT -= dt; if (this.flashT <= 0) this.flashLight.intensity = 0; else this.flashLight.intensity *= 0.8; }
  }
}
