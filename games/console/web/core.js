// 共用的小工具
import * as THREE from '/three.module.min.js';
export const $ = id => document.getElementById(id), clamp = (v, a, b) => Math.max(a, Math.min(b, v)), show = (el, on) => el.classList.toggle('hide', !on);
export const lerp = (a, b, t) => a + (b - a) * t, ease = (r, dt) => 1 - Math.exp(-r * dt), rnd = (a, b) => a + Math.random() * (b - a);
export const fmt = (t, d = 2) => t > 0 ? `${Math.floor(t / 60)}:${(t % 60).toFixed(d).padStart(d + 3, '0')}` : '-:--.--';
export const setT = (el, t) => { if (el.textContent !== t) el.textContent = t; };
// 遊戲的事件（賽車有自己的事件）。和 gfx.h 相同
export const EV = { SHOOT: 1, HIT: 2, KILL: 4, HURT: 8, PICK: 16, POWER: 32, LEVEL: 64, OVER: 128, JUMP: 256, SLIDE: 512, MOVE: 1024, BOSS: 2048, WARN: 4096, BIGKILL: 8192 };

export function canvasTex(w, h, paint, repeat = true) {
  const c = document.createElement('canvas'); c.width = w; c.height = h; paint(c.getContext('2d'), w, h);
  const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 8;
  if (repeat) t.wrapS = t.wrapT = THREE.RepeatWrapping;
  return t;
}
export const speckle = (g, w, h, n, cols, max) => { for (let i = 0; i < n; i++) { g.fillStyle = cols[i % cols.length]; const s = 1 + Math.random() * max; g.fillRect(Math.random() * w, Math.random() * h, s, s); } };
export const skyTex = (a, b) => canvasTex(4, 256, (g, w, h) => { const l = g.createLinearGradient(0, 0, 0, h * .6); l.addColorStop(0, a); l.addColorStop(1, b); g.fillStyle = l; g.fillRect(0, 0, w, h); }, false);
export function merged(parts) {            // [geometry, color, x, y, z]
  const pos = [], nor = [], col = [], c = new THREE.Color();
  for (const [g0, color, x = 0, y = 0, z = 0] of parts) {
    const g = g0.toNonIndexed(); g.translate(x, y, z); c.set(color);
    pos.push(...g.attributes.position.array); nor.push(...g.attributes.normal.array);
    for (let i = 0; i < g.attributes.position.count; i++) col.push(c.r, c.g, c.b);
  }
  const o = new THREE.BufferGeometry();
  o.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); o.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3)); o.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
  return o;
}
export const cone = (r, h) => new THREE.ConeGeometry(r, h, 7), cyl = (r, h) => new THREE.CylinderGeometry(r, r, h, 7), box = (x, y, z) => new THREE.BoxGeometry(x, y, z);

export const sph = (r, n = 14) => new THREE.SphereGeometry(r, n, n * .7 | 0);
export const mesh = (g, m, x = 0, y = 0, z = 0, parent = null) => { const o = new THREE.Mesh(g, m); o.position.set(x, y, z); if (parent) parent.add(o); return o; };
export const lam = (c, o = {}) => new THREE.MeshLambertMaterial({ color: c, ...o });

// Core2 每秒傳大約 40 次。這個類別記住每個物件，用速度補上中間的位置，畫面才平順。
// rows：[id, kind, 位置, 其他]。make(kind) 產生模型，gone(it) 在物件消失時呼叫
export class Tracker {
  constructor(scene, make, gone = () => {}) { this.scene = scene; this.make = make; this.gone = gone; this.items = new Map(); this.ms = 0; }
  clear() { for (const it of this.items.values()) this.scene.remove(it.o); this.items.clear(); }
  update(rows, ms) {
    const dt = (ms - this.ms) / 1000; this.ms = ms;
    const seen = new Set();
    for (const [id, kind, pos, data] of rows) {
      seen.add(id);
      let it = this.items.get(id);
      if (it && (it.kind !== kind || pos.some((v, i) => Math.abs(v - it.to[i]) > 12))) { this.scene.remove(it.o); it = null; }
      if (!it) { it = { id, kind, o: this.make(kind, data), to: pos, v: pos.map(() => 0), p: [...pos], born: performance.now() }; this.items.set(id, it); this.scene.add(it.o); }
      else { if (dt > .005 && dt < .3) it.v = pos.map((v, i) => (v - it.to[i]) / dt); it.to = pos; }
      it.data = data;
    }
    for (const [id, it] of this.items) if (!seen.has(id)) { this.items.delete(id); this.scene.remove(it.o); this.gone(it); }
  }
  step(dt, age) {
    for (const it of this.items.values()) for (let i = 0; i < it.p.length; i++) { it.p[i] += it.v[i] * dt; it.p[i] += (it.to[i] + it.v[i] * age - it.p[i]) * ease(18, dt); }
    return this.items.values();
  }
}

// 爆炸、火花、雪花
export class Sparks {
  constructor(scene, n = 500, size = .5, blend = THREE.AdditiveBlending) {
    this.n = n; this.i = 0; this.d = Array.from({ length: n }, () => ({ life: 0 }));
    const g = this.g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(new Float32Array(n * 3).fill(-999), 3)); g.setAttribute('color', new THREE.BufferAttribute(new Float32Array(n * 3), 3));
    const tex = canvasTex(32, 32, c => { const r = c.createRadialGradient(16, 16, 1, 16, 16, 16); r.addColorStop(0, 'rgba(255,255,255,1)'); r.addColorStop(1, 'rgba(255,255,255,0)'); c.fillStyle = r; c.fillRect(0, 0, 32, 32); }, false);
    this.add = blend === THREE.AdditiveBlending;
    const p = new THREE.Points(g, new THREE.PointsMaterial({ size, map: tex, vertexColors: true, transparent: true, depthWrite: false, blending: blend, fog: false })); p.frustumCulled = false; p.renderOrder = 5; scene.add(p);
  }
  burst(x, y, z, n, color, speed = 6, life = .8, grav = 0) {
    const c = new THREE.Color(color);
    for (let k = 0; k < n; k++) { const p = this.d[this.i = (this.i + 1) % this.n], a = Math.random() * 6.283, u = Math.random() * 2 - 1, r = Math.sqrt(1 - u * u), s = speed * (.3 + Math.random());
      Object.assign(p, { x, y, z, vx: Math.cos(a) * r * s, vy: u * s + grav * .25, vz: Math.sin(a) * r * s, life: life * (.5 + Math.random() * .5), max: life, grav, r: c.r, g: c.g, b: c.b }); }
  }
  step(dt, dz = 0) {
    const P = this.g.attributes.position, C = this.g.attributes.color;
    this.d.forEach((p, i) => { if (p.life <= 0) { P.setXYZ(i, 0, -999, 0); return; } p.life -= dt; p.vy -= p.grav * dt; p.x += p.vx * dt; p.y += p.vy * dt; p.z += (p.vz + dz) * dt; P.setXYZ(i, p.x, p.y, p.z); const k = this.add ? Math.max(0, p.life / p.max) : 1; C.setXYZ(i, p.r * k, p.g * k, p.b * k); });
    P.needsUpdate = C.needsUpdate = true;
  }
}
