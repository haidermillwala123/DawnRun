import * as THREE from 'three';
import { Game } from './game.js';
import { Hud } from './hud.js';
import { Audio } from './audio.js';
import { HEROES, WEAPONS, DIFFICULTY } from './data.js';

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
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 1.5));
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
const refreshMenu = () => {
  document.querySelectorAll('.hero').forEach((e) => e.classList.toggle('on', +e.dataset.i === choice.hero));
  document.querySelectorAll('#diffs button').forEach((e) => e.classList.toggle('on', +e.dataset.i === choice.difficulty));
};
document.querySelectorAll('.hero').forEach((e) => e.addEventListener('click', () => { choice.hero = +e.dataset.i; refreshMenu(); }));
document.querySelectorAll('#diffs button').forEach((e) => e.addEventListener('click', () => { choice.difficulty = +e.dataset.i; refreshMenu(); }));
refreshMenu();

function start() {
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
  game.scene.traverse((o) => { o.geometry?.dispose?.(); });
  game = null;
}

$('play').addEventListener('click', start);
$('again').addEventListener('click', () => { $('endScreen').style.display = 'none'; hud.show(false); $('menu').style.display = 'flex'; });
$('quit').addEventListener('click', (e) => { e.stopPropagation(); if (game) { game.over = true; } $('pause').style.display = 'none'; hud.show(false); $('menu').style.display = 'flex'; });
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
  if (!game || game.paused || game.over || !locked()) return;
  // Browsers sometimes report a big jump right after the pointer locks; skip it.
  if (performance.now() - lockedAt < 120 || Math.abs(e.movementX) > 400 || Math.abs(e.movementY) > 400) return;
  const P = game.player;
  const k = sens * (P.camera.fov / 75);
  P.yaw -= e.movementX * k;
  P.pitch -= e.movementY * k;
  P.look.dx += e.movementX; P.look.dy += e.movementY;
});
document.addEventListener('mousedown', (e) => {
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
  if (!game) return;
  game.update(dt);
  hud.update(dt, game);
  renderer.render(game.scene, game.player.camera);
  if (!game.player.scoped && !game.player.dead) {
    renderer.clearDepth();
    renderer.render(game.player.vm.scene, game.player.vm.camera);
  }
}
requestAnimationFrame(frame);
