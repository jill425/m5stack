// 無限跑酷的 3D 畫面
import * as THREE from '/three.module.min.js';
import { clamp, ease, rnd, canvasTex, skyTex, speckle, merged, cone, cyl, box, sph, mesh, lam, Tracker, Sparks, EV } from '/core.js';
export const scene = new THREE.Scene(), cam = new THREE.PerspectiveCamera(60, 1, .1, 300);
const K = { HURDLE: 0, BAR: 1, BLOCK: 2, COIN: 3, SHIELD: 4, MAGNET: 5 }, LANE = 2.2;
const THEME = [
  { sky: ['#3f8fe6', '#cfe9fb'], fog: 0xc3e2f7, ground: '#5fa04a', sun: 2.4, amb: 1.6, city: 0xffffff },
  { sky: ['#5a3b8a', '#ffb070'], fog: 0xf7b080, ground: '#b98a5c', sun: 2.1, amb: 1.4, city: 0xffc9a0 },
  { sky: ['#050818', '#28306a'], fog: 0x1a2250, ground: '#2a3658', sun: .9, amb: 1.7, city: 0x6a78c8 },
  { sky: ['#7fb4e6', '#eef6ff'], fog: 0xdcebf8, ground: '#eef4fb', sun: 2, amb: 1.6, city: 0xdfeaff },
].map(t => ({ ...t, bg: skyTex(...t.sky), g: canvasTex(128, 128, (g, w, h) => { g.fillStyle = t.ground; g.fillRect(0, 0, w, h); speckle(g, w, h, 500, ['rgba(255,255,255,.12)', 'rgba(0,0,0,.12)'], 5); g.fillStyle = 'rgba(0,0,0,.09)'; g.fillRect(0, 0, w, h / 2); }) }));
scene.fog = new THREE.Fog(0xffffff, 35, 98);
const sun = new THREE.DirectionalLight(0xfff2dc, 2.4), amb = new THREE.HemisphereLight(0xffffff, 0x8a8f9c, 1.6); sun.position.set(-6, 12, 8); scene.add(sun, amb);
const ground = mesh(new THREE.PlaneGeometry(160, 130).rotateX(-Math.PI / 2), new THREE.MeshLambertMaterial(), 0, -.03, -50, scene);
const roadT = canvasTex(256, 256, (g, w, h) => {
  g.fillStyle = '#6a6e78'; g.fillRect(0, 0, w, h); speckle(g, w, h, 1800, ['rgba(255,255,255,.08)', 'rgba(0,0,0,.12)'], 3); g.fillStyle = 'rgba(0,0,0,.10)'; g.fillRect(0, 0, w, h / 2);
  g.fillStyle = '#fff'; for (const x of [1 / 3, 2 / 3]) for (const y of [.05, .55]) g.fillRect(w * x - 3, h * y, 6, h * .28); g.fillStyle = '#ffd21f'; g.fillRect(2, 0, 7, h); g.fillRect(w - 9, 0, 7, h);
});
const road = mesh(new THREE.PlaneGeometry(6.9, 130).rotateX(-Math.PI / 2), new THREE.MeshLambertMaterial({ map: roadT }), 0, 0, -50, scene); roadT.repeat.set(1, 13); for (const t of THEME) t.g.repeat.set(16, 13);
for (const s of [-1, 1]) mesh(box(.5, .3, 130), lam(0xd5d8df), s * 3.75, .1, -50, scene);

// ---- 路邊的房子和樹：依照距離重複出現 ----
const vcol = new THREE.MeshLambertMaterial({ vertexColors: true }), winT = canvasTex(128, 256, (g, w, h) => { g.fillStyle = '#fff'; g.fillRect(0, 0, w, h); for (let y = 0; y < 8; y++) for (let x = 0; x < 4; x++) { g.fillStyle = Math.random() < .35 ? '#ffe08a' : '#6f8fb8'; g.fillRect(12 + x * 29, 12 + y * 31, 18, 19); } });
const cityM = [0xf0937a, 0x7ec4c1, 0xf2cf7a, 0xa6a9e0, 0xe8e2d6].map(c => { const m = new THREE.MeshLambertMaterial({ map: winT, color: c }); m.userData.c = new THREE.Color(c); return m; });
const treeG = merged([[cyl(.18, 1.6), '#6b4a2c', 0, .8], [sph(1), '#3f9a4a', 0, 2.3], [sph(.75), '#4fae58', .5, 2.9], [sph(.7), '#358a40', -.45, 2.8]]), lampG = merged([[cyl(.07, 4.4), '#4a505e', 0, 2.2], [box(1.3, .1, .14), '#4a505e', .6, 4.4], [box(.5, .12, .22), '#fff2c0', 1.1, 4.32]]);
const side = [], SPAN = 120;
for (const s of [-1, 1]) {
  for (let i = 0; i < 12; i++) { const w = rnd(6, 9), h = rnd(8, 22), b = mesh(box(w, h, 9), cityM[Math.random() * 5 | 0], s * (12 + w / 2 + rnd(0, 2)), h / 2, 0, scene); side.push([b, i * 10]); }
  for (let i = 0; i < 12; i++) { const o = mesh(i % 3 ? treeG : lampG, vcol, s * (i % 3 ? 6.6 : 4.7), 0, 0, scene); if (!(i % 3)) o.rotation.y = s > 0 ? Math.PI : 0; else o.scale.setScalar(rnd(.8, 1.25)); side.push([o, i * 10 + 4]); }
}

// ---- 障礙和獎勵 ----
const stripe = canvasTex(128, 32, (g, w, h) => { g.fillStyle = '#fff'; g.fillRect(0, 0, w, h); g.fillStyle = '#ff4a1c'; for (let i = -1; i < 5; i++) { g.beginPath(); g.moveTo(i * 32, h); g.lineTo(i * 32 + 16, h); g.lineTo(i * 32 + 32, 0); g.lineTo(i * 32 + 16, 0); g.fill(); } }, false), stripeM = new THREE.MeshLambertMaterial({ map: stripe });
const signM = new THREE.MeshLambertMaterial({ map: canvasTex(256, 128, (g, w, h) => { g.fillStyle = '#ffd21f'; g.fillRect(0, 0, w, h); g.strokeStyle = '#15171c'; g.lineWidth = 10; g.strokeRect(8, 8, w - 16, h - 16); g.fillStyle = '#15171c'; g.beginPath(); g.moveTo(88, 38); g.lineTo(168, 38); g.lineTo(128, 98); g.fill(); }, false) });
const busG = c => merged([[box(2.06, 2.3, 4.4), c, 0, 1.55], [box(2.0, .12, 4.3), '#f4f4f4', 0, 2.78], [box(1.7, .8, .06), '#bfe6ff', 0, 2.05, 2.21], [box(2.1, .55, 3.6), '#bfe6ff', 0, 2.1, -.1], [box(.4, .22, .06), '#ff3322', -.7, .8, 2.21], [box(.4, .22, .06), '#ff3322', .7, .8, 2.21], [cyl(.42, 2.1).rotateZ(Math.PI / 2), '#15171c', 0, .42, 1.4], [cyl(.42, 2.1).rotateZ(Math.PI / 2), '#15171c', 0, .42, -1.4]]);
const buses = ['#e8402c', '#2468d8', '#2a9d5c'].map(busG), postM = lam(0x8a92a4), coinG = new THREE.CylinderGeometry(.32, .32, .09, 20).rotateX(Math.PI / 2), coinM = new THREE.MeshPhongMaterial({ color: 0xffc21f, emissive: 0x6a4200, shininess: 120 });
const bubble = c => new THREE.MeshBasicMaterial({ color: c, transparent: true, opacity: .35, depthWrite: false });
const magG = merged([[new THREE.TorusGeometry(.3, .12, 8, 16, Math.PI), '#e8202c', 0, 0], [box(.24, .3, .24), '#f4f4f4', -.3, -.15], [box(.24, .3, .24), '#f4f4f4', .3, -.15]]), shieldG = merged([[new THREE.OctahedronGeometry(.4, 0), '#29b6ff']]);
function make(k) {
  if (k === K.BLOCK) return mesh(buses[Math.random() * 3 | 0], vcol);
  if (k === K.COIN) return mesh(coinG, coinM);
  const g = new THREE.Group();
  if (k === K.HURDLE) { mesh(box(2.0, .45, .12), stripeM, 0, .63, 0, g); for (const s of [-1, 1]) { mesh(box(.12, .85, .12), postM, s * .85, .42, 0, g); mesh(box(.14, .08, .8), postM, s * .85, .04, 0, g); } }
  else if (k === K.BAR) { mesh(box(2.05, 1.2, .16), signM, 0, 1.78, 0, g); for (const s of [-1, 1]) mesh(cyl(.07, 2.6), postM, s * .98, 1.3, 0, g); }
  else { mesh(k === K.SHIELD ? shieldG : magG, vcol, 0, 0, 0, g); mesh(sph(.68), bubble(k === K.SHIELD ? 0x29b6ff : 0xff4a6a), 0, 0, 0, g); }
  return g;
}
const sparks = new Sparks(scene, 400, .4), objs = new Tracker(scene, make, it => { if (it.kind >= K.COIN && it.p[1] > -3) { const [x, z, y] = it.p; sparks.burst(it.kind === K.COIN ? it.o.position.x : x, y, -z, it.kind === K.COIN ? 7 : 30, it.kind === K.COIN ? 0xffd040 : 0x6ad0ff, 3.5, .45); } });

// ---- 跑者 ----
const me = new THREE.Group(), body = new THREE.Group(); scene.add(me); me.add(body);
const skin = lam(0xf2b890), shirt = lam(0xff2f5e), pants = lam(0x2348b0), shoe = lam(0xf6f6f6), hair = lam(0x3a2216);
mesh(new THREE.CapsuleGeometry(.24, .42, 6, 12), shirt, 0, 1.12, 0, body).scale.x = 1.2; mesh(sph(.24), skin, 0, 1.66, 0, body); mesh(new THREE.SphereGeometry(.26, 16, 10, 0, 6.3, 0, 1.75), hair, 0, 1.69, .02, body); mesh(new THREE.TorusGeometry(.25, .04, 6, 20).rotateX(Math.PI / 2), lam(0xffd21f), 0, 1.68, 0, body); mesh(box(.4, .44, .2), lam(0xffb01f), 0, 1.18, .28, body);
const limb = (g, m, x, y, l, end) => { const p = new THREE.Group(); p.position.set(x, y, 0); body.add(p); mesh(g, m, 0, -l / 2, 0, p); mesh(...end, 0, -l, end[0].userData?.z || 0, p); return p; };
const armG = new THREE.CapsuleGeometry(.075, .4, 4, 8), legG = new THREE.CapsuleGeometry(.105, .5, 4, 8), shoeG = box(.18, .13, .34);
const arms = [-1, 1].map(s => limb(armG, shirt, s * .36, 1.36, .52, [sph(.09, 8), skin])), legs = [-1, 1].map(s => limb(legG, pants, s * .15, .78, .7, [shoeG, shoe]));
const shadow = mesh(new THREE.CircleGeometry(.5, 20).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ color: 0, transparent: true, opacity: .35, depthWrite: false }), 0, .03, 0, scene), aura = mesh(sph(1.15, 20), bubble(0x29b6ff), 0, .95, 0, me);

let S = null, x = 0, y = 0, d = 0, V = 12, zone = -1, t = 0, shake = 0, lean = 0;
function theme(i) { if (i === zone) return; zone = i; const T = THEME[i]; scene.background = T.bg; scene.fog.color.set(T.fog); ground.material.map = T.g; ground.material.needsUpdate = true; sun.intensity = T.sun; amb.intensity = T.amb; for (const m of cityM) m.color.copy(m.userData.c).multiply(new THREE.Color(T.city)); }
export function reset() { objs.clear(); x = y = 0; d = 0; }
export function state(s) { S = s.g || null; if (!S) return; V = S.V; objs.update(S.o.map(o => [o[0], o[1], [o[2] * LANE, o[3] / 10, o[4] / 10], 0]), s.ms); theme(S.zn % 4); }
export function event(e) { if (e & EV.HURT) { shake = 1; sparks.burst(x * LANE, 1, -.4, 40, 0xffa060, 6, .6); } if (e & EV.HIT) sparks.burst(x * LANE, 1, 0, 60, 0x4ac0ff, 7, .7); }
export function frame(dt, now, linked, age, playing) {
  t += dt; if (!S) { theme(0); d += 11 * dt; x += (0 - x) * ease(4, dt); y = 0; V = 11; }
  else { if (playing) d += V * dt; const to = S.d + (playing ? V * age : 0); d += (to - d) * (Math.abs(to - d) > 20 ? 1 : ease(12, dt)); const dx = (S.x - x) * ease(26, dt); x += dx; lean += (clamp(dx / dt * .07, -.4, .4) - lean) * ease(14, dt); y += (S.y - y) * ease(30, dt); }
  roadT.offset.y = (d / 10) % 1; for (const T of THEME) T.g.offset.y = (d / 10) % 1;
  for (const [o, at] of side) o.position.z = 14 - ((at - d) % SPAN + SPAN) % SPAN;
  for (const it of objs.step(playing ? dt : 0, playing ? age : 0)) {
    let [px, z, py] = it.p; const o = it.o;
    if (it.kind === K.COIN) { o.rotation.y = t * 4 + it.id; if (S && S.mg && z < 12) px += (x * LANE - px) * (1 - clamp(z / 12, 0, 1)); }
    else if (it.kind > K.COIN) { o.rotation.y = t * 2.4; py += Math.sin(t * 4) * .1; } else py = 0;
    o.position.set(px, py, -z);
  }
  const over = S && S.hp <= 0, slide = S && S.sl, air = y > .05, ph = d * 1.55, sw = air ? .9 : Math.sin(ph) * clamp(V / 13, .7, 1.15);
  me.position.set(x * LANE, y, 0); me.visible = !(S && S.iv && playing && (t * 14 | 0) % 2); aura.visible = !!(S && S.sh); body.rotation.z = -lean;
  body.rotation.x += ((over ? 1.5 : slide ? 1.25 : -.10) - body.rotation.x) * ease(16, dt); body.position.y += ((over ? .15 : slide ? .12 : air ? 0 : Math.abs(Math.cos(ph)) * .08) - body.position.y) * ease(20, dt); body.position.z = slide ? .4 : 0;
  if (over || slide) { arms[0].rotation.x = arms[1].rotation.x = 2.6; legs[0].rotation.x = -.15; legs[1].rotation.x = .1; } else { arms[0].rotation.x = -sw * 1.1; arms[1].rotation.x = sw * 1.1; legs[0].rotation.x = sw; legs[1].rotation.x = -sw * (air ? .5 : 1); }
  shadow.position.set(x * LANE, .03, 0); shadow.scale.setScalar(1 - clamp(y * .22, 0, .5));
  sparks.step(dt, playing ? V : 0); shake *= Math.exp(-5 * dt); const j = () => (Math.random() - .5) * shake * .5;
  cam.position.set(x * LANE * .62 + j(), 3.5 + y * .3 + j(), 5.6); cam.lookAt(x * LANE * .72, 1.35 + y * .2, -7); const f = 58 + clamp(V, 0, 36) * .45; if (Math.abs(f - cam.fov) > .1) { cam.fov += (f - cam.fov) * ease(2, dt); cam.updateProjectionMatrix(); }
}
