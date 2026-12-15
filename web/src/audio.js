// Sound is synthesised with WebAudio at run time. When the Unreal project's WAVs are dropped into
// src/assets/audio (named like the Unreal assets, e.g. S_Fire_Rifle.wav), those files are played instead.
import { soundUrls } from './assets.js';

const pick = (prefix, n) => () => { const have = []; for (let i = 1; i <= n; i++) if (soundUrls[prefix + i]) have.push(prefix + i); return have[Math.floor(Math.random() * have.length)]; };
const FILES = {
  shot: o => ({ rifle: 'S_Fire_Rifle', smg: 'S_Fire_SMG', shotgun: 'S_Fire_Shotgun', marksman: 'S_Fire_Marksman' })[o.kind || 'rifle'],
  reload: () => 'S_Reload_Rifle',
  explosion: pick('S_Explosion_0', 2),
  groan: o => (o.type === 'brute' || o.type === 'boss') ? 'S_Brute_Roar' : pick('S_Zombie_Moan_0', 6)(),
  swipe: pick('S_Zombie_Attack_0', 4),
  zdie: pick('S_Zombie_Death_0', 4),
  slam: () => 'S_Brute_Attack',
  scream: () => 'S_Scream', shove: () => 'S_Shove', hit: () => 'S_UI_Hit', headshot: () => 'S_UI_HitHead',
  kill: () => 'S_UI_Kill', ult: () => 'S_Ult', beep: () => 'S_Ping', radio: () => 'S_Radio',
};
// Gunshots are layered: a sharp crack, a body, a low thump and a tail, which is what makes them feel heavy.
export class Audio {
  constructor() {
    this.ctx = null;
    this.listener = { x: 0, y: 0, yaw: 0, indoor: true };
    this.lastPlay = {};
  }

  start() {
    if (this.ctx) { if (this.ctx.state === 'suspended') this.ctx.resume(); return; }
    const C = window.AudioContext || window.webkitAudioContext;
    if (!C) return;
    this.ctx = new C();
    const ctx = this.ctx;
    this.master = ctx.createGain();
    this.master.gain.value = 0.7;
    const comp = ctx.createDynamicsCompressor();
    comp.threshold.value = -14; comp.ratio.value = 4; comp.attack.value = 0.003; comp.release.value = 0.2;
    // Low-pass that closes in during slow motion, so big moments sound muffled and heavy.
    this.slowLP = ctx.createBiquadFilter();
    this.slowLP.type = 'lowpass'; this.slowLP.frequency.value = 20000; this.slowLP.Q.value = 0.5;
    this.master.connect(this.slowLP).connect(comp).connect(ctx.destination);
    // Small reverb from a generated impulse
    this.verb = ctx.createConvolver();
    const len = ctx.sampleRate * 1.6, ir = ctx.createBuffer(2, len, ctx.sampleRate);
    for (let ch = 0; ch < 2; ch++) { const d = ir.getChannelData(ch); for (let i = 0; i < len; i++) d[i] = (Math.random() * 2 - 1) * Math.pow(1 - i / len, 3.2); }
    this.verb.buffer = ir;
    this.verbGain = ctx.createGain();
    this.verbGain.gain.value = 0.22;
    this.verb.connect(this.verbGain).connect(this.master);
    this.noise = ctx.createBuffer(1, ctx.sampleRate * 2, ctx.sampleRate);
    const nd = this.noise.getChannelData(0);
    for (let i = 0; i < nd.length; i++) nd[i] = Math.random() * 2 - 1;
    this.ambience();
    this.buffers = {};
    for (const [k, url] of Object.entries(soundUrls))
      fetch(url).then(r => r.arrayBuffer()).then(b => ctx.decodeAudioData(b)).then(buf => { this.buffers[k] = buf; }).catch(() => {});
  }

  // Plays a recorded file if one was supplied for this sound; returns false to fall back to the synth.
  file(name, opt) {
    const f = FILES[name], key = f && f(opt), buf = key && this.buffers[key];
    if (!buf) return false;
    const o = this.out(opt.pos, opt.vol ?? 1, 0.4);
    if (!o) return true;
    const src = this.ctx.createBufferSource();
    src.buffer = buf;
    src.playbackRate.value = (opt.pitch || 1) * (0.97 + Math.random() * 0.06);
    src.connect(o);
    src.start();
    return true;
  }

  setListener(x, y, yaw, indoor) {
    Object.assign(this.listener, { x, y, yaw, indoor });
    if (this.verbGain) this.verbGain.gain.setTargetAtTime(indoor ? 0.3 : 0.12, this.ctx.currentTime, 0.3);
  }

  // Output node for a sound: stereo pan and distance from the listener, or centred for the player's own sounds.
  out(pos, vol = 1, verb = 0.5) {
    const ctx = this.ctx;
    const g = ctx.createGain();
    let gain = vol, pan = 0, lp = 20000;
    if (pos) {
      const dx = pos.x - this.listener.x, dy = pos.y - this.listener.y;
      const d = Math.hypot(dx, dy);
      gain = vol / (1 + d * d / 90);
      const ang = Math.atan2(dy, dx) - this.listener.yaw;
      pan = Math.max(-1, Math.min(1, -Math.sin(ang))) * Math.min(1, d / 3);
      lp = 18000 / (1 + d / 12);
    }
    if (gain < 0.004) return null;
    g.gain.value = gain;
    const p = ctx.createStereoPanner();
    p.pan.value = pan;
    const f = ctx.createBiquadFilter();
    f.type = 'lowpass'; f.frequency.value = lp;
    g.connect(f).connect(p).connect(this.master);
    if (verb > 0) { const s = ctx.createGain(); s.gain.value = verb; p.connect(s).connect(this.verb); }
    return g;
  }

  noiseSrc(t, dur, filterType, freq, q = 0.7) {
    const ctx = this.ctx;
    const src = ctx.createBufferSource();
    src.buffer = this.noise;
    src.playbackRate.value = 0.8 + Math.random() * 0.4;
    const f = ctx.createBiquadFilter();
    f.type = filterType; f.frequency.value = freq; f.Q.value = q;
    src.connect(f);
    src.start(t, Math.random() * 1.2, dur + 0.05);
    return f;
  }

  env(node, out, t, a, peak, decay, curve = 'exp') {
    const g = this.ctx.createGain();
    g.gain.setValueAtTime(0.0001, t);
    g.gain.linearRampToValueAtTime(peak, t + a);
    if (curve === 'exp') g.gain.exponentialRampToValueAtTime(0.0001, t + a + decay);
    else g.gain.linearRampToValueAtTime(0, t + a + decay);
    node.connect(g).connect(out);
    return g;
  }

  tone(out, t, type, f0, f1, dur, peak, a = 0.002) {
    const o = this.ctx.createOscillator();
    o.type = type;
    o.frequency.setValueAtTime(f0, t);
    if (f1 !== f0) o.frequency.exponentialRampToValueAtTime(Math.max(1, f1), t + dur);
    this.env(o, out, t, a, peak, dur);
    o.start(t); o.stop(t + a + dur + 0.05);
    return o;
  }

  throttle(name, gap) {
    const now = this.ctx.currentTime;
    if (this.lastPlay[name] && now - this.lastPlay[name] < gap) return false;
    this.lastPlay[name] = now;
    return true;
  }

  play(name, opt = {}) {
    if (!this.ctx) return;
    if (this.file(name, opt)) return;
    const fn = this[`s_${name}`];
    if (fn) fn.call(this, this.ctx.currentTime, opt);
  }

  // ---------- Guns ----------
  s_shot(t, { kind = 'rifle', pitch = 1, pos, vol = 1 }) {
    const o = this.out(pos, vol, 0.6);
    if (!o) return;
    const P = pitch * (0.97 + Math.random() * 0.06);
    const k = { rifle: [1, 1, 1, 0.5], smg: [0.8, 0.7, 0.6, 0.35], shotgun: [1.3, 1.5, 1.6, 0.9], marksman: [1.2, 1.3, 1.4, 1.0] }[kind] || [1, 1, 1, 0.5];
    this.env(this.noiseSrc(t, 0.03, 'highpass', 2500 * P), o, t, 0.0008, 0.9 * k[0], 0.025);          // crack
    this.env(this.noiseSrc(t, 0.2, 'lowpass', 2400 * P, 1.2), o, t, 0.001, 1.1 * k[1], 0.09 * k[1]); // body
    this.tone(o, t, 'sine', 140 * P, 38, 0.16 * k[2], 1.0 * k[2]);                                      // thump
    this.env(this.noiseSrc(t, 0.9, 'bandpass', 700 * P, 0.6), o, t + 0.01, 0.01, 0.35 * k[3], 0.5 + k[3] * 0.4); // tail
    if (!pos) this.tone(o, t + 0.04, 'triangle', 3800, 3400, 0.03, 0.04); // mechanism
  }

  s_dry(t) { const o = this.out(null, 0.5, 0); this.tone(o, t, 'square', 1800, 1400, 0.02, 0.2); }
  s_lowammo(t, { left = 5 }) { const o = this.out(null, 0.35, 0); this.tone(o, t, 'square', 2400 + (6 - left) * 160, 2300, 0.025, 0.12); }
  s_reload(t, { dur = 1.6 }) {
    const o = this.out(null, 0.6, 0.1);
    const click = (at, f, v) => { this.env(this.noiseSrc(at, 0.03, 'bandpass', f, 4), o, at, 0.001, v, 0.03); this.tone(o, at, 'square', f * 0.6, f * 0.5, 0.015, v * 0.2); };
    click(t + 0.08, 1600, 0.6);
    click(t + dur * 0.55, 2200, 0.8);
    click(t + dur * 0.85, 1200, 0.9);
    click(t + dur * 0.9, 2600, 0.5);
  }
  s_pump(t) { const o = this.out(null, 0.7, 0.1); this.env(this.noiseSrc(t, 0.06, 'bandpass', 900, 3), o, t, 0.002, 0.8, 0.05); this.env(this.noiseSrc(t + 0.14, 0.06, 'bandpass', 1400, 3), o, t + 0.14, 0.002, 0.8, 0.05); }
  s_swap(t) { const o = this.out(null, 0.5, 0.05); this.env(this.noiseSrc(t, 0.1, 'bandpass', 1800, 2), o, t, 0.01, 0.4, 0.08); this.env(this.noiseSrc(t + 0.18, 0.04, 'bandpass', 2600, 5), o, t + 0.18, 0.001, 0.5, 0.03); }

  // Hit markers: built for clarity, not realism, so they cut through gunfire.
  s_hit(t) { if (!this.throttle('hit', 0.03)) return; const o = this.out(null, 0.55, 0); this.tone(o, t, 'square', 1900, 1850, 0.045, 0.35); this.env(this.noiseSrc(t, 0.02, 'highpass', 5000), o, t, 0.001, 0.25, 0.02); }
  s_headshot(t) { const o = this.out(null, 0.6, 0); this.tone(o, t, 'square', 3000, 2900, 0.06, 0.3); this.tone(o, t, 'sine', 4500, 4400, 0.12, 0.25); this.env(this.noiseSrc(t, 0.03, 'highpass', 6000), o, t, 0.001, 0.4, 0.03); }
  s_kill(t, { head }) { const o = this.out(null, 0.7, 0); this.tone(o, t, 'sine', 320, 120, 0.16, 0.8); this.tone(o, t + 0.01, 'square', head ? 2600 : 1500, head ? 2500 : 1400, 0.07, 0.22); }
  s_armor(t) { if (!this.throttle('armor', 0.05)) return; const o = this.out(null, 0.5, 0.1); this.tone(o, t, 'square', 600, 580, 0.06, 0.25); this.tone(o, t, 'triangle', 2400, 2200, 0.09, 0.2); }

  // ---------- Player ----------
  s_step(t, { run, vol = 1 }) { const o = this.out(null, 0.18 * vol * (run ? 1.3 : 1), 0.1); this.env(this.noiseSrc(t, 0.08, 'lowpass', 500 + Math.random() * 300, 1), o, t, 0.004, 1, 0.07); }
  s_land(t, { v }) { const o = this.out(null, Math.min(0.8, 0.15 + v * 0.06), 0.2); this.env(this.noiseSrc(t, 0.15, 'lowpass', 350, 1), o, t, 0.003, 1, 0.12); this.tone(o, t, 'sine', 90, 50, 0.12, 0.6); }
  s_jump(t) { const o = this.out(null, 0.12, 0); this.env(this.noiseSrc(t, 0.1, 'bandpass', 900, 1), o, t, 0.01, 1, 0.08); }
  s_hurt(t) { if (!this.throttle('hurt', 0.12)) return; const o = this.out(null, 0.8, 0.1); this.tone(o, t, 'sine', 110, 55, 0.22, 0.9); this.env(this.noiseSrc(t, 0.2, 'lowpass', 700, 1), o, t, 0.003, 0.7, 0.15); }
  s_heartbeat(t) { const o = this.out(null, 0.5, 0); this.tone(o, t, 'sine', 62, 45, 0.12, 0.9, 0.01); this.tone(o, t + 0.22, 'sine', 55, 40, 0.14, 0.7, 0.01); }
  s_knife(t) { const o = this.out(null, 0.5, 0.1); this.env(this.noiseSrc(t, 0.18, 'bandpass', 2800, 1.5), o, t, 0.03, 0.7, 0.12, 'lin'); }
  s_stab(t) { const o = this.out(null, 0.6, 0.1); this.env(this.noiseSrc(t, 0.08, 'lowpass', 900, 2), o, t, 0.002, 1, 0.08); this.tone(o, t, 'sine', 160, 70, 0.1, 0.6); }
  s_shove(t) { const o = this.out(null, 0.6, 0.1); this.env(this.noiseSrc(t, 0.2, 'lowpass', 1200, 0.8), o, t, 0.03, 0.9, 0.16); this.tone(o, t + 0.05, 'sine', 120, 60, 0.12, 0.7); }
  s_ability(t) { const o = this.out(null, 0.5, 0.4); [660, 880, 1320].forEach((f, i) => this.tone(o, t + i * 0.06, 'triangle', f, f, 0.25, 0.25)); }
  s_ult(t) { const o = this.out(null, 0.7, 0.6); const v = this.ctx.createOscillator(); v.type = 'sawtooth'; v.frequency.setValueAtTime(220, t); v.frequency.linearRampToValueAtTime(330, t + 0.8); const f = this.ctx.createBiquadFilter(); f.type = 'lowpass'; f.frequency.setValueAtTime(400, t); f.frequency.linearRampToValueAtTime(3000, t + 0.7); v.connect(f); this.env(f, o, t, 0.1, 0.5, 0.9); v.start(t); v.stop(t + 1.1); }
  s_ready(t) { const o = this.out(null, 0.35, 0.3); this.tone(o, t, 'sine', 1320, 1320, 0.3, 0.25); this.tone(o, t + 0.08, 'sine', 1980, 1980, 0.3, 0.2); }
  s_pickup(t) { const o = this.out(null, 0.5, 0.2); this.tone(o, t, 'triangle', 880, 880, 0.08, 0.3); this.tone(o, t + 0.07, 'triangle', 1320, 1320, 0.12, 0.3); }
  s_objective(t) { const o = this.out(null, 0.6, 0.5); [523, 659, 784, 1047].forEach((f, i) => this.tone(o, t + i * 0.09, 'triangle', f, f, 0.35, 0.22)); }
  s_fail(t) { const o = this.out(null, 0.6, 0.5); [392, 330, 262].forEach((f, i) => this.tone(o, t + i * 0.18, 'triangle', f, f * 0.98, 0.4, 0.25)); }
  // Cutscene sound: a low hit with a swell for an opening title, and an air whoosh on a camera cut.
  s_sting(t) {
    const o = this.out(null, 0.75, 0.8);
    this.tone(o, t, 'sine', 70, 34, 2.2, 0.9, 0.01);
    this.tone(o, t, 'sawtooth', 55, 52, 1.6, 0.07, 0.4);
    this.env(this.noiseSrc(t, 2.4, 'lowpass', 380, 0.8), o, t, 0.02, 0.5, 1.8);
    this.env(this.noiseSrc(t, 0.05, 'highpass', 3000), o, t, 0.001, 0.35, 0.05);
  }
  s_whoosh(t) {
    const o = this.out(null, 0.35, 0.4);
    const n = this.noiseSrc(t, 0.6, 'bandpass', 500, 1.4);
    n.frequency.setValueAtTime(500, t); n.frequency.exponentialRampToValueAtTime(2600, t + 0.35);
    this.env(n, o, t, 0.25, 0.6, 0.3);
  }
  s_radio(t, { dur = 2 }) { const o = this.out(null, 0.18, 0); this.env(this.noiseSrc(t, 0.25, 'bandpass', 2200, 1), o, t, 0.01, 0.8, 0.2); this.env(this.noiseSrc(t + dur, 0.2, 'bandpass', 2400, 1), o, t + dur, 0.01, 0.6, 0.15); this.tone(o, t + dur, 'sine', 1200, 1200, 0.08, 0.3); }
  s_ping(t) { const o = this.out(null, 0.4, 0.2); this.tone(o, t, 'sine', 880, 880, 0.2, 0.3); }
  s_down(t) { const o = this.out(null, 0.8, 0.6); this.tone(o, t, 'sawtooth', 200, 50, 1.2, 0.4); }

  // ---------- World ----------
  s_explosion(t, { pos, big = 1 }) {
    const o = this.out(pos, 1.6 * big, 0.9);
    if (!o) return;
    this.env(this.noiseSrc(t, 1.6, 'lowpass', 900, 0.7), o, t, 0.003, 1.4, 1.2);
    this.env(this.noiseSrc(t, 0.15, 'highpass', 1500), o, t, 0.001, 0.8, 0.12);
    this.tone(o, t, 'sine', 90, 28, 0.9, 1.4);
  }
  s_beep(t, { pos }) { const o = this.out(pos, 0.4, 0.2); if (o) this.tone(o, t, 'square', 2200, 2200, 0.05, 0.3); }
  s_impact(t, { pos, flesh }) {
    if (!this.throttle(flesh ? 'if' : 'iw', 0.025)) return;
    const o = this.out(pos, flesh ? 0.5 : 0.35, 0.2);
    if (!o) return;
    if (flesh) { this.env(this.noiseSrc(t, 0.06, 'lowpass', 1400, 2), o, t, 0.001, 1, 0.05); }
    else { this.env(this.noiseSrc(t, 0.05, 'bandpass', 3000 + Math.random() * 2000, 2), o, t, 0.001, 0.7, 0.04); }
  }
  s_groan(t, { pos, type = 'walker' }) {
    const o = this.out(pos, type === 'boss' ? 2.2 : type === 'brute' ? 1.4 : 0.7, 0.5);
    if (!o) return;
    const base = { walker: 95, runner: 180, screamer: 260, brute: 60, boss: 42, grabber: 140 }[type] * (0.85 + Math.random() * 0.3);
    const dur = type === 'runner' ? 0.5 : 0.9 + Math.random() * 0.6;
    const v = this.ctx.createOscillator();
    v.type = 'sawtooth';
    v.frequency.setValueAtTime(base, t);
    v.frequency.linearRampToValueAtTime(base * (0.75 + Math.random() * 0.5), t + dur);
    const lfo = this.ctx.createOscillator(); lfo.frequency.value = 6 + Math.random() * 6;
    const lg = this.ctx.createGain(); lg.gain.value = base * 0.06;
    lfo.connect(lg).connect(v.frequency);
    const mix = this.ctx.createGain(); mix.gain.value = 1;
    for (const [f, q, gv] of [[500, 5, 1], [1100, 6, 0.6], [2400, 8, 0.25]]) {
      const bp = this.ctx.createBiquadFilter(); bp.type = 'bandpass'; bp.frequency.value = f * (base / 95) ** 0.25 * (0.9 + Math.random() * 0.2); bp.Q.value = q;
      const g = this.ctx.createGain(); g.gain.value = gv;
      v.connect(bp).connect(g).connect(mix);
    }
    this.env(mix, o, t, 0.12, 0.7, dur, 'lin');
    this.env(this.noiseSrc(t, dur, 'bandpass', 900, 1), o, t, 0.1, 0.12, dur, 'lin');
    v.start(t); lfo.start(t); v.stop(t + dur + 0.2); lfo.stop(t + dur + 0.2);
  }
  s_scream(t, { pos }) {
    const o = this.out(pos, 1.6, 0.8);
    if (!o) return;
    const v = this.ctx.createOscillator(); v.type = 'sawtooth';
    v.frequency.setValueAtTime(500, t); v.frequency.linearRampToValueAtTime(900, t + 0.3); v.frequency.linearRampToValueAtTime(700, t + 1.4);
    const bp = this.ctx.createBiquadFilter(); bp.type = 'bandpass'; bp.frequency.value = 2200; bp.Q.value = 2;
    v.connect(bp);
    this.env(bp, o, t, 0.05, 0.9, 1.4, 'lin');
    this.env(this.noiseSrc(t, 1.4, 'highpass', 2500), o, t, 0.05, 0.3, 1.3, 'lin');
    v.start(t); v.stop(t + 1.6);
  }
  s_swipe(t, { pos }) { const o = this.out(pos, 0.6, 0.2); if (o) this.env(this.noiseSrc(t, 0.15, 'bandpass', 1500, 1.2), o, t, 0.04, 0.8, 0.1); }
  s_zdie(t, { pos, type }) { const o = this.out(pos, type === 'boss' ? 2.5 : 0.6, 0.4); if (!o) return; this.env(this.noiseSrc(t, 0.35, 'lowpass', 600, 1), o, t, 0.01, 1, 0.3); this.tone(o, t, 'sawtooth', type === 'boss' ? 70 : 140, 40, 0.4, 0.3); }
  s_slam(t, { pos }) { this.s_explosion(t, { pos, big: 0.8 }); }
  s_lift(t, { pos }) { const o = this.out(pos, 0.5, 0.3); if (o) { this.tone(o, t, 'sawtooth', 55, 58, 1.0, 0.15, 0.2); this.env(this.noiseSrc(t, 1.0, 'lowpass', 300), o, t, 0.2, 0.3, 0.8, 'lin'); } }
  s_rotor(t, { pos }) { const o = this.out(pos, 1.8, 0.4); if (!o) return; for (let i = 0; i < 8; i++) this.env(this.noiseSrc(t + i * 0.09, 0.07, 'lowpass', 220, 1), o, t + i * 0.09, 0.01, 1, 0.06); }

  ambience() {
    const ctx = this.ctx;
    // Low wind: brown-ish noise through a slow moving filter.
    const src = ctx.createBufferSource(); src.buffer = this.noise; src.loop = true; src.playbackRate.value = 0.25;
    const f = ctx.createBiquadFilter(); f.type = 'lowpass'; f.frequency.value = 260;
    const lfo = ctx.createOscillator(); lfo.frequency.value = 0.07; const lg = ctx.createGain(); lg.gain.value = 120;
    lfo.connect(lg).connect(f.frequency);
    const g = ctx.createGain(); g.gain.value = 0.16;
    src.connect(f).connect(g).connect(this.master);
    src.start(); lfo.start();
    // Electrical hum for the failing hospital power
    this.hum = ctx.createGain(); this.hum.gain.value = 0;
    const h = ctx.createOscillator(); h.type = 'sawtooth'; h.frequency.value = 50;
    const hf = ctx.createBiquadFilter(); hf.type = 'lowpass'; hf.frequency.value = 180;
    h.connect(hf).connect(this.hum).connect(this.master); h.start();
  }

  slow(on) {
    if (!this.ctx) return;
    const t = this.ctx.currentTime;
    this.slowLP.frequency.cancelScheduledValues(t);
    this.slowLP.frequency.setTargetAtTime(on ? 900 : 20000, t, on ? 0.04 : 0.25);
    if (on) this.tone(this.master, t, 'sine', 70, 38, 0.9, 0.35, 0.01);
  }

  setIndoorHum(on) { if (this.hum) this.hum.gain.setTargetAtTime(on ? 0.025 : 0, this.ctx.currentTime, 0.5); }
}
