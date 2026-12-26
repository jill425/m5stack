// 把 iPad 版的 3D 模型轉成 Core2 使用的角色圖片（透明背景的 PNG，4 倍大）。
//   node capture.js <輸出資料夾>        需要 playwright
// 之後執行 build.py，縮小並放進 games/console/assets/sprites.bin
const { chromium } = require('playwright'), fs = require('fs'), path = require('path'), zlib = require('zlib');
const WEB = path.join(__dirname, '../../games/console/web/'), OUT = process.argv[2];
// 讀取模組裡沒有 export 的模型
const EXTRA = { 'race.js': 'carG, body, wheels, flame, blob, beam, brakeM, PROPS, propMat, rockG, rocks, signG, signs', 'space.js': 'make, ship, flames, rocks, rockM', 'snow.js': 'make, moundG, moundM, men, balls, sparks, flakes, ballM, badM', 'run.js': 'make, me, body, arms, legs, aura, treeG, lampG, vcol, cityM, buses' };

async function inPage() {
  const THREE = await import('/three.module.min.js'), [race, space, snow, run] = await Promise.all(['race', 'space', 'snow', 'run'].map(n => import(`/${n}.js`)));
  const R = race.__x, P = space.__x, N = snow.__x, U = run.__x, out = [], bgs = [];
  const gl = new THREE.WebGLRenderer({ antialias: true, alpha: true, preserveDrawingBuffer: true }), SIZE = 1400; gl.setSize(SIZE, SIZE); gl.setPixelRatio(1); gl.setClearColor(0, 0);
  const v = new THREE.Vector3();
  // ppu：1 公尺 = 幾個像素（最後的大小）
  function shot(name, obj, from, ppu, { cam = [0, 1.5, 20], look = [0, 1, 0], anchor = [0, 0, 0] } = {}) {
    const sc = new THREE.Scene(); from.traverse(o => { if (o.isLight) sc.add(o.clone()); }); obj.visible = true; sc.add(obj);
    const c = new THREE.PerspectiveCamera(50, 1, .1, 200); c.position.set(...cam); c.lookAt(...look); c.updateMatrixWorld();
    const d = -v.set(...anchor).applyMatrix4(c.matrixWorldInverse).z;
    c.fov = 2 * Math.atan(SIZE / 2 / (ppu * 4 * d)) * 180 / Math.PI; c.updateProjectionMatrix();
    gl.render(sc, c); v.set(...anchor).project(c);
    out.push({ name, ppu, ax: (v.x + 1) / 2 * SIZE, ay: (1 - v.y) / 2 * SIZE, png: gl.domElement.toDataURL() });
  }
  const M = (g, m) => new THREE.Mesh(g, m);
  // ---- 賽車 ----
  R.flame.visible = R.beam.visible = R.blob.visible = false; race.scene.fog = null;
  for (const b of [0, 1]) for (const s of [-2, -1, 0, 1, 2]) {
    R.brakeM.color.set(b ? 0xff2a1f : 0x7a0a08); R.carG.position.set(0, 0, 0); R.carG.rotation.set(0, -s * .13, 0); R.body.rotation.set(0, 0, s * .03); for (const q of R.wheels) if (q.front) q.h.rotation.y = -s * .2;
    shot(`CAR${b ? 'B' : ''}_${s + 2}`, R.carG, race.scene, 40, { cam: [0, 2.7, 8], look: [0, .9, 0] });
  }
  for (const [k, n] of [['pine', 'PINE'], ['snowpine', 'SNOWPINE'], ['cactus', 'CACTUS']]) shot(n, M(R.PROPS[k], R.propMat), race.scene, k === 'cactus' ? 22 : 15, { cam: [0, 2.4, 24], look: [0, 2, 0] });
  { const m = M(R.rockG, R.rocks.material); m.scale.y = .7; m.position.y = .3; shot('STONE', m, race.scene, 22, { cam: [0, 2.4, 20], look: [0, .4, 0] }); }
  for (const d of [-1, 1]) { const g = new THREE.Group(), m = M(R.signG, R.signs[d].material); m.position.y = 1.15; g.add(m); shot(d < 0 ? 'SIGN_L' : 'SIGN_R', g, race.scene, 30); }
  // ---- 太空 ----
  for (const s of [-2, -1, 0, 1, 2]) { P.ship.position.set(0, 0, 0); P.ship.rotation.set(0, -s * .1, -s * .33); P.flames.forEach(f => f.scale.setScalar(.75)); shot(`SHIP_${s + 2}`, P.ship, space.scene, 24, { cam: [0, 2.2, 10], look: [0, .3, 0] }); }
  for (let k = 0; k < 3; k++) for (let f = 0; f < 3; f++) { const m = M(P.rocks[k], P.rockM[k]); m.rotation.set(f * .7, f * 1.1, f * .4); shot(`ROCK${k}_${f}`, m, space.scene, 36, { look: [0, 0, 0] }); }
  { const g = P.make(2); g.rotation.y = .4; shot('GEM', g, space.scene, 20, { look: [0, 0, 0] }); const s = P.make(5); s.rotation.y = .5; shot('TRIPLE', s, space.scene, 20, { look: [0, 0, 0] }); shot('FIGHTER', P.make(3), space.scene, 18, { look: [0, 0, 0] }); shot('SHOT', P.make(4), space.scene, 18, { look: [0, 0, 0] }); shot('MOTHER', P.make(6), space.scene, 9, { cam: [0, -2, 48], look: [0, 0, 0] }); }
  // ---- 雪人 ----
  for (const [k, n, ppu] of [[0, 'MAN', 28], [1, 'HELMET', 28], [2, 'BIG', 28], [3, 'GOLD', 28]]) for (const w of k === 3 ? [0] : [0, 1]) { const g = N.make(k), u = g.userData; u.warn.visible = false; u.ball.visible = k !== 3; u.arm.rotation.z = w ? .35 : -1.05; shot(`${n}_${w}`, g, snow.scene, ppu, { cam: [0, 1.7, 11], look: [0, 1.5, 0] }); }
  { const g = new THREE.Group(); for (const [dx, s, h] of [[-1.15, .95, .62], [0, 1.2, .78], [1.15, .95, .58]]) { const m = M(N.moundG, N.moundM); m.position.set(dx, .02, 0); m.scale.set(s, h, .62); g.add(m); } shot('MOUND', g, snow.scene, 28, { cam: [0, 1.7, 11], look: [0, .4, 0] }); }
  shot('BALL', M(new THREE.SphereGeometry(.26, 20, 14), N.ballM), snow.scene, 90, { look: [0, 0, 0] }); shot('BALLBAD', M(new THREE.SphereGeometry(.26, 20, 14), N.badM), snow.scene, 90, { look: [0, 0, 0] });
  // ---- 跑酷 ----
  U.aura.visible = false; U.me.position.set(0, 0, 0); const back = { cam: [0, 3.4, 6.5], look: [0, .9, 0] };
  const pose = (a0, a1, l0, l1, rx, y) => { U.body.rotation.set(rx, 0, 0); U.body.position.set(0, y, 0); U.arms[0].rotation.x = a0; U.arms[1].rotation.x = a1; U.legs[0].rotation.x = l0; U.legs[1].rotation.x = l1; };
  for (let f = 0; f < 6; f++) { const p = f / 6 * 6.283, s = Math.sin(p) * 1.05; pose(-s * 1.1, s * 1.1, s, -s, -.1, Math.abs(Math.cos(p)) * .08); shot(`RUN_${f}`, U.me, run.scene, 42, back); }
  pose(-1, 1, .9, -.45, -.1, 0); shot('JUMP', U.me, run.scene, 42, back); pose(2.6, 2.6, -.15, .1, 1.25, .12); shot('SLIDE', U.me, run.scene, 42, back);
  const obj = { cam: [0, 3.5, 12], look: [0, 1, 0] };
  U.buses.forEach((g, i) => { shot(`BUS${i}_0`, M(g, U.vcol), run.scene, 38, { ...obj, anchor: [0, 0, 2.2] }); shot(`BUS${i}_1`, M(g, U.vcol), run.scene, 38, { cam: [3.4, 3.5, 12], look: [0, 1, 0], anchor: [0, 0, 2.2] }); });
  shot('HURDLE', U.make(0), run.scene, 38, obj); shot('BAR', U.make(1), run.scene, 38, obj);
  for (let f = 0; f < 4; f++) { const c = U.make(3); c.rotation.y = f * .785; shot(`COIN_${f}`, c, run.scene, 42, { ...obj, look: [0, 0, 0], cam: [0, 1, 12] }); }
  shot('SHIELD', U.make(4), run.scene, 36, { cam: [0, 1, 12], look: [0, 0, 0] }); shot('MAGNET', U.make(5), run.scene, 36, { cam: [0, 1, 12], look: [0, 0, 0] });
  shot('TREE', M(U.treeG, U.vcol), run.scene, 26, obj); shot('LAMP', M(U.lampG, U.vcol), run.scene, 24, obj);
  for (let i = 0; i < 3; i++) { const m = M(new THREE.BoxGeometry(8, [13, 18, 10][i], 9), U.cityM[[0, 3, 2][i]]); m.position.y = [6.5, 9, 5][i]; shot(`HOUSE${i}`, m, run.scene, 7, { cam: [13, 4, 26], look: [0, 6, 0], anchor: [4, 0, 4.5] }); }
  // ---- 雪地的背景 ----
  { const hide = []; snow.scene.traverse(o => { if (o.geometry === N.moundG || o === N.flakes || o.isPoints) { hide.push(o); o.visible = false; } });
    const c = new THREE.PerspectiveCamera(2 * Math.atan(120 / 250) * 57.2958, 380 / 240, .1, 400); c.position.set(0, 1.7, 0); c.lookAt(0, 1.7, -10); gl.setSize(1520, 960); gl.render(snow.scene, c); bgs.push({ name: 'bg_snow', png: gl.domElement.toDataURL() }); }
  return { out, bgs };
}
(async () => {
  const b = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] }), p = await b.newPage();
  p.on('pageerror', e => console.log(e.stack));
  await p.route('http://core2/**', r => {
    const f = new URL(r.request().url()).pathname.slice(1);
    if (f === 'three.module.min.js') return r.fulfill({ contentType: 'text/javascript', body: zlib.gunzipSync(fs.readFileSync(path.join(__dirname, '../three.module.min.js.gz'))) });
    if (!f || !fs.existsSync(WEB + f)) return r.fulfill({ contentType: 'text/html', body: f ? '' : fs.readFileSync(WEB + 'index.html', 'utf8').replace(/<script[^]*?<\/script>/, '') });
    r.fulfill({ contentType: 'text/javascript', body: fs.readFileSync(WEB + f, 'utf8') + (EXTRA[f] ? `\nexport const __x = { ${EXTRA[f]} };` : '') });
  });
  await p.goto('http://core2/'); const { out, bgs } = await p.evaluate(inPage); await b.close();
  fs.mkdirSync(OUT, { recursive: true });
  for (const s of [...out, ...bgs]) { fs.writeFileSync(path.join(OUT, s.name + '.png'), Buffer.from(s.png.split(',')[1], 'base64')); delete s.png; }
  fs.writeFileSync(path.join(OUT, 'sprites.json'), JSON.stringify(out)); console.log(out.length, '張圖片');
})();
