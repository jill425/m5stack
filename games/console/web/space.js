// 太空射擊的 3D 畫面
import * as THREE from '/three.module.min.js';
import { clamp, ease, rnd, canvasTex, merged, cone, cyl, box, sph, mesh, lam, Tracker, Sparks, EV } from '/core.js';
export const scene = new THREE.Scene(), cam = new THREE.PerspectiveCamera(58, 1, .2, 600), boss = { on: false, hp: 100 };
const K = { ROCK: 0, BIG: 1, GEM: 2, FIGHTER: 3, SHOT: 4, STAR: 5, MOTHER: 6 };
scene.background = canvasTex(1024, 768, (g, w, h) => {
  g.fillStyle = '#04050f'; g.fillRect(0, 0, w, h);
  for (const [x, y, r, c] of [[250, 250, 380, '90,40,150'], [800, 420, 420, '20,70,150'], [560, 640, 300, '150,40,90']]) { const l = g.createRadialGradient(x, y, 10, x, y, r); l.addColorStop(0, `rgba(${c},.42)`); l.addColorStop(1, `rgba(${c},0)`); g.fillStyle = l; g.fillRect(0, 0, w, h); }
  for (let i = 0; i < 500; i++) { g.fillStyle = `rgba(255,255,255,${Math.random()})`; g.fillRect(Math.random() * w, Math.random() * h, 1.6, 1.6); }
}, false);
scene.fog = new THREE.Fog(0x070a1c, 70, 150);
const sun = new THREE.DirectionalLight(0xfff0dd, 2.6); sun.position.set(-6, 8, 6); scene.add(sun, new THREE.HemisphereLight(0x99bbff, 0x332244, 1.5));

const NS = 500, sg = new THREE.BufferGeometry(), sp = new Float32Array(NS * 6), sv = [];
for (let i = 0; i < NS; i++) { const a = rnd(0, 6.28), r = rnd(7, 45); sv.push([Math.cos(a) * r, Math.sin(a) * r, -rnd(0, 130)]); }
sg.setAttribute('position', new THREE.BufferAttribute(sp, 3));
const streaks = new THREE.LineSegments(sg, new THREE.LineBasicMaterial({ color: 0xaac4ff, transparent: true, opacity: .7, fog: false })); streaks.frustumCulled = false; scene.add(streaks);

const basic = (c, o = {}) => new THREE.MeshBasicMaterial({ color: c, fog: false, ...o }), glow = c => basic(c, { transparent: true, blending: THREE.AdditiveBlending, depthWrite: false });
function rockGeo(seed) {
  const g = new THREE.IcosahedronGeometry(1, 2), p = g.attributes.position, v = new THREE.Vector3();
  for (let i = 0; i < p.count; i++) { v.fromBufferAttribute(p, i); v.multiplyScalar(1 + .16 * Math.sin(v.x * 3.1 + seed) + .14 * Math.sin(v.y * 4.3 + seed * 2) + .10 * Math.sin(v.z * 6 + seed * 3)); p.setXYZ(i, v.x, v.y, v.z); }
  g.computeVertexNormals(); return g;
}
const rocks = [1, 2, 3, 4].map(rockGeo), rockM = [0x9a7a5c, 0x7d7f8c, 0xa36a4a].map(c => new THREE.MeshStandardMaterial({ color: c, flatShading: true, roughness: .95 }));
const vcol = new THREE.MeshPhongMaterial({ vertexColors: true, shininess: 60 });
const fighterG = merged([[sph(.8), '#d8325a'], [box(4.2, .16, 1.3), '#8a1c3c', 0, 0, -.2], [box(.2, 1.5, 1.6), '#ff7a9a', -2.1, 0, 0], [box(.2, 1.5, 1.6), '#ff7a9a', 2.1, 0, 0], [sph(.42), '#ffd21f', 0, .2, .6]]);
const motherG = merged([[new THREE.CylinderGeometry(7.5, 4, 1.3, 28), '#7a4a9c'], [new THREE.CylinderGeometry(4.6, 7.5, .9, 28), '#9a66c0', 0, 1.1], [new THREE.SphereGeometry(3.4, 20, 12, 0, 6.3, 0, 1.6), '#7fe0ff', 0, 1.4], [new THREE.CylinderGeometry(1.4, .6, 1.2, 16), '#ff6a2b', 0, -1.2]]);
const gemG = new THREE.OctahedronGeometry(1, 0), gemM = new THREE.MeshPhongMaterial({ color: 0x3dff7a, emissive: 0x0a6a2a, flatShading: true, shininess: 120 });
const starM = new THREE.MeshPhongMaterial({ color: 0xffd21f, emissive: 0x7a5200, shininess: 120 }), starG = new THREE.TorusKnotGeometry(.65, .2, 60, 8);
function make(k) {
  const g = new THREE.Group();
  if (k <= K.BIG) { const m = mesh(rocks[Math.random() * 4 | 0], rockM[Math.random() * 3 | 0], 0, 0, 0, g); m.scale.setScalar(k ? 2.2 : 1.15); g.userData.spin = [rnd(-1.6, 1.6), rnd(-1.6, 1.6)]; }
  else if (k === K.GEM) { mesh(gemG, gemM, 0, 0, 0, g); mesh(sph(1.5), glow(0x0d5524), 0, 0, 0, g); g.userData.spin = [0, 3]; }
  else if (k === K.STAR) { mesh(starG, starM, 0, 0, 0, g); mesh(sph(1.6), glow(0x5a3c00), 0, 0, 0, g); g.userData.spin = [1, 3]; }
  else if (k === K.FIGHTER) mesh(fighterG, vcol, 0, 0, 0, g);
  else if (k === K.SHOT) { mesh(sph(.42), basic(0xffe0c0), 0, 0, 0, g); mesh(sph(.95), glow(0xff2a10), 0, 0, 0, g); }
  else { mesh(motherG, vcol, 0, 0, 0, g); g.userData.lights = []; for (let i = 0; i < 12; i++) { const a = i / 12 * 6.283; g.userData.lights.push(mesh(sph(.32, 8), basic(0xff3322), Math.cos(a) * 7.3, .55, Math.sin(a) * 7.3, g)); } }
  return g;
}
const sparks = new Sparks(scene, 700, .9), objs = new Tracker(scene, make, it => {
  const [x, y, z] = it.p;
  if (z < -5) return;
  if (it.kind === K.GEM || it.kind === K.STAR) { sparks.burst(x, y, -z, 24, it.kind === K.GEM ? 0x4dff8a : 0xffd84a, 7, .6); return; }
  if (it.kind === K.SHOT) { sparks.burst(x, y, -z, 8, 0xff5a2a, 5, .4); return; }
  const big = it.kind === K.MOTHER ? 5 : it.kind === K.BIG ? 2 : 1;
  sparks.burst(x, y, -z, 26 * big, 0xffa030, 7 * Math.sqrt(big), .9); sparks.burst(x, y, -z, 14 * big, 0xffffff, 4 * Math.sqrt(big), .5); shake = Math.max(shake, .12 * big);
});
const laserG = new THREE.CylinderGeometry(.09, .09, 5, 6).rotateX(Math.PI / 2), laserM = basic(0x7dffd0), haloG = new THREE.CylinderGeometry(.28, .28, 5.4, 8).rotateX(Math.PI / 2), haloM = glow(0x0a8a5a);
const lasers = new Tracker(scene, () => { const g = new THREE.Group(); mesh(laserG, laserM, 0, 0, 0, g); mesh(haloG, haloM, 0, 0, 0, g); return g; });

// ---- 太空船 ----
const ship = new THREE.Group(), white = new THREE.MeshPhongMaterial({ color: 0xf2f5fb, shininess: 90 }), blue = new THREE.MeshPhongMaterial({ color: 0x1f6cf0, shininess: 90 }); scene.add(ship);
mesh(new THREE.ConeGeometry(.55, 3.4, 12).rotateX(-Math.PI / 2), white, 0, 0, -.5, ship); mesh(sph(.42), new THREE.MeshPhongMaterial({ color: 0x18304a, shininess: 160 }), 0, .32, -.2, ship).scale.z = 1.8;
for (const s of [-1, 1]) {
  const w = mesh(box(1.9, .1, 1.1), blue, s * 1.15, -.05, .5, ship); w.rotation.y = -s * .35; mesh(box(.1, .7, .9), white, s * 2.0, .16, .85, ship); mesh(new THREE.CylinderGeometry(.26, .32, 1.2, 12).rotateX(Math.PI / 2), lam(0x3a4252), s * .55, -.05, 1.1, ship);
}
const flames = [-1, 1].map(s => mesh(new THREE.ConeGeometry(.26, 1.8, 10).rotateX(Math.PI / 2), glow(0x3a9cff), s * .55, -.05, 2.5, ship));

let S = null, x = 0, y = 0, shake = 0, V = 30, t = 0;
export function reset() { objs.clear(); lasers.clear(); boss.on = false; x = y = 0; }
export function state(d) {
  S = d.g || null; if (!S) return;
  objs.update(S.o.map(o => [o[0], o[1], [o[2] / 10, o[3] / 10, o[4] / 10], o[5]]), d.ms);
  lasers.update(S.l.map(l => [l[0], 0, [l[1] / 10, l[2] / 10, l[3] / 10], 0]), d.ms);
  V = S.V;
  const m = S.o.find(o => o[1] === K.MOTHER); boss.on = !!m; if (m) boss.hp = m[6] ?? 100;
}
export function event(e) { if (e & EV.HURT) shake = 1; if (S && e & EV.OVER) sparks.burst(x, y, 0, 160, 0xff8a2a, 12, 1.4); }
export function frame(dt, now, linked, age, playing) {
  t += dt;
  const over = S && !playing && document.getElementById('info').textContent.includes('再玩');
  if (S) { x += (S.x + S.vx * age - x) * ease(20, dt); y += (S.y + S.vy * age - y) * ease(20, dt); } else { x = Math.sin(t * .6) * 3; y = Math.sin(t * .9) * 1.4; }
  const vx = S ? S.vx : Math.cos(t * .6) * 4, vy = S ? S.vy : 0, move = playing || !S ? V : 0;
  ship.visible = !over && !(S && S.iv && (t * 14 | 0) % 2); ship.position.set(x, y, 0);
  ship.rotation.z += (-vx * .045 - ship.rotation.z) * ease(10, dt); ship.rotation.x += (vy * .03 - ship.rotation.x) * ease(10, dt); ship.rotation.y += (-vx * .015 - ship.rotation.y) * ease(10, dt);
  flames.forEach(f => f.scale.setScalar(.8 + Math.random() * .5));
  const st = playing ? dt : 0;
  for (const it of objs.step(st, playing ? age : 0)) {
    const o = it.o, u = o.userData; o.position.set(it.p[0], it.p[1], -it.p[2]);
    if (u.spin) { o.rotation.x += u.spin[0] * dt; o.rotation.y += u.spin[1] * dt; }
    if (it.kind === K.FIGHTER) o.rotation.z = -clamp(it.v[0] * .09, -.7, .7);
    if (u.lights) { o.children[0].rotation.y += dt; u.lights.forEach((l, i) => l.visible = (t * 8 + i | 0) % 3 !== 0); }
    o.scale.setScalar(it.data ? 1.13 : 1);
  }
  for (const it of lasers.step(st, playing ? age : 0)) it.o.position.set(it.p[0], it.p[1], -it.p[2]);
  for (let i = 0; i < NS; i++) { const s = sv[i]; s[2] += move * 1.4 * dt; if (s[2] > 12) s[2] -= 140; sp.set([s[0], s[1], s[2], s[0], s[1], s[2] - .3 - V * .035], i * 6); } sg.attributes.position.needsUpdate = true;
  sparks.step(dt, move * .5);
  shake *= Math.exp(-4 * dt); const j = () => (Math.random() - .5) * shake * .9;
  cam.position.set(x * .7 + j(), y * .7 + 2 + j(), 9.5); cam.lookAt(x * .72, y * .72 + .6, -30); cam.rotation.z = -vx * .004;
}
