// High-quality frame: the world and the gun are drawn into a multisampled HDR buffer, then
// bloom (lamps, muzzle flash, the exit signs and the moon glow), a colour grade with a
// little lens fringing, and finally ACES tone mapping. Low quality skips all of this.
import * as THREE from 'three';
import { EffectComposer } from 'three/examples/jsm/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/examples/jsm/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/examples/jsm/postprocessing/UnrealBloomPass.js';
import { ShaderPass } from 'three/examples/jsm/postprocessing/ShaderPass.js';
import { OutputPass } from 'three/examples/jsm/postprocessing/OutputPass.js';
import { GTAOPass } from 'three/examples/jsm/postprocessing/GTAOPass.js';
import { BokehPass } from 'three/examples/jsm/postprocessing/BokehPass.js';

// Safety net before bloom: one bad pixel (NaN or infinity) from any shader gets smeared by the
// bloom blur into large black squares on some GPUs, Macs especially. Replace those with black
// and cap extreme brightness so nothing can blow up.
const CleanShader = {
  uniforms: { tDiffuse: { value: null } },
  vertexShader: /* glsl */`
    varying vec2 vUv;
    void main() { vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
  fragmentShader: /* glsl */`
    uniform sampler2D tDiffuse; varying vec2 vUv;
    void main() {
      vec4 c = texture2D(tDiffuse, vUv);
      bvec3 bad = bvec3(isnan(c.r) || isinf(c.r), isnan(c.g) || isinf(c.g), isnan(c.b) || isinf(c.b));
      if (any(bad) || !(c.r + c.g + c.b > -1.0)) c.rgb = vec3(0.0);
      gl_FragColor = vec4(clamp(c.rgb, 0.0, 48.0), 1.0);
    }`,
};

const GradeShader = {
  uniforms: { tDiffuse: { value: null }, uFringe: { value: 0.0016 }, uHurt: { value: 0 }, uSlow: { value: 0 }, uCine: { value: 0 } },
  vertexShader: /* glsl */`
    varying vec2 vUv;
    void main() { vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
  fragmentShader: /* glsl */`
    uniform sampler2D tDiffuse; uniform float uFringe; uniform float uHurt; uniform float uSlow; uniform float uCine;
    varying vec2 vUv;
    void main() {
      vec2 d = vUv - 0.5;
      float r2 = dot(d, d);
      // Lens fringing grows toward the edges of the frame.
      vec2 off = d * r2 * (uFringe * 6.0 + uHurt * 0.02 + uSlow * 0.03);
      vec3 c = vec3(texture2D(tDiffuse, vUv + off).r, texture2D(tDiffuse, vUv).g, texture2D(tDiffuse, vUv - off).b);
      // Split tone: cool shadows, warm highlights, like a night shoot lit by sodium lamps.
      float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
      float hi = smoothstep(0.05, 0.9, l);
      c *= mix(vec3(0.92, 1.0, 1.08), vec3(1.07, 1.0, 0.9), hi);
      // A touch more contrast in the mids and a little extra saturation.
      c = mix(vec3(l), c, 1.08);
      c = max(c, 0.0);
      // Hurt: drain the colour and push red.
      c = mix(c, vec3(l * 1.2, l * 0.35, l * 0.3), uHurt * 0.55);
      // Slow motion: cooler, less colour, darker edges.
      c = mix(c, vec3(l * 0.9, l * 0.98, l * 1.12), uSlow * 0.45);
      c *= 1.0 - uSlow * smoothstep(0.08, 0.5, r2) * 0.7;
      // Cutscenes: a gentle lens falloff and a little more contrast, like a graded film shot.
      c *= 1.0 - uCine * smoothstep(0.12, 0.62, r2) * 0.45;
      c = mix(c, c * c * (3.0 - 2.0 * clamp(c, 0.0, 1.0)) * 1.05, uCine * 0.25);
      gl_FragColor = vec4(c, 1.0);
    }`,
};

export class Post {
  constructor(renderer, gfx = 'high') {
    this.renderer = renderer;
    this.gfx = gfx;
    const size = renderer.getDrawingBufferSize(new THREE.Vector2());
    const rt = new THREE.WebGLRenderTarget(size.x, size.y, { type: THREE.HalfFloatType, samples: renderer.capabilities.isWebGL2 ? 4 : 0 });
    this.composer = new EffectComposer(renderer, rt);
    this.world = new RenderPass(null, null);
    this.gun = new RenderPass(null, null);
    this.gun.clear = false;
    this.gun.clearDepth = true;
    this.bloom = new UnrealBloomPass(new THREE.Vector2(size.x, size.y), 0.55, 0.45, 0.92);
    this.grade = new ShaderPass(GradeShader);
    this.clean = new ShaderPass(CleanShader);
    this.composer.addPass(this.world);
    this.composer.addPass(this.gun);
    this.composer.addPass(this.clean);
    this.composer.addPass(this.bloom);
    this.composer.addPass(this.grade);
    this.composer.addPass(new OutputPass());
  }

  setSize(w, h) {
    this.composer.setPixelRatio(this.renderer.getPixelRatio());
    this.composer.setSize(w, h);
  }

  // Ultra adds ambient occlusion: soft contact shadows where walls meet floors and around props.
  ensureAO(scene, camera) {
    if (this.gfx !== 'ultra') { if (this.ao) this.ao.enabled = false; return; }
    if (!this.ao || this.ao.scene !== scene) {
      if (this.ao) { this.composer.removePass(this.ao); this.ao.dispose(); }
      const size = this.renderer.getDrawingBufferSize(new THREE.Vector2());
      this.ao = new GTAOPass(scene, camera, size.x, size.y);
      this.ao.updateGtaoMaterial({ radius: 0.8, distanceExponent: 1.6, thickness: 1.5, scale: 1.1, samples: 12 });
      this.ao.updatePdMaterial({ lumaPhi: 10, depthPhi: 2, normalPhi: 3, radius: 6, rings: 2, samples: 12 });
      this.ao.blendIntensity = 1.0;
      this.composer.insertPass(this.ao, 1);
    }
    this.ao.enabled = true;
    this.ao.camera = camera;
  }

  // Cutscenes get a lens: depth of field pulled to whatever the shot is framing.
  ensureDOF(scene, camera, cine) {
    const on = !!(cine && cine.dof > 0.02);
    if (!on) { if (this.bokeh) this.bokeh.enabled = false; return; }
    if (!this.bokeh) {
      this.bokeh = new BokehPass(scene, camera, { focus: 10, aperture: 0.0025, maxblur: 0.006 });
      this.composer.insertPass(this.bokeh, this.composer.passes.indexOf(this.clean));
    }
    const b = this.bokeh;
    b.enabled = true;
    b.scene = scene; b.camera = camera;
    b.uniforms.focus.value = cine.focus;
    b.uniforms.aperture.value = 0.0025 * cine.dof;
    b.uniforms.maxblur.value = 0.0065 * cine.dof;
  }

  setGfx(g) { this.gfx = g; }

  render(scene, camera, gunScene, gunCamera, showGun, hurt = 0, slow = 0, cine = null) {
    this.ensureAO(scene, camera);
    this.ensureDOF(scene, camera, cine);
    this.grade.uniforms.uCine.value = cine ? 1 : 0;
    this.world.scene = scene; this.world.camera = camera;
    this.gun.scene = gunScene; this.gun.camera = gunCamera;
    this.gun.enabled = showGun;
    this.grade.uniforms.uHurt.value = hurt;
    this.grade.uniforms.uSlow.value = slow;
    this.composer.render();
  }
}
