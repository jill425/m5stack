// 打檔賽車的 iPad 畫面。遊戲在 Core2 執行，這裡只負責畫圖和聲音。
import * as THREE from '/three.module.min.js';
import { $, clamp, show, lerp, ease, canvasTex, speckle, merged, cone, cyl, box, fmt, setT } from '/core.js';
import { car, tone, say } from '/sound.js';
const F = { BRAKE: 1, THR: 2, LIM: 4, SKID: 8, OFF: 16, SWEET: 32, BOOST: 64, LIMP: 128 };
const EV = { SHIFT: 1, PERFECT: 2, OVERREV: 4, NL: 8, NR: 16, LIGHT: 32, GO: 64, FINISH: 128, SPLIT: 256, BLOWN: 512, FALSE: 1024 };
const M = { RACE: 2, PAUSED: 3, RESULT: 4 };
const SEG = 5, HALF = 3.2, ROWS = 96, BACK = 4;
const TOP = [0, 55, 85, 115, 150, 185, 220];

const THEME = [
  { sky: ['#3f8fe0', '#bfe0f5'], fog: 0xbfdcec, near: 60, far: 430, ground: '#4d8a35', ground2: '#6aa548', road: '#8b7355', edge: '#6d5a40', line: false, hill: ['#5d8a86', '#3f6f4f'], prop: 'pine' },
  { sky: ['#e8894a', '#ffe0a6'], fog: 0xf6cf98, near: 60, far: 430, ground: '#d9a662', ground2: '#e6bb7c', road: '#b37a48', edge: '#96602f', line: false, hill: ['#c98254', '#a75c38'], prop: 'cactus' },
  { sky: ['#8fb4de', '#e9f0fa'], fog: 0xe3ebf6, near: 25, far: 250, ground: '#eef3fb', ground2: '#dbe5f4', road: '#b7c8dc', edge: '#f7faff', line: false, hill: ['#c3d3ea', '#a9bedb'], prop: 'snowpine' },
  { sky: ['#02030a', '#10183a'], fog: 0x05070f, near: 7, far: 95, ground: '#33482f', ground2: '#3f5638', road: '#77777f', edge: '#5c5c60', line: true, hill: ['#0d1430', '#090e22'], prop: 'pine' },
];

// ---------------------------------------------------------------- Core2 的狀態
let S = { m: 0, st: 0, h: 1, ph: 0, p: 0, x: 0, v: 0, g: 0, r: .1, e: 100, t: 0, s: 0, sx: 0, sy: 0, f: 0, ev: 0, l: 0, pf: 0, sk: 0, md: 0, b: 0, nb: 0, q: 0, vo: 6, d: 0, hd: 0, msg: '' };
let linked = false, track = null, trackId = -1, loading = -1;
const view = { p: 0, x: 0, v: 0, r: .1, s: 0, at: 0, t: 0, heading: 0 };
async function loadTrack(id) {
  if (loading === id) return;
  loading = id;
  try {
    const t = await (await fetch('/track?s=' + id)).json();
    if (loading !== id) return;
    t.curve = t.curve.map(v => v / 1000); t.hy = t.hy.map(v => v / 100);
    t.yaw = [0]; for (let i = 0; i < t.n; i++) t.yaw.push(t.yaw[i] + t.curve[i]);
    track = t; trackId = id; loading = -1;
    setTheme(id);
  } catch { setTimeout(() => { if (loading === id) loading = -1; }, 800); }
}

export function state(d0) {
  const old = S, d = S = { ...S, ...d0 }; view.at = performance.now();
  if (d.st !== trackId) loadTrack(d.st);
  if (d.p < old.p - 5 || d.st !== old.st || (d.m === M.RACE && old.m !== M.RACE && old.m !== M.PAUSED)) { view.p = d.p; view.x = d.x; }
  if (d.g !== old.g) { if (d.g > old.g && old.g > 0) car.up++; else if (d.g > 0 && d.g < old.g) car.down++; }
  if (d.ev) events(d.ev);
}
const nextCorner = p => track && track.co.find(c => c[1] * SEG > p);
const ZH = ['', '一', '二', '三', '四', '五', '六'];
function events(e) {
  if (e & EV.LIGHT) tone(440, 180);
  if (e & EV.GO) tone(880, 500);
  if (e & (EV.NL | EV.NR)) {
    const c = nextCorner(S.p), left = !!(e & EV.NL);
    if (!c || !say(`${left ? '左' : '右'}，${ZH[c[3]]}檔`, `${left ? 'left' : 'right'} ${c[3]}`)) tone(left ? 740 : 1480, 100, .18, 'triangle');
  }
  if (e & EV.SPLIT) tone(1760, 130, .15, 'triangle');
  if (e & EV.FINISH) { [784, 988, 1175, 1568].forEach((f, i) => tone(f, 170, .18, 'triangle', i * .13)); if (S.md) say(`${['', '銅', '銀', '金'][S.md]}牌`, `${['', 'bronze', 'silver', 'gold'][S.md]} medal`); }
  if (e & (EV.OVERREV | EV.BLOWN)) { tone(82, 380, .35, 'sawtooth'); shake = 1; }
  if (e & EV.FALSE) tone(150, 400);
  if (e & EV.PERFECT) { tone(1319, 90, .14, 'triangle'); tone(1976, 140, .14, 'triangle', .07); }
}

// ---------------------------------------------------------------- 3D
export const scene = new THREE.Scene(), cam = new THREE.PerspectiveCamera(62, 1, .2, 900);
scene.fog = new THREE.Fog(0xffffff, 50, 400);
const sun = new THREE.DirectionalLight(0xffffff, 2.2), amb = new THREE.HemisphereLight(0xffffff, 0x667755, 1.5);
sun.position.set(-4, 8, 5); scene.add(sun, amb);
// ---- 地面和道路：每一格依照目前的位置重新排列 ----
const GX = [-150, -70, -26, -10, -4.4, 4.4, 10, 26, 70, 150], NG = GX.length, N = ROWS + BACK;
function strip(cols) {
  const g = new THREE.BufferGeometry(), idx = [];
  g.setAttribute('position', new THREE.BufferAttribute(new Float32Array(N * cols * 3), 3).setUsage(THREE.DynamicDrawUsage));
  g.setAttribute('uv', new THREE.BufferAttribute(new Float32Array(N * cols * 2), 2).setUsage(THREE.DynamicDrawUsage));
  g.setAttribute('color', new THREE.BufferAttribute(new Float32Array(N * cols * 3).fill(1), 3).setUsage(THREE.DynamicDrawUsage));
  for (let r = 0; r < N - 1; r++) for (let c = 0; c < cols - 1; c++) { const a = r * cols + c; idx.push(a, a + 1, a + cols, a + 1, a + cols + 1, a + cols); }
  g.setIndex(idx);
  return g;
}
const groundM = new THREE.Mesh(strip(NG), new THREE.MeshBasicMaterial({ vertexColors: true, side: THREE.DoubleSide }));
const roadM = new THREE.Mesh(strip(2), new THREE.MeshBasicMaterial({ transparent: true, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2 }));
groundM.frustumCulled = roadM.frustumCulled = false; roadM.renderOrder = 1;
scene.add(groundM, roadM);

// ---- 遠山 ----
const hills = new THREE.Mesh(new THREE.CylinderGeometry(600, 600, 150, 48, 1, true), new THREE.MeshBasicMaterial({ transparent: true, side: THREE.BackSide, fog: false, depthWrite: false }));
hills.renderOrder = -1; scene.add(hills);

// ---- 路邊的東西 ----
const PROPS = {
  pine: merged([[cyl(.22, 1.4), '#5b4028', 0, .7], [cone(1.9, 2.8), '#1f5a30', 0, 2.4], [cone(1.5, 2.5), '#276b39', 0, 4], [cone(1, 2.2), '#318046', 0, 5.6]]),
  snowpine: merged([[cyl(.22, 1.4), '#5b4a3c', 0, .7], [cone(1.9, 2.8), '#3d6a63', 0, 2.4], [cone(1.5, 2.5), '#a9c4d2', 0, 4], [cone(1, 2.2), '#f4f8ff', 0, 5.6]]),
  cactus: merged([[cyl(.38, 4), '#3f7a45', 0, 2], [box(1.9, .42, .42), '#3f7a45', 0, 2], [cyl(.24, 1.5), '#4b8a50', -.95, 2.7], [cyl(.24, 1.1), '#4b8a50', .95, 2.5]]),
};
const propMat = new THREE.MeshLambertMaterial({ vertexColors: true }), MAXP = 420, props = {};
for (const k in PROPS) { const m = props[k] = new THREE.InstancedMesh(PROPS[k], propMat, MAXP); m.frustumCulled = false; m.count = 0; scene.add(m); }
const rockG = new THREE.DodecahedronGeometry(1, 0), rocks = new THREE.InstancedMesh(rockG, new THREE.MeshLambertMaterial({ color: 0x8c8478, flatShading: true }), 160);
rocks.frustumCulled = false; scene.add(rocks);

// ---- 彎道的牌子 ----
const arrowTex = d => canvasTex(128, 96, (g, w, h) => {
  g.fillStyle = '#e02c1c'; g.fillRect(0, 0, w, h); g.strokeStyle = '#fff'; g.lineWidth = 16; g.lineJoin = 'miter';
  for (const o of [-22, 22]) { g.beginPath(); g.moveTo(64 + o - d * 14, 16); g.lineTo(64 + o + d * 14, 48); g.lineTo(64 + o - d * 14, 80); g.stroke(); }
}, false);
const signG = new THREE.PlaneGeometry(2.1, 1.5), signs = {};
for (const d of [-1, 1]) { const m = signs[d] = new THREE.InstancedMesh(signG, new THREE.MeshBasicMaterial({ map: arrowTex(d) }), 60); m.frustumCulled = false; scene.add(m); }

// ---- 分段點和終點的門 ----
const gates = [0, 1, 2, 3].map(i => {
  const g = new THREE.Group(), last = i === 3, c = last ? '#e02c1c' : '#1c6fe0';
  const tex = canvasTex(512, 64, (x, w, h) => {
    x.fillStyle = c; x.fillRect(0, 0, w, h);
    if (last) for (let k = 0; k < 32; k++) for (const r of [0, 1]) if ((k + r) % 2) { x.fillStyle = '#fff'; x.fillRect(k * 16, r ? 50 : 0, 16, 14); }
    x.fillStyle = '#fff'; x.font = '900 34px sans-serif'; x.textAlign = 'center'; x.textBaseline = 'middle'; x.fillText(last ? 'FINISH' : `SPLIT ${i + 1}`, w / 2, h / 2 + 1);
  }, false);
  const b = new THREE.Mesh(new THREE.PlaneGeometry(11, 1.4), new THREE.MeshBasicMaterial({ map: tex, side: THREE.DoubleSide })); b.position.y = 5.4;
  const m = new THREE.MeshLambertMaterial({ color: c });
  for (const s of [-1, 1]) { const p = new THREE.Mesh(box(.4, 6.1, .4), m); p.position.set(s * 5.6, 3, 0); g.add(p); }
  g.add(b); scene.add(g); return g;
});

// ---- 車子 ----
const carG = new THREE.Group(), body = new THREE.Group(); scene.add(carG); carG.add(body);
const lam = (c, o = {}) => new THREE.MeshPhongMaterial({ color: c, shininess: 70, ...o });
const add = (g, m, x, y, z, p = body) => { const o = new THREE.Mesh(g, m); o.position.set(x, y, z); p.add(o); return o; };
function prism(w, wTop, h, l, lTop, zTop) {      // 上面比較窄的方塊
  const g = box(w, h, l), p = g.attributes.position;
  for (let i = 0; i < p.count; i++) if (p.getY(i) > 0) { p.setX(i, p.getX(i) * wTop / w); p.setZ(i, p.getZ(i) * lTop / l + zTop); }
  const f = g.toNonIndexed(); f.computeVertexNormals(); return f;
}
const blue = lam(0x1457e6), white = lam(0xf5f5f0), black = lam(0x15171c), glass = lam(0x16222e, { shininess: 140 }), yellow = lam(0xffd21f);
add(prism(1.84, 1.76, .5, 4.0, 3.8, 0), blue, 0, .58, 0);
add(prism(1.5, 1.18, .5, 2.3, 1.35, .1), glass, 0, 1.06, .25);
add(prism(1.2, 1.14, .06, 1.38, 1.3, 0), blue, 0, 1.33, .34);
add(box(.34, .02, 1.36), white, 0, 1.37, .34); add(box(.34, .02, 1.05), white, 0, .845, -1.42);
add(box(1.9, .16, .22), black, 0, .36, 1.98); add(box(1.9, .16, .22), black, 0, .36, -1.98);
add(box(1.72, .06, .42), yellow, 0, 1.36, 1.92); for (const s of [-1, 1]) { add(box(.06, .52, .3), black, s * .62, 1.08, 1.88); add(box(.06, .2, .46), yellow, s * .86, 1.36, 1.92); }
add(box(.52, .16, .03), white, 0, .55, 2.01);
for (const s of [-1, 1]) for (const z of [-1.28, 1.28]) add(box(.12, .2, .86), blue, s * .9, .72, z);
add(cyl(.06, .3).rotateX(Math.PI / 2), black, -.55, .3, 2.08);
const brakeM = new THREE.MeshBasicMaterial({ color: 0x7a0a08 });
for (const s of [-1, 1]) { add(box(.4, .14, .04), brakeM, s * .68, .66, 2.0); add(box(.36, .16, .05), new THREE.MeshBasicMaterial({ color: 0xfff6d8 }), s * .66, .62, -2.0); }
const wheels = [], tyreG = cyl(.34, .26).rotateZ(Math.PI / 2);
const tyre16 = new THREE.CylinderGeometry(.34, .34, .26, 16).rotateZ(Math.PI / 2);
for (const s of [-1, 1]) for (const z of [-1.28, 1.28]) {
  const h = new THREE.Group(); h.position.set(s * .84, .34, z); carG.add(h);
  const w = new THREE.Group(); h.add(w); add(tyre16, black, 0, 0, 0, w); add(box(.28, .42, .1), yellow, 0, 0, 0, w); add(box(.28, .1, .42), yellow, 0, 0, 0, w);
  wheels.push({ h, w, front: z < 0 });
}
const flame = add(new THREE.ConeGeometry(.13, .8, 7).rotateX(Math.PI / 2), new THREE.MeshBasicMaterial({ color: 0xffb53a, transparent: true, blending: THREE.AdditiveBlending, fog: false }), -.55, .3, 2.6);
const blob = new THREE.Mesh(new THREE.PlaneGeometry(2.9, 5).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ transparent: true, depthWrite: false, map: canvasTex(64, 64, g => { const r = g.createRadialGradient(32, 32, 6, 32, 32, 32); r.addColorStop(0, 'rgba(0,0,0,.65)'); r.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = r; g.fillRect(0, 0, 64, 64); }, false) }));
blob.position.y = .05; blob.renderOrder = 2; carG.add(blob);
const beam = new THREE.Mesh(new THREE.PlaneGeometry(13, 34).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ transparent: true, depthWrite: false, depthTest: false, blending: THREE.AdditiveBlending, fog: false, opacity: .34,
  map: canvasTex(128, 256, (g, w, h) => { for (const s of [44, 84]) { const r = g.createRadialGradient(s, h * .72, 4, s, h * .55, h * .5); r.addColorStop(0, 'rgba(255,244,205,.9)'); r.addColorStop(1, 'rgba(255,244,205,0)'); g.fillStyle = r; g.beginPath(); g.moveTo(s, h); g.lineTo(s - 60, 0); g.lineTo(s + 60, 0); g.fill(); } }, false) }));
beam.position.set(0, .06, -19); beam.renderOrder = 2; carG.add(beam);

// ---- 沙塵和下雪 ----
const NP = 260, ps = Array.from({ length: NP }, () => ({ life: 0 })), pG = new THREE.BufferGeometry(), softTex = canvasTex(32, 32, g => { const r = g.createRadialGradient(16, 16, 1, 16, 16, 16); r.addColorStop(0, 'rgba(255,255,255,.8)'); r.addColorStop(1, 'rgba(255,255,255,0)'); g.fillStyle = r; g.fillRect(0, 0, 32, 32); }, false);
pG.setAttribute('position', new THREE.BufferAttribute(new Float32Array(NP * 3), 3).setUsage(THREE.DynamicDrawUsage));
const dustM = new THREE.PointsMaterial({ size: 1.5, map: softTex, transparent: true, depthWrite: false, opacity: .5 }), dust = new THREE.Points(pG, dustM);
dust.frustumCulled = false; dust.renderOrder = 3; scene.add(dust);
let pi = 0;
function puff(x, y, z, v) { const p = ps[pi = (pi + 1) % NP]; p.x = x + (Math.random() - .5) * .4; p.y = y + .1; p.z = z; p.vx = (Math.random() - .5) * 2.4; p.vy = .6 + Math.random() * 1.8; p.vz = v * .75; p.life = .5 + Math.random() * .6; }
const NS = 700, snowG = new THREE.BufferGeometry(), sp = new Float32Array(NS * 3); for (let i = 0; i < NS; i++) { sp[i * 3] = (Math.random() - .5) * 44; sp[i * 3 + 1] = Math.random() * 16; sp[i * 3 + 2] = -Math.random() * 50; }
snowG.setAttribute('position', new THREE.BufferAttribute(sp, 3)); const snow = new THREE.Points(snowG, new THREE.PointsMaterial({ size: .16, map: softTex, color: 0xffffff, transparent: true, depthWrite: false, fog: false })); snow.frustumCulled = false; scene.add(snow);

// ---- 換賽道的顏色 ----
const old = [];
function setTheme(id) {
  const T = THEME[id]; old.splice(0).forEach(t => t.dispose());
  const keep = t => (old.push(t), t);
  scene.background = keep(canvasTex(4, 256, (g, w, h) => { const l = g.createLinearGradient(0, 0, 0, h * .56); l.addColorStop(0, T.sky[0]); l.addColorStop(1, T.sky[1]); g.fillStyle = l; g.fillRect(0, 0, w, h); }, false));
  scene.fog.color.set(T.fog); scene.fog.near = T.near; scene.fog.far = T.far;
  groundM.material.map = keep(canvasTex(256, 256, (g, w, h) => { g.fillStyle = T.ground; g.fillRect(0, 0, w, h); speckle(g, w, h, 1500, [T.ground2, T.ground, T.ground2, 'rgba(0,0,0,.10)'], 5); }));
  roadM.material.map = keep(canvasTex(256, 512, (g, w, h) => {     // 寬 8.8 公尺，長 20 公尺。路面在中間。
    const a = w * (4.4 - HALF) / 8.8, rw = w - 2 * a;
    for (let i = 0; i < 900; i++) { const s = Math.random() < .5, x = Math.random() * a * (.4 + Math.random() * .6); g.fillStyle = T.edge; g.globalAlpha = .55; g.fillRect(s ? a - x : w - a + x - 6, Math.random() * h, 7, 5); }
    g.globalAlpha = 1; g.fillStyle = T.road; g.fillRect(a, 0, rw, h);
    for (let i = 0; i < 2600; i++) { g.fillStyle = i % 2 ? 'rgba(255,255,255,.10)' : 'rgba(0,0,0,.13)'; const s = 1 + Math.random() * 3; g.fillRect(a + Math.random() * (rw - 3), Math.random() * h, s, s * 2); }
    if (!T.line) for (const c of [.3, .7]) { g.fillStyle = 'rgba(0,0,0,.13)'; g.fillRect(a + rw * c - 13, 0, 26, h); }
    else { g.fillStyle = '#f4f0dc'; g.fillRect(a + 5, 0, 5, h); g.fillRect(w - a - 10, 0, 5, h); g.fillStyle = '#ffd21f'; g.fillRect(w / 2 - 3, 0, 6, h * .25); g.fillRect(w / 2 - 3, h * .5, 6, h * .25); }
    for (let y = 0; y < h; y += h / 4) for (const x of [a - 3, w - a - 3]) { g.fillStyle = id === 2 ? '#e02c1c' : '#f7f7f2'; g.fillRect(x, y, 7, h / 8); }
  }));
  hills.material.map = keep(canvasTex(2048, 256, (g, w, h) => {
    for (const [k, c, base, amp] of [[0, T.hill[0], 120, 90], [1, T.hill[1], 178, 55]]) {
      g.fillStyle = c; g.beginPath(); g.moveTo(0, h);
      for (let x = 0; x <= w; x += 8) { const t = x / w * 6.28318; g.lineTo(x, base - amp * (.5 * Math.abs(Math.sin(t * (5 + k * 4))) + .3 * Math.abs(Math.sin(t * (11 + k * 5) + 1)) + .2 * Math.sin(t * 23))); }
      g.lineTo(w, h); g.fill();
    }
    if (id === 3) { g.fillStyle = '#fff'; for (let i = 0; i < 160; i++) g.fillRect(Math.random() * w, Math.random() * 40, 2, 2); }
  }));
  hills.material.map.wrapT = THREE.ClampToEdgeWrapping;      // 不然天空會有細線
  for (const m of [groundM, roadM, hills]) m.material.needsUpdate = true;
  for (const k in props) props[k].visible = k === T.prop;
  snow.visible = id === 2; beam.visible = id === 3;
  sun.intensity = id === 3 ? .5 : 2.2; amb.intensity = id === 3 ? 1.1 : 1.5;
  dustM.color.set([0xb8a482, 0xe0b880, 0xffffff, 0x8a8a92][id]);
}

// ---- 每一格更新道路 ----
const hash = i => { let h = Math.imul(i ^ 0x5bd1e995, 2654435761); h ^= h >>> 15; h = Math.imul(h, 2246822519); return (h ^ h >>> 13) >>> 0; };
const bank = (i, k) => Math.sin(i * .043 + k * 2.1) * .5 + Math.sin(i * .017 + k * 4.4) * .5;
const row = Array.from({ length: N }, () => ({ i: 0, x: 0, y: 0, z: 0 })), mat4 = new THREE.Matrix4(), Q = new THREE.Quaternion(), P3 = new THREE.Vector3(), S3 = new THREE.Vector3(), UP = new THREE.Vector3(0, 1, 0);
const cAt = i => track.curve[clamp(i, 0, track.n - 1)] || 0;
const hAt = i => i >= track.n ? track.hy[track.n - 1] : track.hy[Math.max(0, i)];
function place(m, k, x, y, z, s, ry = 0, sy = s) { P3.set(x, y, z); S3.set(s, sy, s); Q.setFromAxisAngle(UP, ry); m.setMatrixAt(k, mat4.compose(P3, Q, S3)); }
function updateWorld(p) {
  const base = Math.floor(p / SEG), f = p / SEG - base, y0 = lerp(hAt(base), hAt(base + 1), f);
  // 和 Core2 相同的算法：每一段累加彎度
  let x = 0, dx = -cAt(base) * f;
  const start = -dx * 0;
  row[BACK].x = start;
  for (let k = 0; k + BACK < N - 1; k++) { x += dx; dx += cAt(base + k); row[BACK + k + 1].x = x + dx * 0; }
  { let bx = 0, bd = -cAt(base) * f; for (let k = 1; k <= BACK; k++) { bd -= cAt(base - k); bx -= bd; row[BACK - k].x = bx; } }
  const gp = groundM.geometry.attributes, rp = roadM.geometry.attributes;
  for (let r = 0; r < N; r++) {
    const o = row[r]; o.i = base + r - BACK; o.y = hAt(o.i) - y0; o.z = -(o.i * SEG - p);
    // 道路在車子的位置要剛好通過中間
    for (let c = 0; c < NG; c++) {
      const j = r * NG + c, g = GX[c], a = Math.abs(g), k = g < 0 ? 0 : 1;
      const b = bank(o.i, k), up = a < 5 ? -.04 : a < 12 ? -.25 + b * .35 : a < 30 ? 1 + b * 2 : a < 100 ? 6 + b * 7 : 15 + b * 12;
      gp.position.array[j * 3] = o.x + g; gp.position.array[j * 3 + 1] = o.y + up; gp.position.array[j * 3 + 2] = o.z;
      gp.uv.array[j * 2] = g / 14; gp.uv.array[j * 2 + 1] = (o.i % 112) * SEG / 14 + (r && o.i % 112 < row[0].i % 112 ? 40 : 0);
      const sh = clamp(1 + (hAt(o.i + 1) - hAt(o.i)) * .28 + b * (a > 9 ? .10 : 0), .7, 1.15);
      gp.color.array[j * 3] = gp.color.array[j * 3 + 1] = gp.color.array[j * 3 + 2] = sh;
    }
    for (let c = 0; c < 2; c++) {
      const j = r * 2 + c;
      rp.position.array[j * 3] = o.x + (c ? 4.4 : -4.4); rp.position.array[j * 3 + 1] = o.y + .02; rp.position.array[j * 3 + 2] = o.z;
      rp.uv.array[j * 2] = c; rp.uv.array[j * 2 + 1] = o.i * SEG / 20 - Math.floor(base / 4) + 2;
    }
  }
  for (const a of [gp.position, gp.uv, gp.color, rp.position, rp.uv]) a.needsUpdate = true;

  const T = THEME[trackId], pm = props[T.prop]; let np = 0, nr = 0;
  for (let r = 0; r < N; r++) {
    const o = row[r];
    for (const s of [-1, 1]) for (let q = 0; q < 3; q++) {
      const h = hash(o.i * 6 + q * 2 + (s > 0 ? 1 : 0) + trackId * 9973);
      if (h % 100 > (T.prop === 'cactus' ? 16 : 44)) continue;
      const u = (h >>> 8) % 1000 / 1000, d = q === 0 ? 6.2 + u * 5 : 11 + u * 42, b = bank(o.i, s > 0 ? 1 : 0);
      const y = d < 10 ? lerp(-.04, -.25 + b * .35, (d - 4.4) / 5.6) : d < 26 ? lerp(-.25 + b * .35, 1 + b * 2, (d - 10) / 16) : lerp(1 + b * 2, 6 + b * 7, (d - 26) / 44), z = o.z - u * 3;
      if (h % 9 === 0 && nr < 160) place(rocks, nr++, o.x + s * d, o.y + y + .15, z, .5 + u * .9, u * 6, .4 + u * .5);
      else if (np < MAXP) place(pm, np++, o.x + s * d, o.y + y - .1, z, .75 + (h >>> 18) % 100 / 160, u * 6);
    }
  }
  pm.count = np; rocks.count = nr; pm.instanceMatrix.needsUpdate = rocks.instanceMatrix.needsUpdate = true;
  const n = { '-1': 0, 1: 0 };
  for (const [a, b, d] of track.co) for (let i = a; i < b; i += 2) { const r = i - base + BACK; if (r < 1 || r >= N || n[d] >= 60) continue; const o = row[r]; place(signs[d], n[d]++, o.x - d * 5.4, o.y + 1.15, o.z, 1); }
  for (const d of [-1, 1]) { signs[d].count = n[d]; signs[d].instanceMatrix.needsUpdate = true; }
  gates.forEach((g, k) => { const at = track.len * (k + 1) / 4 / SEG, r = at - base + BACK, i = Math.floor(r); g.visible = i >= 0 && i < N - 1; if (g.visible) { const t = r - i; g.position.set(lerp(row[i].x, row[i + 1].x, t), lerp(row[i].y, row[i + 1].y, t), lerp(row[i].z, row[i + 1].z, t)); } });
  return { slope: (hAt(base + 1) - hAt(base)) / SEG, base, f };
}

// ---------------------------------------------------------------- 儀表板
const dg = $('dash').getContext('2d'), gg = $('gate').getContext('2d');
function drawDash() {
  const g = dg, c = 280, A0 = Math.PI * .75, A = r => A0 + clamp(r, 0, 1.02) * Math.PI * 1.45, R = 238;
  g.clearRect(0, 0, 560, 560); g.lineCap = 'butt';
  g.fillStyle = 'rgba(5,7,12,.72)'; g.beginPath(); g.arc(c, c, 272, 0, 7); g.fill();
  const arc = (a, b, col, w = 26) => { g.strokeStyle = col; g.lineWidth = w; g.beginPath(); g.arc(c, c, R, A(a), A(b)); g.stroke(); };
  arc(0, 1, 'rgba(255,255,255,.14)'); arc(.84, .985, 'rgba(41,182,255,.55)'); arc(.985, 1.02, '#ff2a1f');
  const sweet = S.h !== 2 && S.f & F.SWEET, lim = S.f & F.LIM, col = lim ? '#ff2a1f' : sweet ? '#29b6ff' : view.r > .6 ? '#ffd21f' : '#fff';
  arc(0, view.r, col);
  g.fillStyle = '#c9d0dd'; g.font = '600 26px -apple-system,sans-serif'; g.textAlign = 'center'; g.textBaseline = 'middle';
  for (let i = 0; i <= 8; i++) { const a = A(i / 8); g.fillText(i, c + Math.cos(a) * 196, c + Math.sin(a) * 196); }
  g.fillStyle = col; g.font = '900 190px -apple-system,sans-serif'; g.fillText(S.g || 'N', c, c - 6);
  g.fillStyle = '#fff'; g.font = '800 66px -apple-system,sans-serif'; g.fillText(Math.round(view.v * 3.6), c, 432);
  g.fillStyle = '#aeb6c6'; g.font = '600 24px -apple-system,sans-serif'; g.fillText('km/h', c, 482);
  g.fillStyle = 'rgba(255,255,255,.16)'; g.fillRect(200, 508, 160, 12); g.fillStyle = S.f & F.LIMP ? '#ff2a1f' : S.e < 40 ? '#ffd21f' : '#35e06a'; g.fillRect(200, 508, 1.6 * S.e, 12);
}
function drawGate() {
  const g = gg, cx = 180, cy = 150, dx = 100, dy = 88;
  g.clearRect(0, 0, 360, 300); g.fillStyle = 'rgba(5,7,12,.72)'; g.beginPath(); g.roundRect ? g.roundRect(0, 0, 360, 300, 36) : g.rect(0, 0, 360, 300); g.fill();
  g.strokeStyle = 'rgba(255,255,255,.35)'; g.lineWidth = 12; g.lineCap = 'round'; g.textAlign = 'center'; g.textBaseline = 'middle';
  g.beginPath();
  if (S.h) { g.moveTo(cx - dx, cy); g.lineTo(cx + dx, cy); for (const i of [-1, 0, 1]) { g.moveTo(cx + i * dx, cy - dy); g.lineTo(cx + i * dx, cy + dy); } } else { g.moveTo(cx, cy - dy); g.lineTo(cx, cy + dy); }
  g.stroke();
  const knob = (x, y, t, on) => { g.fillStyle = on ? '#ffd21f' : '#1b2130'; g.beginPath(); g.arc(x, y, 32, 0, 7); g.fill(); g.fillStyle = on ? '#111' : '#fff'; g.font = '800 38px -apple-system,sans-serif'; g.fillText(t, x, y + 2); };
  if (S.h) for (let k = 1; k <= 6; k++) knob(cx + ((k - 1 >> 1) - 1) * dx, cy + (k & 1 ? -dy : dy), k, S.g === k); else { knob(cx, cy - dy, '+', S.sy < -.5); knob(cx, cy + dy, '−', S.sy > .5); }
  g.fillStyle = '#ff3b2a'; g.beginPath(); g.arc(cx + S.sx * dx * 1.2, cy + S.sy * dy, 17, 0, 7); g.fill();
}
const MSG = { 'GO!': '出發！', PERFECT: '完美換檔', 'TOO EARLY': '換太早', 'TOO LATE': '換太晚', 'OVER-REV!': '降太多檔！', 'GOOD DOWNSHIFT': '漂亮降檔', 'PERFECT START': '完美起跑', 'FALSE START': '偷跑！', 'ENGINE HOT': '引擎過熱！' };
function drawHud() {
  if (S.m === M.RACE || S.m === M.PAUSED) {
    setT($('time'), fmt(Math.max(view.t, .001), 1)); $('bar').firstChild.style.width = track ? clamp(view.p / track.len * 100, 0, 100) + '%' : 0;
    const c = nextCorner(view.p), near = c && S.ph === 1 && c[0] * SEG - view.p < clamp(view.v * 3, 70, 200), n = $('note');
    show(n, near);
    if (near) { const ok = S.g > 0 && S.g <= c[3] && view.v * 3.6 <= TOP[c[3]] * 1.05; n.classList.toggle('r', c[2] > 0); n.classList.toggle('hot', !ok); setT(n.lastElementChild, String(c[3]));
      const bend = [0, 0, 34, 24, 14, 6][c[3]], s = c[2]; $('arrow').setAttribute('d', `M${50 - s * 14} 92 V${40 + bend * .3} Q${50 - s * 14} ${28} ${50 + s * 4} ${28 + bend * .3} L${50 + s * 36} ${28 + bend * .5} M${50 + s * 16} ${8 + bend * .5} L${50 + s * 37} ${28 + bend * .5} L${50 + s * 16} ${48 + bend * .5}`); }
    setT($('msg'), MSG[S.msg] || S.msg); $('msg').className = 'hud' + (/^[PG]/.test(S.msg) ? '' : ' bad');
    setT($('split'), S.hd ? (S.d > 0 ? '+' : '−') + Math.abs(S.d).toFixed(2) : ''); $('split').style.color = S.d > 0 ? '#ff6a2b' : '#35e06a';
    show($('lights'), S.ph === 0); [...$('lights').children].forEach((e, i) => e.classList.toggle('on', i < S.l));
    drawDash(); show($('gate'), S.h !== 2); if (S.h !== 2) drawGate();
  }
}

// ---------------------------------------------------------------- 主迴圈
let shake = 0, idle = 0, camX = 0, roll = 0, yaw = 0, pitch = 0, slopeS = 0;
export function frame(dt, now, isLinked) {
  linked = isLinked;
  const demo = S.m !== M.RACE && S.m !== M.PAUSED && S.m !== M.RESULT, moving = S.m === M.RACE && linked, age = clamp((now - view.at) / 1000, 0, .15);
  if (track && trackId === S.st) {
    if (demo) { idle = (idle + dt * 16) % (track.len - 60); view.p = idle; view.x = lerp(view.x, 0, ease(2, dt)); view.v = 16; view.s = 0; }
    else {
      // Core2 每秒傳大約 40 次。用速度補上中間的位置，畫面才平順。
      view.v += (S.v - view.v) * ease(14, dt);
      const target = S.p + (moving || S.m === M.RESULT ? S.v * age : 0);
      if (moving || S.m === M.RESULT) view.p += view.v * dt;
      view.p += (target - view.p) * ease(9, dt);
      view.x += (S.x - view.x) * ease(16, dt); view.s += (S.s - view.s) * ease(14, dt);
      view.t = S.t + (moving && S.ph === 1 ? age : 0);
    }
    view.r += (S.r - view.r) * ease(26, dt);
    const w = updateWorld(view.p), v = view.v, off = S.f & F.OFF && !demo, skid = S.f & F.SKID && !demo, brake = S.f & F.BRAKE && !demo;
    // 車子
    const cx = view.x * HALF, c = nextCorner(view.p), inC = c && view.p >= c[0] * SEG;
    yaw += (-(view.s * .13) - (inC ? c[2] * (skid ? .3 : .06) : 0) - yaw) * ease(7, dt);
    roll += ((inC ? c[2] * clamp(v / 40, 0, 1) * .07 : 0) + view.s * .025 - roll) * ease(6, dt);
    pitch += ((brake && v > 2 ? .045 : S.f & F.BOOST ? -.05 : S.f & F.THR ? -.018 : 0) - pitch) * ease(8, dt);
    slopeS += (w.slope - slopeS) * ease(9, dt);
    const bump = off && v > 3 ? (Math.random() - .5) * .12 : (Math.random() - .5) * .014 * clamp(v / 40, 0, 1);
    carG.position.set(cx, Math.max(0, -.02) + (off ? .02 : 0), 0); carG.rotation.set(Math.atan(slopeS), yaw, 0, 'YXZ');
    body.position.y = bump; body.rotation.set(-pitch * -1, 0, roll);
    for (const q of wheels) { q.w.rotation.x -= v * dt / .34; if (q.front) q.h.rotation.y = -view.s * .42 - yaw * .5; }
    brakeM.color.set(brake ? 0xff2a1f : 0x7a0a08);
    flame.visible = !!(S.f & F.BOOST) && !demo; flame.scale.setScalar(.7 + Math.random() * .7);
    // 沙塵
    const n = off ? 4 : skid ? 3 : v > 14 && trackId !== 3 ? 1 : 0;
    if (S.m === M.RACE || demo) for (let i = 0; i < n; i++) for (const s of [-1, 1]) puff(cx + s * .8, 0, 2, v);
    const pa = pG.attributes.position; ps.forEach((p, i) => { if (p.life > 0) { p.life -= dt; p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt; pa.setXYZ(i, p.x, p.y, p.z); } else pa.setXYZ(i, 0, -99, 0); }); pa.needsUpdate = true;
    if (snow.visible) { for (let i = 0; i < NS; i++) { sp[i * 3 + 1] -= 3 * dt; sp[i * 3 + 2] += v * dt; if (sp[i * 3 + 1] < -1) sp[i * 3 + 1] += 17; if (sp[i * 3 + 2] > 6) sp[i * 3 + 2] -= 56; } snowG.attributes.position.needsUpdate = true; snow.position.x = camX; }
    // 鏡頭
    shake = Math.max(shake * Math.exp(-4 * dt), off ? clamp(v / 30, 0, .5) : 0, S.f & F.LIM && moving ? .12 : 0);
    camX += (cx * .82 - camX) * ease(9, dt);
    const j = () => (Math.random() - .5) * shake * .22;
    const back = 6.3 + v * .012, h = 2.55;
    cam.position.set(camX + j(), h + back * -slopeS * .9 + j(), back);
    cam.lookAt(lerp(cx, clamp(row[BACK + 6].x, -14, 14), .22), 1.15 + slopeS * 9, -9);
    cam.rotation.z -= view.s * .012 + roll * .25;
    const fov = 60 + clamp(v, 0, 62) * .3 + (S.f & F.BOOST && !demo ? 5 : 0);
    cam.fov += (fov - cam.fov) * ease(4, dt); cam.updateProjectionMatrix();
    const yw = lerp(track.yaw[clamp(w.base, 0, track.n)], track.yaw[clamp(w.base + 1, 0, track.n)], w.f) / SEG;
    hills.position.set(cam.position.x, 40, 0); hills.rotation.y = yw * .8;
    // 聲音
    car.on = S.m === M.RACE && linked; car.rev = S.r; car.speed = S.v; car.throttle = !!(S.f & F.THR); car.limiter = !!(S.f & F.LIM);
    car.skid = !!(S.f & F.SKID); car.gravel = !!(S.f & F.OFF); car.pan = clamp(view.x / 2, -1, 1);
  } else if (trackId !== S.st) loadTrack(S.st);
  drawHud();
}
export const getTrack = () => track && trackId === S.st ? track : null;
export const relink = () => { loading = -1; };
export const dbg = { view };
