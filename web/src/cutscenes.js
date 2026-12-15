// Cutscene stills. Drop images into src/assets/cutscenes/ named after a scene below
// (intro.jpg, m1.jpg, ...). A scene with no image is skipped, so the game plays the same without them.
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
};

export const sceneUrl = (name) => urls[name] || null;

export class Cutscenes {
  constructor() {
    this.queue = [];
    this.active = null;
    this.start = 0;
    const el = this.el = document.createElement('div');
    el.id = 'cutscene';
    el.innerHTML = '<div class="img"></div><div class="bars"></div><div class="cap"><b></b><span></span></div><div class="skip">CLICK OR SPACE TO SKIP</div>';
    document.body.appendChild(el);
    for (const u of Object.values(urls)) { const i = new Image(); i.src = u; }
  }

  // Queues a scene. Calls onDone when it ends, or straight away when there's no image for it.
  play(name, onDone) {
    const url = sceneUrl(name);
    if (!url) { onDone?.(); return false; }
    this.queue.push({ name, url, onDone });
    if (!this.active) this.next();
    return true;
  }

  next() {
    const s = this.active = this.queue.shift() || null;
    if (!s) { this.el.classList.remove('on'); return; }
    this.start = performance.now();
    const [title, sub] = SCENES[s.name] || ['', ''];
    const img = this.el.querySelector('.img');
    img.style.backgroundImage = `url("${s.url}")`;
    img.classList.remove('zoom'); void img.offsetWidth; img.classList.add('zoom');
    this.el.querySelector('.cap b').textContent = title;
    this.el.querySelector('.cap span').textContent = sub;
    this.el.classList.add('on');
  }

  get playing() { return !!this.active; }

  // Runs on the wall clock, so a slow frame rate or a pause doesn't stretch a scene.
  get t() { return this.active ? (performance.now() - this.start) / 1000 : 0; }

  update() {
    if (!this.active) return false;
    if (this.t > 4.5) this.finish();
    return !!this.active;
  }

  skip() { if (this.active && this.t > 0.5) this.finish(); }

  finish() {
    const s = this.active;
    this.active = null;
    s?.onDone?.();
    this.next();
  }

  clear() { this.queue = []; this.active = null; this.el.classList.remove('on'); }
}
