// Cutscenes. Two kinds share one player:
// - Stills: drop an image into src/assets/cutscenes/ named after a scene below (intro.jpg, m1.jpg, ...)
//   and it plays as a full-screen shot with a slow push in.
// - In-engine shots: when a scene has no image, the game's director can hand back a list of camera
//   shots, filmed live in the level with letterbox bars, titles, radio subtitles and fades.
// A scene with neither is skipped, so the game plays the same either way.
import * as THREE from 'three';

const files = import.meta.glob('./assets/cutscenes/*.{jpg,jpeg,png,webp,JPG,JPEG,PNG,WEBP}', { eager: true, query: '?url', import: 'default' });
const urls = {};
for (const [path, url] of Object.entries(files)) urls[path.split('/').pop().replace(/\.[^.]+$/, '').toLowerCase()] = url;

export const SCENES = {
  intro: ['MIDNIGHT', 'The bird goes down in the hospital yard.'],
  m1: ['MISSION 1', 'Hold the crash site.'],
  m2: ['MISSION 2', 'Dorsey turned. He has the keycard.'],
  saferoom: ['SAFE ROOM', 'Catch your breath. Reload.'],
  m3: ['MISSION 3', 'Lab B3. Keep them off the cure.'],
  m4: ['MISSION 4', 'Get the cure to the roof.'],
  boss: ['SUBJECT SEVEN', 'Break its armour. Hit the back.'],
  bosskill: ['SUBJECT SEVEN IS DOWN', 'Call the bird.'],
  liftoff: ['WHEELS UP', 'The sun is coming up behind you.'],
};

export const sceneUrl = (name) => urls[name] || null;

const ease = (u) => u * u * u * (u * (u * 6 - 15) + 10);
const m4 = new THREE.Matrix4();
const UP = new THREE.Vector3(0, 1, 0);
const ZAX = new THREE.Vector3(0, 0, 1);
const rq = new THREE.Quaternion();
const lookQuat = (pos, at, roll = 0, out = new THREE.Quaternion()) => {
  m4.lookAt(pos, at, UP);
  out.setFromRotationMatrix(m4);
  if (roll) out.multiply(rq.setFromAxisAngle(ZAX, roll));
  return out;
};
const val = (v) => (typeof v === 'function' ? v() : v);

export class Cutscenes {
  constructor() {
    this.queue = [];
    this.active = null;
    this.start = 0;
    this.director = null; // (name) => (() => shots[]) | null, set by the game
    this.onCue = null;    // (kind, shot) => void, for sound
    this.camera = new THREE.PerspectiveCamera(50, 16 / 9, 0.05, 1200);
    this.focus = 10;
    this.dof = 0;
    const el = this.el = document.createElement('div');
    el.id = 'cutscene';
    el.innerHTML = '<div class="img"></div><div class="bars"></div><div class="fade"></div><div class="cap"><b></b><span></span></div><div class="sub"><i>DR. VALE</i><span></span></div><div class="skip">CLICK OR SPACE TO SKIP</div>';
    document.body.appendChild(el);
    this.fade = el.querySelector('.fade');
    for (const u of Object.values(urls)) { const i = new Image(); i.src = u; }
  }

  // Queues a scene. Calls onDone when it ends, or straight away when there's nothing to show for it.
  play(name, onDone) {
    const url = sceneUrl(name);
    const engine = url ? null : this.director?.(name);
    if (!url && !engine) { onDone?.(); return false; }
    this.queue.push({ name, url, engine, onDone });
    if (!this.active) this.next();
    return true;
  }

  next() {
    const s = this.active = this.queue.shift() || null;
    document.body.classList.toggle('cine', !!s?.engine);
    if (!s) { this.hide(); return; }
    clearTimeout(this.hideT);
    this.start = performance.now();
    this.lastT = 0;
    this.shotIx = -1;
    if (s.engine) {
      s.shots = s.engine() || [];
      if (!s.shots.length) { this.finish(); return; }
      s.total = s.shots.reduce((a, b) => a + b.dur, 0);
      this.el.classList.add('on', 'engine');
      this.setCap('', '');
      this.setSub('');
      this.update();
      return;
    }
    this.el.classList.remove('engine');
    const [title, sub] = SCENES[s.name] || ['', ''];
    const img = this.el.querySelector('.img');
    img.style.backgroundImage = `url("${s.url}")`;
    img.classList.remove('zoom'); void img.offsetWidth; img.classList.add('zoom');
    this.setCap(title, sub);
    this.el.classList.add('on');
  }

  setCap(title, sub) {
    const cap = this.el.querySelector('.cap');
    cap.querySelector('b').textContent = title;
    cap.querySelector('span').textContent = sub;
    cap.classList.remove('in'); void cap.offsetWidth; if (title || sub) cap.classList.add('in');
  }

  setSub(text) {
    const el = this.el.querySelector('.sub');
    el.querySelector('span').textContent = text;
    el.classList.toggle('in', !!text);
  }

  get playing() { return !!this.active; }
  get engineActive() { return !!this.active?.engine; }

  // Runs on the wall clock, so a slow frame rate or a pause doesn't stretch a scene.
  get t() { return this.active ? (performance.now() - this.start) / 1000 : 0; }

  update() {
    const s = this.active;
    if (!s) return false;
    const t = this.t;
    const dt = Math.max(0, Math.min(0.1, t - this.lastT));
    this.lastT = t;
    if (!s.engine) {
      if (t > 4.5) this.finish();
      return !!this.active;
    }
    if (t >= s.total) { this.finish(); return !!this.active; }
    // Which shot, and how far through it.
    let i = 0, t0 = 0;
    while (i < s.shots.length - 1 && t >= t0 + s.shots[i].dur) t0 += s.shots[i++].dur;
    const shot = s.shots[i];
    const u = Math.min(1, (t - t0) / shot.dur);
    if (i !== this.shotIx) {
      this.shotIx = i;
      shot.enter?.();
      shot._q0 = lookQuat(val(shot.from), val(shot.look0 || shot.look), shot.roll0 || 0);
      if (shot.cap) this.setCap(shot.cap[0], shot.cap[1] || '');
      else if (shot.cap === null) this.setCap('', '');
      if (shot.line !== undefined) this.setSub(shot.line || '');
      this.onCue?.(i === 0 ? 'open' : 'cut', shot);
    }
    const k = shot.linear ? u : ease(u);
    const cam = this.camera;
    const p0 = val(shot.from);
    let q1, fov1;
    if (shot.toCam) {
      const c = val(shot.toCam);
      cam.position.lerpVectors(p0, c.position, k);
      q1 = c.quaternion; fov1 = c.fov;
    } else {
      const p1 = val(shot.to || shot.from);
      cam.position.lerpVectors(p0, p1, k);
      q1 = lookQuat(p1, val(shot.look1 || shot.look), shot.roll1 || 0);
      fov1 = shot.fov1 || shot.fov || 50;
    }
    // A shot that tracks a moving target re-aims every frame; the rest blend between two framings.
    if (shot.track) cam.quaternion.copy(lookQuat(cam.position, val(shot.look1 || shot.look), (shot.roll0 || 0) + ((shot.roll1 || 0) - (shot.roll0 || 0)) * k));
    else cam.quaternion.slerpQuaternions(shot._q0, q1, k);
    const fov0 = shot.fov0 || shot.fov || 50;
    cam.fov = fov0 + (fov1 - fov0) * k;
    cam.aspect = window.innerWidth / Math.max(1, window.innerHeight);
    cam.updateProjectionMatrix();
    this.focus = shot.toCam ? 50 : cam.position.distanceTo(val(shot.look1 || shot.look));
    this.dof = shot.toCam ? Math.max(0, 1 - k * 2) : (shot.dof ?? 1);
    shot.tick?.(u, dt);
    // Fade from black at the start, to black at the end, and a quick dip on hard cuts.
    let f = 0;
    if (t < 0.6) f = 1 - t / 0.6;
    const end = s.total - t;
    if (end < 0.35 && !shot.toCam) f = Math.max(f, 1 - end / 0.35);
    if (i > 0 && shot.dip !== false && t - t0 < 0.18) f = Math.max(f, 1 - (t - t0) / 0.18);
    this.fade.style.opacity = f.toFixed(3);
    // Bars ease out on the hand-back so the view widens into play.
    this.el.classList.toggle('open', !!shot.toCam && u > 0.5);
    return true;
  }

  skip() { if (this.active && this.t > 0.5) this.finish(); }

  finish() {
    const s = this.active;
    if (s?.engine && s.shots) for (const shot of s.shots.slice(Math.max(0, this.shotIx))) shot.skipTo?.();
    this.active = null;
    this.el.classList.remove('open');
    s?.onDone?.();
    this.next();
  }

  // Fade the overlay out first and only then drop the in-engine look; dropping it at once
  // turned the overlay solid black for the length of the fade.
  hide() {
    this.el.classList.remove('on', 'open');
    this.fade.style.opacity = '0';
    this.setSub('');
    clearTimeout(this.hideT);
    this.hideT = setTimeout(() => { if (!this.active) this.el.classList.remove('engine'); }, 450);
  }

  clear() { this.queue = []; this.active = null; this.hide(); document.body.classList.remove('cine'); }
}
