// Procedural surface textures drawn on canvases at load time (the Unreal textures are .uasset files and can't come along).
import * as THREE from 'three';

function rng(seed) {
  let s = seed >>> 0;
  return () => {
    s = (s + 0x6d2b79f5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function canvas(size) {
  const c = document.createElement('canvas');
  c.width = c.height = size;
  return [c, c.getContext('2d')];
}

// Speckle noise: many small translucent dots, cheap and reads as grit.
function grit(g, size, r, count, colors, maxR = 2.2, alpha = 0.18) {
  for (let i = 0; i < count; i++) {
    g.globalAlpha = alpha * r();
    g.fillStyle = colors[(r() * colors.length) | 0];
    const rad = 0.4 + r() * maxR;
    g.beginPath();
    g.arc(r() * size, r() * size, rad, 0, Math.PI * 2);
    g.fill();
  }
  g.globalAlpha = 1;
}

// Soft blotches for stains and wear.
function blotches(g, size, r, count, color, minR, maxR, alpha) {
  for (let i = 0; i < count; i++) {
    const x = r() * size, y = r() * size, rad = minR + r() * (maxR - minR);
    const grad = g.createRadialGradient(x, y, 0, x, y, rad);
    grad.addColorStop(0, color.replace('A', String(alpha * (0.4 + r() * 0.6))));
    grad.addColorStop(1, color.replace('A', '0'));
    g.fillStyle = grad;
    // Draw wrapped so the texture tiles.
    for (const dx of [-size, 0, size]) for (const dy of [-size, 0, size]) {
      g.save();
      g.translate(dx, dy);
      g.fillRect(x - rad, y - rad, rad * 2, rad * 2);
      g.restore();
    }
  }
}

function finish(c, repeat = 1) {
  const t = new THREE.CanvasTexture(c);
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.colorSpace = THREE.SRGBColorSpace;
  t.anisotropy = 4;
  t.repeat.set(repeat, repeat);
  return t;
}

const makers = {
  concrete(r) {
    const [c, g] = canvas(256);
    g.fillStyle = '#6b6a66'; g.fillRect(0, 0, 256, 256);
    blotches(g, 256, r, 40, 'rgba(40,38,35,A)', 10, 50, 0.35);
    blotches(g, 256, r, 20, 'rgba(140,138,130,A)', 8, 40, 0.25);
    grit(g, 256, r, 2600, ['#2b2a28', '#9a988f', '#504f4a'], 1.4, 0.4);
    return c;
  },
  asphalt(r) {
    const [c, g] = canvas(256);
    g.fillStyle = '#2c2d30'; g.fillRect(0, 0, 256, 256);
    grit(g, 256, r, 5000, ['#121214', '#4a4b4f', '#38393c', '#5c5a55'], 1.2, 0.6);
    blotches(g, 256, r, 18, 'rgba(10,10,12,A)', 15, 60, 0.4);
    // Cracks.
    g.strokeStyle = 'rgba(8,8,10,0.7)'; g.lineWidth = 1.2;
    for (let i = 0; i < 6; i++) {
      let x = r() * 256, y = r() * 256;
      g.beginPath(); g.moveTo(x, y);
      for (let k = 0; k < 12; k++) { x += (r() - 0.5) * 22; y += (r() - 0.5) * 22; g.lineTo(x, y); }
      g.stroke();
    }
    return c;
  },
  wall(r) {
    // Peeling hospital paint: pale green over grey plaster, dark baseboard grime.
    const [c, g] = canvas(256);
    g.fillStyle = '#8c9a8a'; g.fillRect(0, 0, 256, 256);
    blotches(g, 256, r, 30, 'rgba(90,92,86,A)', 6, 26, 0.7);
    blotches(g, 256, r, 25, 'rgba(60,55,40,A)', 20, 70, 0.25);
    grit(g, 256, r, 1500, ['#5d6a5c', '#a9b5a6', '#4a4f47'], 1.2, 0.3);
    const grad = g.createLinearGradient(0, 200, 0, 256);
    grad.addColorStop(0, 'rgba(30,28,22,0)'); grad.addColorStop(1, 'rgba(30,28,22,0.6)');
    g.fillStyle = grad; g.fillRect(0, 200, 256, 56);
    return c;
  },
  floor(r) {
    // Worn linoleum tiles.
    const [c, g] = canvas(256);
    const tiles = 4, s = 256 / tiles;
    for (let i = 0; i < tiles; i++) for (let j = 0; j < tiles; j++) {
      const v = 150 + ((i + j) % 2) * 22 + r() * 10;
      g.fillStyle = `rgb(${v},${v - 6},${v - 18})`;
      g.fillRect(i * s, j * s, s, s);
    }
    g.strokeStyle = 'rgba(40,36,30,0.5)'; g.lineWidth = 2;
    for (let i = 0; i <= tiles; i++) { g.beginPath(); g.moveTo(i * s, 0); g.lineTo(i * s, 256); g.stroke(); g.beginPath(); g.moveTo(0, i * s); g.lineTo(256, i * s); g.stroke(); }
    blotches(g, 256, r, 25, 'rgba(60,50,35,A)', 10, 50, 0.35);
    grit(g, 256, r, 1500, ['#3a352d', '#d0c8b8'], 1.2, 0.25);
    return c;
  },
  metal(r) {
    const [c, g] = canvas(256);
    g.fillStyle = '#5a5e63'; g.fillRect(0, 0, 256, 256);
    for (let y = 0; y < 256; y += 2) { g.fillStyle = `rgba(255,255,255,${r() * 0.04})`; g.fillRect(0, y, 256, 1); }
    blotches(g, 256, r, 30, 'rgba(110,55,25,A)', 6, 40, 0.55);
    blotches(g, 256, r, 15, 'rgba(30,20,15,A)', 10, 40, 0.4);
    grit(g, 256, r, 1500, ['#7a3a1a', '#2a2a2c', '#9aa0a6'], 1.3, 0.35);
    return c;
  },
  roof(r) {
    const [c, g] = canvas(256);
    g.fillStyle = '#3d3f42'; g.fillRect(0, 0, 256, 256);
    grit(g, 256, r, 4000, ['#1e1f21', '#5a5c60', '#2e3033'], 1.6, 0.5);
    blotches(g, 256, r, 20, 'rgba(20,24,20,A)', 20, 70, 0.4);
    g.strokeStyle = 'rgba(15,15,15,0.5)'; g.lineWidth = 2;
    for (let i = 0; i <= 2; i++) { g.beginPath(); g.moveTo(i * 128, 0); g.lineTo(i * 128, 256); g.stroke(); }
    return c;
  },
  wood(r) {
    const [c, g] = canvas(128);
    g.fillStyle = '#5a3d24'; g.fillRect(0, 0, 128, 128);
    for (let y = 0; y < 128; y++) { g.fillStyle = `rgba(30,18,8,${0.1 + 0.25 * Math.abs(Math.sin(y * 0.4 + r() * 2))})`; g.fillRect(0, y, 128, 1); }
    grit(g, 128, r, 300, ['#2a1a0c', '#8a6040'], 1, 0.3);
    return c;
  },
  grass(r) {
    const [c, g] = canvas(256);
    g.fillStyle = '#1f2a18'; g.fillRect(0, 0, 256, 256);
    blotches(g, 256, r, 30, 'rgba(45,38,25,A)', 15, 60, 0.5);
    for (let i = 0; i < 4000; i++) {
      g.strokeStyle = `rgba(${40 + r() * 40},${60 + r() * 50},${25 + r() * 20},0.5)`;
      const x = r() * 256, y = r() * 256;
      g.beginPath(); g.moveTo(x, y); g.lineTo(x + (r() - 0.5) * 3, y - 2 - r() * 4); g.stroke();
    }
    return c;
  },
  fence(r) {
    // Chain-link: diagonal wire grid on transparent.
    const [c, g] = canvas(128);
    g.clearRect(0, 0, 128, 128);
    g.strokeStyle = '#a7adb3'; g.lineWidth = 2.2;
    for (let i = -128; i < 256; i += 16) {
      g.beginPath(); g.moveTo(i, 0); g.lineTo(i + 128, 128); g.stroke();
      g.beginPath(); g.moveTo(i + 128, 0); g.lineTo(i, 128); g.stroke();
    }
    return c;
  },
};

const cache = new Map();
export function texture(name, repeat = 1) {
  const key = name;
  if (!cache.has(key)) cache.set(key, makers[name](rng(name.length * 977 + 13)));
  const t = finish(cache.get(key), 1);
  t.repeat.set(repeat, repeat);
  return t;
}

// A soft radial sprite used for light pools, glows and blood.
export function radialTexture(inner = 'rgba(255,255,255,1)', outer = 'rgba(255,255,255,0)', size = 128) {
  const [c, g] = canvas(size);
  const grad = g.createRadialGradient(size / 2, size / 2, 0, size / 2, size / 2, size / 2);
  grad.addColorStop(0, inner);
  grad.addColorStop(1, outer);
  g.fillStyle = grad;
  g.fillRect(0, 0, size, size);
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}

// Irregular blood splat for decals.
export function bloodTexture(seed = 7) {
  const r = rng(seed);
  const [c, g] = canvas(128);
  g.fillStyle = 'rgba(70,4,4,0.95)';
  for (let i = 0; i < 14; i++) {
    const a = r() * Math.PI * 2, d = r() * 34;
    g.beginPath();
    g.arc(64 + Math.cos(a) * d, 64 + Math.sin(a) * d, 6 + r() * 18, 0, Math.PI * 2);
    g.fill();
  }
  for (let i = 0; i < 26; i++) {
    const a = r() * Math.PI * 2, d = 30 + r() * 30;
    g.beginPath();
    g.arc(64 + Math.cos(a) * d, 64 + Math.sin(a) * d, 1 + r() * 4, 0, Math.PI * 2);
    g.fill();
  }
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}

// Building facade with a few lit windows for the city skyline.
export function windowsTexture(seed = 3) {
  const r = rng(seed);
  const [c, g] = canvas(256);
  g.fillStyle = '#07080b'; g.fillRect(0, 0, 256, 256);
  for (let y = 8; y < 256; y += 16) for (let x = 6; x < 256; x += 14) {
    const lit = r() < 0.12;
    g.fillStyle = lit ? (r() < 0.5 ? '#d9a75a' : '#9fb7d9') : `rgba(30,34,44,${0.5 + r() * 0.5})`;
    g.fillRect(x, y, 8, 9);
  }
  const t = new THREE.CanvasTexture(c);
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}
