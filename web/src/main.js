import * as THREE from 'three';
import { Game } from './game.js';
import { Hud } from './hud.js';
import { Audio } from './audio.js';
import { HEROES, WEAPONS, DIFFICULTY } from './data.js';
import { Post } from './post.js';
import { loadTextures, loadModels, keyArtUrl } from './assets.js';

const $ = (id) => document.getElementById(id);
const canvas = $('game');
let renderer;
try {
  renderer = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: 'high-performance' });
} catch (e) {
  const l = $('loading');
  l.style.cssText += ';letter-spacing:1px;text-align:center;padding:24px;line-height:1.6';
  l.textContent = 'Dawn Run needs WebGL, and this browser has it switched off. Try Chrome, Edge or Firefox on a computer with hardware acceleration turned on.';
  throw e;
}
// Graphics. Low draws straight to the screen. High adds the post stack, flashlight and moon shadows.
// Ultra renders at up to twice the resolution with sharper shadows and ambient occlusion.
const GFX = { low: { ratio: 1 }, high: { ratio: 1.25 }, ultra: { ratio: 2 } };
let gfx = localStorage.getItem('dawnrun.gfx') || 'high';
if (!GFX[gfx]) gfx = 'high';
const applyGfx = () => {
  renderer.userData = { ...(renderer.userData || {}), gfx };
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, GFX[gfx].ratio));
  renderer.shadowMap.enabled = gfx !== 'low';
};
applyGfx();
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
let post = gfx !== 'low' ? new Post(renderer, gfx) : null;
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.3;
renderer.autoClear = false;

const audio = new Audio();
const hud = new Hud();
let game = null;
let choice = { hero: 0, difficulty: 1 };
const sens = 0.0022;

// ---------- Menu ----------
$('heroes').innerHTML = HEROES.map((h, i) => `<div class="hero" data-i="${i}" style="--c:#${h.color.toString(16).padStart(6, '0')}"><b>${h.name}</b><small>${h.role}</small><p>${h.blurb}</p><div class="gun">${WEAPONS[h.weapon].name}  /  Q ${h.ability}  /  X ${h.ult}</div></div>`).join('');
$('diffs').innerHTML = DIFFICULTY.map((d, i) => `<button data-i="${i}">${d.name}</button>`).join('');
$('gfx').innerHTML = ['ultra', 'high', 'low'].map((g) => `<button data-g="${g}">${{ ultra: 'ULTRA', high: 'HIGH', low: 'LOW (FASTER)' }[g]}</button>`).join('');
if (keyArtUrl) $('menu').style.backgroundImage = `linear-gradient(rgba(0,0,0,0.35), rgba(0,0,0,0.75)), url(${keyArtUrl})`;
const refreshMenu = () => {
  document.querySelectorAll('.hero').forEach((e) => e.classList.toggle('on', +e.dataset.i === choice.hero));
  document.querySelectorAll('#diffs button').forEach((e) => e.classList.toggle('on', +e.dataset.i === choice.difficulty));
  document.querySelectorAll('#gfx button').forEach((e) => e.classList.toggle('on', e.dataset.g === gfx));
};
document.querySelectorAll('#gfx button').forEach((e) => e.addEventListener('click', () => {
  gfx = e.dataset.g;
  localStorage.setItem('dawnrun.gfx', gfx);
  applyGfx();
  post = gfx !== 'low' ? (post || new Post(renderer, gfx)) : null;
  post?.setGfx(gfx);
  resize();
  refreshMenu();
}));
// The Unreal textures load while the menu is up; PLAY waits for them.
let ready = false;
const playBtn = $('play');
playBtn.disabled = true;
playBtn.textContent = 'LOADING 0%';
Promise.all([loadTextures(renderer, (f) => { playBtn.textContent = `LOADING ${Math.round(f * 100)}%`; }), loadModels()]).then(() => {
  ready = true; playBtn.disabled = false; playBtn.textContent = 'PLAY';
});
document.querySelectorAll('.hero').forEach((e) => e.addEventListener('click', () => { choice.hero = +e.dataset.i; refreshMenu(); }));
document.querySelectorAll('#diffs button').forEach((e) => e.addEventListener('click', () => { choice.difficulty = +e.dataset.i; refreshMenu(); }));
refreshMenu();

function start() {
  if (!ready) return;
  audio.start();
  if (game) disposeGame();
  $('loading').style.display = 'flex';
  setTimeout(() => {
    game = new Game(renderer, audio, hud, choice);
    window.__game = game;
    hud.reset(game.player.hero);
    hud.show(true);
    $('menu').style.display = 'none';
    $('endScreen').style.display = 'none';
    $('loading').style.display = 'none';
    resize();
    lock();
  }, 30);
}

function disposeGame() {
  hud.cut.clear();
  game.scene.traverse((o) => { o.geometry?.dispose?.(); });
  game = null;
}

$('play').addEventListener('click', start);
$('again').addEventListener('click', () => { $('endScreen').style.display = 'none'; hud.show(false); $('menu').style.display = 'flex'; });
$('quit').addEventListener('click', (e) => { e.stopPropagation(); if (game) { game.over = true; } hud.cut.clear(); $('pause').style.display = 'none'; hud.show(false); $('menu').style.display = 'flex'; });
$('pause').addEventListener('click', () => lock());
$('loading').style.display = 'none';

// ---------- Pointer lock and input ----------
function lock() {
  const p = canvas.requestPointerLock?.({ unadjustedMovement: true });
  if (p && p.catch) p.catch(() => canvas.requestPointerLock?.());
}
const locked = () => document.pointerLockElement === canvas;
let lockedAt = 0;
document.addEventListener('pointerlockchange', () => {
  if (!game || game.over) return;
  if (locked()) { lockedAt = performance.now(); game.paused = false; $('pause').style.display = 'none'; }
  else { game.paused = true; $('pause').style.display = 'flex'; for (const k in game.player.keys) game.player.keys[k] = false; game.player.mouse.left = game.player.mouse.right = false; }
});
canvas.addEventListener('click', () => { if (game && !game.over && !locked()) lock(); });

document.addEventListener('mousemove', (e) => {
  if (!game || game.paused || game.over || !locked() || hud.cut.playing) return;
  // Browsers sometimes report a big jump right after the pointer locks; skip it.
  if (performance.now() - lockedAt < 120 || Math.abs(e.movementX) > 400 || Math.abs(e.movementY) > 400) return;
  const P = game.player;
  const k = sens * (P.camera.fov / 75);
  P.yaw -= e.movementX * k;
  P.pitch -= e.movementY * k;
  P.look.dx += e.movementX; P.look.dy += e.movementY;
});
document.addEventListener('mousedown', (e) => {
  if (hud.cut.playing) { hud.cut.skip(); return; }
  if (!game || game.paused || !locked()) return;
  if (e.button === 0) game.player.mouse.left = true;
  if (e.button === 2) game.player.mouse.right = true;
});
document.addEventListener('mouseup', (e) => {
  if (!game) return;
  if (e.button === 0) { game.player.mouse.left = false; game.player.triggerHeld = false; }
  if (e.button === 2) game.player.mouse.right = false;
});
document.addEventListener('contextmenu', (e) => e.preventDefault());
document.addEventListener('wheel', (e) => { if (game && !game.paused && locked()) game.player.wheel(e.deltaY); }, { passive: true });
const GAME_KEYS = new Set(['Space', 'Tab', 'KeyQ', 'KeyE', 'KeyR', 'KeyF', 'KeyV', 'KeyX', 'KeyC', 'ControlLeft', 'KeyG', 'KeyL']);
document.addEventListener('keydown', (e) => {
  if (!game || game.over) return;
  if (hud.cut.playing) { if (e.code === 'Space' || e.code === 'Enter') { e.preventDefault(); hud.cut.skip(); } return; }
  if (GAME_KEYS.has(e.code) && locked()) e.preventDefault();
  if (e.repeat) return;
  game.player.key(e.code, true);
});
document.addEventListener('keyup', (e) => { if (game) game.player.key(e.code, false); });
window.addEventListener('blur', () => { if (game) for (const k in game.player.keys) game.player.keys[k] = false; });

// ---------- Loop ----------
function resize() {
  const w = window.innerWidth, h = window.innerHeight;
  renderer.setSize(w, h, false);
  if (post) post.setSize(w, h);
  if (game) { game.player.camera.aspect = w / h; game.player.camera.updateProjectionMatrix(); }
}
window.addEventListener('resize', resize);
resize();

let last = performance.now();
function frame(now) {
  requestAnimationFrame(frame);
  const dt = Math.min(0.1, (now - last) / 1000);
  last = now;
  renderer.clear();
  hud.cut.update();
  if (!game) return;
  game.update(dt);
  hud.update(dt, game);
  const P = game.player;
  // In-engine cutscene: film the level through the cutscene camera, no gun, no HUD.
  if (hud.cut.engineActive) {
    const cam = hud.cut.camera;
    if (post) post.render(game.scene, cam, P.vm.scene, P.vm.camera, false, 0, 0, { focus: hud.cut.focus, dof: hud.cut.dof });
    else renderer.render(game.scene, cam);
    return;
  }
  const showGun = !P.scoped && !P.dead;
  if (post) {
    const hurt = P.dead || P.downed ? 0.8 : Math.max(0, (40 - P.health) / 40) * 0.6;
    post.render(game.scene, P.camera, P.vm.scene, P.vm.camera, showGun, hurt, game.slowNow ? (1 - game.slowNow) / 0.82 : 0);
    return;
  }
  renderer.render(game.scene, P.camera);
  if (showGun) {
    renderer.clearDepth();
    renderer.render(P.vm.scene, P.vm.camera);
  }
}
requestAnimationFrame(frame);
