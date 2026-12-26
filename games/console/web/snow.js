// 打雪人的 3D 畫面
import * as THREE from '/three.module.min.js';
import { clamp, ease, rnd, canvasTex, skyTex, merged, cone, cyl, box, sph, mesh, lam, Tracker, Sparks, EV } from '/core.js';
export const scene = new THREE.Scene(), cam = new THREE.PerspectiveCamera(50, 1, .1, 400);
const EYE = 1.7, AX = .62, AY = .34, SLOTS = [[-4.2, 10], [0, 9.5], [4.2, 10], [-7.5, 15], [-2.6, 15.5], [2.6, 15.5], [7.5, 15], [-6, 21], [6, 21]];     // 和 snow.h 相同
export function fit() { cam.fov = 2 * Math.atan(Math.max(.70 / cam.aspect, .42)) * 57.2958; }
scene.background = skyTex('#5fa8ea', '#d9edfb'); scene.fog = new THREE.Fog(0xd3e8f8, 30, 120);
const sun = new THREE.DirectionalLight(0xfff0d8, 2.3); sun.position.set(12, 20, 12); scene.add(sun, new THREE.HemisphereLight(0xeaf4ff, 0x9fb2cc, 1.5));
const snowM = new THREE.MeshLambertMaterial({ color: 0xf6faff }), vcol = new THREE.MeshLambertMaterial({ vertexColors: true });
{ const g = new THREE.PlaneGeometry(240, 200, 60, 50).rotateX(-Math.PI / 2), p = g.attributes.position; for (let i = 0; i < p.count; i++) { const z = p.getZ(i); p.setY(i, (Math.sin(p.getX(i) * .21) + Math.cos(z * .27)) * .12 + (z < 20 ? (20 - z) * .035 : 0) - .1); } g.computeVertexNormals(); mesh(g, snowM, 0, 0, -50, scene); }
for (let i = 0; i < 7; i++) { const h = mesh(sph(30, 20), snowM, -120 + i * 40, -6, -115 - (i % 3) * 8, scene); h.scale.set(1.2, .6, 1); }
const pineG = merged([[cyl(.25, 1.6), '#5b4028', 0, .8], [cone(2, 2.8), '#1f5a3c', 0, 2.6], [cone(1.1, 1.2), '#f4f8ff', 0, 3.5], [cone(1.6, 2.5), '#276b48', 0, 4.2], [cone(.85, 1), '#f4f8ff', 0, 5.1], [cone(1.1, 2.2), '#318054', 0, 5.8], [cone(.6, .9), '#f4f8ff', 0, 6.6]]);
for (let i = 0; i < 46; i++) { const a = rnd(-1.05, 1.05), d = rnd(27, 60), m = mesh(pineG, vcol, Math.sin(a) * d, .2, -Math.cos(a) * d - 2, scene); m.scale.setScalar(rnd(.8, 1.7)); m.rotation.y = rnd(0, 6); }
{ const g = merged([[box(8, 4.4, 6), '#8a5a3a', 0, 2.2], [box(1.6, 1.4, .1), '#ffd27a', -2, 2.6, 3.05], [box(1.5, 2.6, .1), '#4a2c18', 1.8, 1.3, 3.05], [box(1, 3, 1), '#7a4a3a', 2.6, 6.2, -1]]), c = mesh(g, vcol, 19, 0, -40, scene); c.rotation.y = -.4; const r = mesh(new THREE.ConeGeometry(6.6, 3.2, 4), snowM, 0, 6, 0, c); r.rotation.y = Math.PI / 4; r.scale.z = .8; }
const moundG = sph(1, 18), moundM = lam(0xe6f0ff);
for (const [x, z] of SLOTS) for (const [dx, s, h] of [[-1.15, .95, .62], [0, 1.2, .78], [1.15, .95, .58]]) mesh(moundG, moundM, x + dx, .02, -(z - .95), scene).scale.set(s, h, .62);

// ---- 雪人 ----
const parts = (hat, scarf) => [[sph(1), '#ffffff', 0, .85], [sph(.74), '#ffffff', 0, 2.15], [sph(.55), '#ffffff', 0, 3.2], [sph(.08, 6), '#111111', -.2, 3.34, .48], [sph(.08, 6), '#111111', .2, 3.34, .48], [cone(.11, .7).rotateX(Math.PI / 2), '#ff7a1a', 0, 3.2, .85],
  [sph(.07, 6), '#111111', 0, 2.5, .68], [sph(.07, 6), '#111111', 0, 2.15, .74], [new THREE.TorusGeometry(.5, .13, 8, 18).rotateX(Math.PI / 2), scarf, 0, 2.76], [box(.2, .7, .1), scarf, .3, 2.4, .62], ...hat];
const topHat = c => [[new THREE.CylinderGeometry(.68, .68, .07, 18), '#15171c', 0, 3.66], [new THREE.CylinderGeometry(.42, .42, .68, 18), '#15171c', 0, 4.0], [new THREE.CylinderGeometry(.435, .435, .14, 18), c, 0, 3.77]];
const GEO = [merged(parts(topHat('#c8102e'), '#c8102e')), merged(parts([[new THREE.SphereGeometry(.66, 18, 10, 0, 6.3, 0, 1.6), '#8a94a6', 0, 3.32], [box(.14, .3, 1.1), '#5c6474', 0, 3.88]], '#2a62c8')), merged(parts(topHat('#ffd21f'), '#7a1fa0'))];
const goldM = new THREE.MeshPhongMaterial({ color: 0xffc530, emissive: 0x6a4000, shininess: 120 }), armG = merged([[cyl(.05, 1.3), '#6b4423', 0, .6], [cyl(.03, .4).rotateZ(.8), '#6b4423', -.14, 1.05]]), HT = [2.8, 2.8, 3.9, 2.4], white = new THREE.MeshBasicMaterial({ color: 0xffb08a });
const warnT = canvasTex(64, 64, x => { x.fillStyle = '#ff2d2d'; x.beginPath(); x.arc(32, 32, 30, 0, 7); x.fill(); x.fillStyle = '#fff'; x.font = 'bold 48px sans-serif'; x.textAlign = 'center'; x.fillText('!', 32, 50); }, false);
function make(k) {
  const g = new THREE.Group(), u = g.userData; u.body = mesh(GEO[k] || GEO[0], u.mat = k === 3 ? goldM : vcol, 0, 0, 0, g); u.s = HT[k] / 4.1; g.scale.setScalar(u.s);
  mesh(armG, vcol, -.65, 2.2, 0, g).rotation.z = 1.05; u.arm = mesh(armG, vcol, .65, 2.2, 0, g); u.arm.rotation.z = -1.05;
  u.ball = mesh(sph(.34), snowM, 0, 1.35, 0, u.arm);
  u.warn = new THREE.Sprite(new THREE.SpriteMaterial({ map: warnT, depthTest: false })); u.warn.position.y = 5.3; u.warn.scale.setScalar(1.5); g.add(u.warn); return g;
}
const sparks = new Sparks(scene, 600, .55, THREE.NormalBlending), men = new Tracker(scene, make);
const ballM = new THREE.MeshLambertMaterial({ color: 0xffffff }), badM = new THREE.MeshLambertMaterial({ color: 0xffd8d0, emissive: 0x661a10 });
const balls = new Tracker(scene, k => mesh(sph(.26), k ? badM : ballM), it => { const [x, y, z] = it.p; if (z < 40 && z > .8) sparks.burst(x, Math.max(y, .1), -z, 26, 0xffffff, 4.5, .7, 9); });

const NF = 500, fg = new THREE.BufferGeometry(), fp = new Float32Array(NF * 3); for (let i = 0; i < NF; i++) fp.set([rnd(-22, 22), rnd(0, 14), -rnd(1, 40)], i * 3);
fg.setAttribute('position', new THREE.BufferAttribute(fp, 3)); const flakes = new THREE.Points(fg, new THREE.PointsMaterial({ color: 0xffffff, size: .1, transparent: true, opacity: .9 })); flakes.frustumCulled = false; scene.add(flakes);

let S = null, ax = 0, ay = 0, shake = 0, t = 0;
export function reset() { men.clear(); balls.clear(); ax = ay = 0; }
export function state(d) {
  S = d.g || null; if (!S) return;
  men.update(S.e.map(e => [e[0], e[1], [e[3] / 100, e[4] / 100, e[5] / 100], [e[2], e[6]]]), d.ms);
  balls.update(S.b.map(b => [b[0], b[1], [b[2] / 100, b[3] / 100, b[4] / 100], 0]), d.ms);
}
export function event(e) { if (e & EV.HURT) shake = 1; }
const v3 = new THREE.Vector3();
export function cross() { v3.set(ax * AX * 10, EYE - ay * AY * 10, -10).project(cam); return [(v3.x + 1) / 2, (1 - v3.y) / 2]; }
export function frame(dt, now, linked, age, playing) {
  t += dt; if (S) { ax += (S.ax - ax) * ease(28, dt); ay += (S.ay - ay) * ease(28, dt); } else { ax = Math.sin(t * .4) * .5; ay = 0; }
  const st = playing ? dt : 0, a = playing ? age : 0;
  for (const it of men.step(st, a)) {
    const o = it.o, u = o.userData, [x, z, up0] = it.p, [s, fl] = it.data, up = clamp(up0, 0, 1);
    o.position.set(x, HT[it.kind] * (up - 1) - .05, -z); o.rotation.y = Math.atan2(-x, z) + (s === 4 ? (1 - up) * 5 : 0); o.rotation.x = s === 4 ? -(1 - up) * .9 : 0;
    o.rotation.z = Math.sin(t * 3 + it.id) * .04; u.body.material = fl ? white : u.mat; u.warn.visible = s === 2; u.ball.visible = s === 2 || (s < 2 && it.kind !== 3); u.arm.rotation.z += ((s === 2 ? .35 : -1.05) - u.arm.rotation.z) * ease(9, dt);
    if (fl && !u.was) sparks.burst(x, HT[it.kind] * .6, -z + .8, 30, 0xffffff, 5, .8, 9); u.was = fl;
    if (s === 4 && !u.dead) { u.dead = true; sparks.burst(x, HT[it.kind] * .6, -z + .6, it.kind === 2 ? 110 : 60, it.kind === 3 ? 0xffd040 : 0xffffff, 6, 1, 10); shake = Math.max(shake, it.kind === 2 ? .5 : .15); }
  }
  for (const it of balls.step(st, a)) { const [x, y, z] = it.p, k = it.kind ? 0 : 1 - clamp(z / 7, 0, 1); it.o.position.set(x + .24 * k * Math.max(z, .8), y - .28 * k * Math.max(z, .8), -Math.max(z, .8)); }
  for (let i = 0; i < NF; i++) { fp[i * 3 + 1] -= 1.6 * dt; fp[i * 3] += Math.sin(t + i) * .4 * dt; if (fp[i * 3 + 1] < 0) fp[i * 3 + 1] += 14; } fg.attributes.position.needsUpdate = true;
  sparks.step(dt); shake *= Math.exp(-5 * dt); const j = () => (Math.random() - .5) * shake * .25;
  cam.position.set(j(), EYE + j(), 0); cam.lookAt(ax * 1.2, EYE + .25 - ay * .35, -10); cam.updateMatrixWorld();
}
