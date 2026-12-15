import { Cutscenes, sceneUrl } from './cutscenes.js';
// HUD drawn with plain DOM over the canvas.
import * as THREE from 'three';
import { V } from './level.js';
import { HEROES, WEAPONS, PLAYER as PL } from './data.js';

const $ = (id) => document.getElementById(id);
const NAMES = { walker: 'WALKER', runner: 'RUNNER', screamer: 'SCREAMER', brute: 'BRUTE', boss: 'SUBJECT SEVEN', grabber: 'GRABBER' };

export class Hud {
  constructor() {
    this.cut = new Cutscenes();
    this.el = $('hud');
    this.hits = [];
    this.flashT = 0;
    this.valeT = 0;
    this.v = new THREE.Vector3();
  }

  show(on) { this.el.style.display = on ? 'block' : 'none'; }

  reset(hero) {
    $('heroName').textContent = `${hero.name}  ${hero.role}`;
    $('heroName').style.color = `#${hero.color.toString(16).padStart(6, '0')}`;
    $('abilityName').textContent = `Q  ${hero.ability}`;
    $('ultName').textContent = `X  ${hero.ult}`;
    $('killfeed').innerHTML = '';
    $('endScreen').style.display = 'none';
    this.mission('');
    this.prompt(null);
    this.progress(null);
    this.objectiveBar(null);
  }

  mission(t) { if (this._m !== t) { this._m = t; $('missionTitle').textContent = t; } }
  timer(t, urgent) { const e = $('clock'); e.textContent = `DAWN IN ${t}`; e.classList.toggle('urgent', urgent); }

  vale(text) {
    const e = $('vale');
    const face = sceneUrl('vale');
    e.innerHTML = (face ? `<img src="${face}" alt="">` : '') + `<b>DR. VALE</b> ${text}`;
    e.classList.add('on');
    this.valeT = 4 + text.length * 0.05;
  }

  flash(text, dur = 1.5) { const e = $('flash'); e.textContent = text; e.classList.add('on'); this.flashT = dur; }

  prompt(text) { const e = $('prompt'); if (text) { e.textContent = text; e.style.display = 'block'; } else e.style.display = 'none'; }

  progress(label, frac) {
    const e = $('progress');
    if (label === null || label === undefined) { e.style.display = 'none'; return; }
    e.style.display = 'block';
    $('progressLabel').textContent = label;
    $('progressFill').style.width = `${Math.min(100, frac * 100)}%`;
  }

  objectiveBar(frac, label) {
    const e = $('objBar');
    if (frac === null || frac === undefined) { e.style.display = 'none'; return; }
    e.style.display = 'block';
    $('objFill').style.width = `${Math.min(100, frac * 100)}%`;
    $('objLabel').textContent = label;
  }

  hitmarker(kind) {
    const e = $('hitmarker');
    e.className = '';
    void e.offsetWidth;
    e.className = `on ${kind}`;
    clearTimeout(this.hmT);
    this.hmT = setTimeout(() => { e.className = ''; }, kind === 'kill' ? 380 : 220);
  }

  kill(type, weapon, head) {
    const f = $('killfeed');
    const d = document.createElement('div');
    d.innerHTML = `<span class="w">${weapon}</span> <span class="t ${type}">${NAMES[type]}</span>${head ? ' <span class="h">HEADSHOT</span>' : ''}`;
    f.prepend(d);
    while (f.children.length > 5) f.lastChild.remove();
    setTimeout(() => d.classList.add('fade'), 3500);
    setTimeout(() => d.remove(), 4200);
  }

  damageFrom(angle) {
    const c = $('dmgdirs');
    const d = document.createElement('div');
    d.className = 'dmgdir';
    d.style.transform = `translate(-50%, -50%) rotate(${-angle * 180 / Math.PI}deg) translateY(-110px)`;
    c.appendChild(d);
    setTimeout(() => d.remove(), 1100);
  }

  hurt(amount) {
    const e = $('hurtflash');
    e.style.opacity = Math.min(0.6, 0.15 + amount / 40);
    clearTimeout(this.hurtT);
    this.hurtT = setTimeout(() => { e.style.opacity = 0; }, 80);
  }

  waypoint(target, game) {
    const e = $('waypoint');
    if (!target) { e.style.display = 'none'; return; }
    const cam = game.player.camera;
    this.v.copy(V(target[0], target[1], (target[2] || 0) + 1.6));
    const dist = Math.hypot(target[0] - game.player.pos.x, target[1] - game.player.pos.y, (target[2] || 0) - game.player.pos.z);
    this.v.project(cam);
    const w = window.innerWidth, h = window.innerHeight;
    let x = (this.v.x * 0.5 + 0.5) * w, y = (-this.v.y * 0.5 + 0.5) * h;
    const behind = this.v.z > 1;
    if (behind) { x = w - x; y = h - 40; }
    x = Math.max(40, Math.min(w - 40, x));
    y = Math.max(60, Math.min(h - 60, y));
    e.style.display = 'block';
    e.style.left = `${x}px`;
    e.style.top = `${y}px`;
    $('wpDist').textContent = `${Math.round(dist)} m`;
  }

  end(won, text, s) {
    const art = sceneUrl(won ? 'escape' : 'sunrise'), es = $('endScreen');
    es.classList.toggle('art', !!art);
    es.style.backgroundImage = art ? `url("${art}")` : '';
    this.cut.clear();
    es.style.display = 'flex';
    $('endTitle').textContent = won ? 'YOU GOT OUT' : 'DAWN RUN FAILED';
    $('endTitle').className = won ? 'won' : 'lost';
    $('endText').textContent = text;
    $('endStats').innerHTML = `<div><b>${s.kills}</b> kills</div><div><b>${s.heads}</b> headshots</div><div><b>${s.time}</b> survived</div><div>Mission <b>${s.mission}</b> of 5</div><div>${s.hero}, ${s.diff}</div>`;
    document.exitPointerLock?.();
  }

  update(dt, game) {
    const P = game.player;
    this.flashT -= dt;
    if (this.flashT <= 0) $('flash').classList.remove('on');
    this.valeT -= dt;
    if (this.valeT <= 0) $('vale').classList.remove('on');
    // Health
    const hp = Math.max(0, P.health);
    $('hpFill').style.width = `${P.downed ? (P.bleed / PL.bleedOut) * 100 : hp}%`;
    $('hpFill').className = P.downed ? 'down' : hp < 30 ? 'low' : '';
    $('hpText').textContent = P.downed ? `DOWN  ${Math.ceil(P.bleed)}` : Math.ceil(hp);
    $('revives').textContent = `SELF-REVIVES ${P.revives}`;
    $('lowhp').style.opacity = P.downed ? 0.85 : hp < 40 ? (1 - hp / 40) * 0.8 : 0;
    // Abilities
    const ab = P.abilityCd;
    const abReady = ab <= 0 || (P.sticky && P.sticky.stuck);
    $('ability').classList.toggle('ready', !!abReady);
    $('abilityCd').textContent = P.sticky ? (P.sticky.stuck ? 'Q TO BLOW' : '...') : ab > 0 ? Math.ceil(ab) : 'READY';
    $('ult').classList.toggle('ready', P.ult >= 1);
    $('ultCd').textContent = P.ult >= 1 ? 'READY' : `${Math.floor(P.ult * 100)}%`;
    $('ultFill').style.height = `${P.ult * 100}%`;
    $('shove').textContent = `V SHOVE ${'|'.repeat(P.shoveCharges)}${'.'.repeat(PL.shoveCharges - P.shoveCharges)}`;
    $('cure').style.display = P.carrying ? 'block' : 'none';
    $('cure').textContent = P.cureCd > 0 ? `CURE PULSE ${Math.ceil(P.cureCd)}` : 'G  CURE PULSE READY';
    // Weapon
    const w = P.weapon;
    if (w) {
      $('weaponName').textContent = w.name;
      $('mag').textContent = P.reloading > 0 ? '--' : P.ammo.mag;
      $('mag').className = P.ammo.mag <= Math.ceil(w.mag * 0.2) ? 'low' : '';
      $('reserve').textContent = P.ammo.reserve;
    } else { $('weaponName').textContent = 'KNIFE'; $('mag').textContent = ''; $('reserve').textContent = ''; }
    const slotNames = [WEAPONS[P.slots[0].w].name, WEAPONS[P.slots[1].w].name, 'KNIFE'];
    const order = [0, 1, 'knife'];
    $('slots').innerHTML = slotNames.map((n, i) => `<span class="${order[i] === P.slot ? 'on' : ''}">${i + 1} ${n}</span>`).join('');
    // Crosshair: the gap shows how far the next shot can stray.
    const ch = $('crosshair');
    const hide = !w || P.sprinting || (P.ads && w.pellets === 1) || P.scoped;
    ch.style.opacity = hide ? 0 : 1;
    if (w) {
      let spread = w.spread * (1 + Math.min(1, (P.moveSpeed || 0) / PL.walk) * 1.6) * (P.grounded ? 1 : 3) * (P.crouch > 0.5 ? 0.7 : 1) * (P.ads ? 0.75 : 1) + (w.scope && !P.ads ? 4 : 0);
      spread += Math.abs(P.recoil.p) * 30;
      const px = 6 + spread * 9;
      ch.style.setProperty('--gap', `${px}px`);
    }
    $('dot').style.opacity = (P.ads && w && w.pellets === 1 && !P.scoped) || !w ? 0.9 : 0;
    $('scope').style.display = P.scoped ? 'block' : 'none';
    $('reloadBar').style.display = P.reloading > 0 ? 'block' : 'none';
    if (P.reloading > 0) $('reloadFill').style.width = `${(1 - P.reloading / P.reloadDur) * 100}%`;
    $('pinned').style.display = P.pinnedBy ? 'block' : 'none';
    $('alive').textContent = `${game.horde.count()} INFECTED NEARBY`;
  }
}
