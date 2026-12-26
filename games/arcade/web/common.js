// 所有 iPad 遊戲共用：連線 Core2、操作、設定面板、音效、提示
export const $ = id => document.getElementById(id);
export const cfg = Object.assign({ invY: false, invX: false, level: 0, touchMode: false, sound: true, vol: 70, lag: 120, blow: 35, aimPoint: true },
  JSON.parse(localStorage.getItem('sd_cfg') || '{}'));
export const saveCfg = () => localStorage.setItem('sd_cfg', JSON.stringify(cfg));
export const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
if (!(cfg.level >= 0 && cfg.level <= 3)) cfg.level = 0;

// ---------------- 四段難度（2~18 歲；每款遊戲的開始畫面和 ⚙︎ 設定裡選，全部共用同一個設定）----------------
// sens：傾斜幾度才到最大（越大越不敏感）；span：指向模式左右轉幾度到邊；dead：中間不動的範圍；smooth：反應速度；shakeG：搖多用力才算
export const LEVELS = [
  { name: '簡易', icon: '🐣', age: '2~6 歲', sens: 42, dead: 6, smooth: 3.5, shakeG: 1.35, span: 35 },
  { name: '普通', icon: '🙂', age: '7~12 歲', sens: 28, dead: 3, smooth: 6, shakeG: 1.5, span: 25 },
  { name: '困難', icon: '🔥', age: '13 歲以上', sens: 18, dead: 1, smooth: 11, shakeG: 1.7, span: 18 },
  { name: '超級困難', icon: '🌋', age: '高手挑戰', sens: 12, dead: .5, smooth: 16, shakeG: 1.9, span: 12 },
];
export const level = () => LEVELS[cfg.level];
const levelCbs = [];
export const onLevel = cb => levelCbs.push(cb);
export function setLevel(i) {
  cfg.level = i; saveCfg(); send('sg:' + LEVELS[i].shakeG); send('ps:' + LEVELS[i].span);
  document.querySelectorAll('.cm_lv').forEach(b => b.classList.toggle('on', +b.dataset.lv === i));
  levelCbs.forEach(cb => cb(i));
}
// 結算畫面的按鈕：只能在 iPad 上點（點 Core2 螢幕不會開新局，避免誤觸）
// overButtons(reset)：接上「再玩一次」和「挑戰更難」；overShown()：結算畫面出現時呼叫
export function overButtons(reset) {
  $('againBtn').onclick = reset;
  $('harderBtn').onclick = () => { setLevel(Math.min(LEVELS.length - 1, cfg.level + 1)); reset(); };
}
export function overShown() {
  const n = LEVELS[cfg.level + 1], h = $('harderBtn');
  h.style.display = n ? '' : 'none';
  if (n) h.textContent = `挑戰 ${n.icon} ${n.name}`;
  for (const b of [$('againBtn'), h]) { b.disabled = true; b.style.opacity = .4; }      // 剛結束的 1 秒不能點，避免誤觸
  setTimeout(() => { for (const b of [$('againBtn'), h]) { b.disabled = false; b.style.opacity = 1; } }, 1000);
}
export const levelButtons = (big) => `<div class="cm_lvs${big ? ' big' : ''}">${LEVELS.map((l, i) =>
  `<button class="cm_lv${i === cfg.level ? ' on' : ''}" data-lv="${i}">${l.icon} ${l.name}${big ? `<small>${l.age}</small>` : ''}</button>`).join('')}</div>`;
document.addEventListener('click', e => { const b = e.target.closest('.cm_lv'); if (b) setLevel(+b.dataset.lv); });

// ---------------- 共用樣式 ----------------
const css = `
html,body{margin:0;height:100%;overflow:hidden;font-family:-apple-system,Helvetica,sans-serif;color:#fff;
  -webkit-user-select:none;user-select:none;-webkit-touch-callout:none;touch-action:none}
html{background:#000}
canvas{display:block}
.panel{position:fixed;inset:0;display:flex;align-items:center;justify-content:center;background:rgba(0,0,10,.6);z-index:20}
.box{background:#0b1426;border:2px solid #3af;border-radius:18px;padding:26px 32px;text-align:center;max-width:560px;max-height:calc(100% - 16px);overflow-y:auto;box-sizing:border-box}
.box h1{margin:0 0 8px;font-size:42px;letter-spacing:2px;color:#7df}
.box p{margin:8px 0;font-size:18px;line-height:1.5;opacity:.92}
.btn{margin-top:14px;font-size:22px;padding:12px 34px;border-radius:30px;border:0;background:#3af;color:#001;font-weight:700}
.row{display:flex;justify-content:space-between;align-items:center;gap:20px;margin:12px 0;font-size:18px;text-align:left}
.hidden{display:none!important}
#cm_conn{position:fixed;left:16px;bottom:calc(env(safe-area-inset-bottom) + 10px);font-size:14px;opacity:.9;z-index:15;text-shadow:0 0 4px #000}
#cm_set,#cm_lvl,#cm_cal{z-index:30}
#cm_btns{position:fixed;right:10px;bottom:calc(env(safe-area-inset-bottom) + 4px);z-index:22;display:flex;gap:6px}
#cm_btns button{font-size:28px;background:none;border:0;color:#fff;opacity:.75;text-shadow:0 0 4px #000}
#cm_hint{position:fixed;left:50%;bottom:calc(env(safe-area-inset-bottom) + 10px);transform:translateX(-50%);font-size:15px;opacity:.85;z-index:15}
.cm_lvs{display:flex;gap:8px;justify-content:center;flex-wrap:wrap}
.cm_lv{font-size:18px;padding:10px 16px;border-radius:16px;border:2px solid #3af;background:rgba(0,0,0,.3);color:#fff;font-weight:700}
.cm_lv.on{background:#3af;color:#001}
.cm_lvs.big .cm_lv{font-size:24px;padding:14px 22px;display:flex;flex-direction:column;align-items:center;gap:2px}
.cm_lvs.big small{font-size:13px;font-weight:400;opacity:.8}
.cm_touchbtn{position:fixed;width:110px;height:110px;border-radius:55px;border:3px solid #f66;background:rgba(255,80,80,.25);
  color:#fff;font-size:19px;font-weight:700;z-index:15}
`;

// ---------------- 共用畫面元件 ----------------
// opts.game：送給 Core2 的遊戲代號；opts.extra：設定面板多的列（HTML）；opts.touchButtons：[{id,label,right,bottom}]
export function setupUI(opts = {}) {
  const st = document.createElement('style'); st.textContent = css + (opts.css || ''); document.head.appendChild(st);
  const div = document.createElement('div');
  div.innerHTML = `
<div id="cm_conn">連線中…</div>
<div id="cm_hint" class="hidden">🔇 點 iPad 畫面，打開音效。</div>
<div id="cm_btns">${opts.menu === false ? '' : '<button id="cm_home">⌂</button>'}<button id="cm_lvbtn">◎</button><button id="cm_gear">⚙︎</button></div>
<div id="cm_lvl" class="panel hidden"><div class="box" style="min-width:380px">
  <h1 style="font-size:30px">水平儀</h1>
  <canvas id="cm_bub" width="440" height="440" style="width:220px;height:220px;display:block;margin:0 auto"></canvas>
  <p id="cm_bubv"></p>
  <p>1. 用你要玩的方式拿好 Core2。<br>2. 點「設為水平」。</p>
  <button class="btn" id="cm_zero" style="background:#fc4">設為水平</button><br>
  <p style="font-size:15px;opacity:.8">方向錯了，例如向右傾斜，畫面向左移動：點「校正方向」。</p>
  <button class="btn" id="cm_calgo" style="font-size:18px;padding:10px 22px">校正方向</button>
  <button class="btn" id="cm_lvclose" style="font-size:18px;padding:10px 22px">關閉</button>
</div></div>
<div id="cm_cal" class="panel hidden"><div class="box" style="min-width:380px">
  <h1 style="font-size:30px">校正方向</h1>
  <p id="cm_calstep" style="opacity:.7"></p>
  <p id="cm_caltext" style="font-size:24px;font-weight:700"></p>
  <div id="cm_calbar" style="height:14px;border-radius:7px;background:#234;margin:10px 30px;overflow:hidden"><div style="height:100%;width:0;background:#3af"></div></div>
  <button class="btn" id="cm_calok">完成</button><br>
  <button class="btn" id="cm_calx" style="font-size:16px;padding:8px 20px;background:#555">取消</button>
</div></div>
<div id="cm_set" class="panel hidden"><div class="box" style="min-width:380px">
  <h1 style="font-size:30px">設定</h1>
  <div class="row"><span>音效</span><input type="checkbox" id="cm_sound"></div>
  <div class="row"><span>音量</span><input type="range" id="cm_vol" min="0" max="100" step="5"></div>
  <div class="row"><span>上下反轉</span><input type="checkbox" id="cm_invY"></div>
  <div class="row"><span>左右反轉</span><input type="checkbox" id="cm_invX"></div>
  ${opts.menu === false ? '' : `<div class="row"><span>難度</span>${levelButtons(false)}</div>`}
  <div class="row"><span>沒有 Core2 時，用手指操作</span><input type="checkbox" id="cm_touchMode"></div>
  ${opts.extra || ''}
  <button class="btn" id="cm_close">關閉</button>
</div></div>
${(opts.touchButtons || []).map(b => `<button id="${b.id}" class="cm_touchbtn hidden" style="right:${b.right}px;bottom:${b.bottom}px">${b.label}</button>`).join('')}`;
  document.body.appendChild(div);
  if ($('cm_home')) $('cm_home').onclick = () => { send('g:menu'); location.href = '/'; };
  $('cm_gear').onclick = () => $('cm_set').classList.remove('hidden');
  $('cm_close').onclick = () => { $('cm_set').classList.add('hidden'); opts.onSettings && opts.onSettings(); };
  // 水平儀與校正方向（以前用 Core2 的 B／C 鍵，現在都在 iPad 上點）
  $('cm_lvbtn').onclick = () => { $('cm_lvl').classList.remove('hidden'); drawBubble(); };
  $('cm_lvclose').onclick = () => $('cm_lvl').classList.add('hidden');
  $('cm_zero').onclick = () => { send('zero'); $('cm_zero').animate([{ transform: 'scale(1.15)' }, { transform: 'scale(1)' }], 250); };
  $('cm_calgo').onclick = () => { $('cm_lvl').classList.add('hidden'); send('cal'); };
  $('cm_calok').onclick = () => send('calok');
  $('cm_calx').onclick = () => send('calx');
  for (const k of ['invY', 'invX', 'touchMode', 'sound']) {
    $('cm_' + k).checked = cfg[k];
    $('cm_' + k).onchange = e => { cfg[k] = e.target.checked; saveCfg(); applyVol(); showTouch(); };
  }
  $('cm_vol').value = cfg.vol; $('cm_vol').oninput = e => { cfg.vol = +e.target.value; saveCfg(); applyVol(); };
  const showTouch = () => (opts.touchButtons || []).forEach(b => $(b.id).classList.toggle('hidden', !cfg.touchMode));
  showTouch();
  // 手指模式的按鈕
  for (const b of opts.touchButtons || []) {
    $(b.id).addEventListener('touchstart', e => { e.preventDefault(); e.stopPropagation(); touchBtn[b.id] = true; if (b.onPress) b.onPress(); });
    $(b.id).addEventListener('touchend', e => { touchBtn[b.id] = false; });
    $(b.id).addEventListener('mousedown', () => { touchBtn[b.id] = true; if (b.onPress) b.onPress(); });
    $(b.id).addEventListener('mouseup', () => { touchBtn[b.id] = false; });
  }
  connect(opts.game || 'menu');
  setInterval(() => $('cm_hint').classList.toggle('hidden', !cfg.sound || (ac && ac.state === 'running')), 300);
}
export const touchBtn = {};

// ---------------- 連線 Core2 ----------------
// input.r / p：左右、前後角度（度）；w：指向（陀螺儀算的左右轉動角度）；f：按住螢幕；c：校正中；a：晃動量；b：吹氣音量（-1 = 麥克風沒開）
export const input = { r: 0, p: 0, w: 0, f: false, c: 0, a: 0, b: -1, k: 0, connected: false };
let taps = 0, shakes = [], shakeDirs = [], ws = null, gameId = 'menu', lastK = null;
export const popTap = () => { const n = taps; taps = 0; return n > 0; };
export const popShakes = () => { const s = shakes; shakes = []; shakeDirs = []; return s; };   // 每次搖的時間（音訊時鐘，秒）
// 同上，再加上搖的方向 d：'L' 'R' 'U' 'D'（左右反轉時 L/R 對調）；null＝不知道方向（手指模式、鍵盤 s）
export const popShakesDir = () => { const s = shakes.map((t, i) => ({ t, d: shakeDirs[i] || null })); shakes = []; shakeDirs = []; return s; };
const pushShake = (d = null) => { shakes.push(audioNow()); shakeDirs.push(cfg.invX && d ? ({ L: 'R', R: 'L' })[d] || d : d); };
export const send = m => { if (ws && ws.readyState === 1) ws.send(m); };
function connect(id) {
  gameId = id;
  const host = location.hostname || '192.168.4.1';
  try { ws = new WebSocket(`ws://${host}:81/`); } catch (e) { setTimeout(() => connect(id), 1500); return; }
  ws.onopen = () => { input.connected = true; $('cm_conn').textContent = '● Core2 已連線'; $('cm_conn').style.color = '#6f6'; send('g:' + gameId); send('sg:' + level().shakeG); send('ps:' + level().span); };
  ws.onclose = () => { input.connected = false; $('cm_conn').textContent = '○ Core2 沒有連線。正在重新連線…'; $('cm_conn').style.color = '#f96'; setTimeout(() => connect(id), 1200); };
  ws.onerror = () => ws.close();
  ws.onmessage = ev => {
    let d; try { d = JSON.parse(ev.data); } catch (e) { return; }
    if ('k' in d) {                         // 搖一搖（Core2 偵測到就馬上送）
      if (lastK !== null && d.k > lastK) for (let i = 0; i < Math.min(5, d.k - lastK); i++) pushShake(d.d || null);
      lastK = d.k;
    }
    if ('r' in d) {
      input.r = d.r; input.p = d.p; input.w = d.w || 0; input.f = !!d.f; input.a = d.a || 0; input.b = d.b ?? -1;
      if (d.t) taps++;
      if ((d.c || 0) !== input.c) { input.c = d.c || 0; showCal(); }
      if (input.c >= 2) $('cm_calbar').firstChild.style.width = Math.min(100, (d.ca || 0) / 18 * 100) + '%';
    }
  };
}
// 校正方向的步驟（Core2 送來目前第幾步）
const CAL_TEXT = {
  1: '用你要玩的方式拿好 Core2。<br>然後點「完成」。',
  2: '把 Core2 向右傾斜。<br>停住，不要動。',
  3: '把 Core2 轉回中間。',
  4: '把 Core2 向前傾斜。<br>上緣遠離你。停住，不要動。',
};
function showCal() {
  const c = input.c;
  $('cm_cal').classList.toggle('hidden', !c);
  if (!c) return;
  $('cm_calstep').textContent = `第 ${c === 1 ? 1 : c === 2 ? 2 : 3} 步，共 3 步`;
  $('cm_caltext').innerHTML = CAL_TEXT[c];
  $('cm_calok').style.display = c === 1 ? '' : 'none';
  $('cm_calbar').style.display = c === 2 || c === 4 ? '' : 'none';
  $('cm_calbar').firstChild.style.width = '0';
}
// 水平儀：泡泡在中間＝水平。外圈＝傾斜 30 度
function drawBubble() {
  if ($('cm_lvl').classList.contains('hidden')) return;
  const cv = $('cm_bub'), g = cv.getContext('2d'), R = 200, c = 220;
  g.clearRect(0, 0, 440, 440);
  g.fillStyle = '#0e2a1a'; g.beginPath(); g.arc(c, c, R, 0, 7); g.fill();
  g.strokeStyle = '#6c8'; g.lineWidth = 4;
  for (const r of [R, R * .5, R * .1]) { g.beginPath(); g.arc(c, c, r, 0, 7); g.stroke(); }
  g.beginPath(); g.moveTo(c - R, c); g.lineTo(c + R, c); g.moveTo(c, c - R); g.lineTo(c, c + R); g.stroke();
  const x = clamp(input.r / 30, -1, 1), y = clamp(input.p / 30, -1, 1);
  const level = Math.abs(input.r) < 3 && Math.abs(input.p) < 3;
  g.fillStyle = level ? '#7dff9a' : '#ffd54a';
  g.beginPath(); g.arc(c + x * R * .9, c - y * R * .9, 34, 0, 7); g.fill();
  $('cm_bubv').textContent = input.connected ? `左右 ${input.r.toFixed(0)}°　前後 ${input.p.toFixed(0)}°${level ? '　✓ 水平' : ''}` : 'Core2 沒有連線。';
  requestAnimationFrame(drawBubble);
}
addEventListener('pagehide', () => { if (gameId === 'tree') send('mic:0'); });
// 手指模式：在畫面空白處拖曳＝傾斜
const drag = { on: false, x: 0, y: 0, ox: 0, oy: 0 };
addEventListener('touchstart', e => {
  if (!cfg.touchMode || e.target.closest('button,input,.box,.ui')) return;
  const t = e.touches[0]; drag.on = true; drag.ox = t.clientX; drag.oy = t.clientY;
}, { passive: true });
addEventListener('touchmove', e => { if (!drag.on) return; const t = e.touches[0]; drag.x = (t.clientX - drag.ox) / 4; drag.y = (t.clientY - drag.oy) / 4; }, { passive: true });
addEventListener('touchend', () => { drag.on = false; drag.x = drag.y = 0; });
export const keys = {};
addEventListener('keydown', e => { keys[e.key] = true; if (e.key === 'Enter') taps++; if (e.key === 's') pushShake();
  const kd = { h: 'L', l: 'R', k: 'U', j: 'D' }[e.key]; if (kd) pushShake(kd); });   // 測試用：h/l/k/j＝往左/右/上/下甩
addEventListener('keyup', e => keys[e.key] = false);
// 讀操作：x 往右為正、y 往上為正（-1 ~ 1）；fire = 按住
// 依難度：中間有不動區、傾斜要多少度才到底、反應快慢（簡易＝慢慢跟上，不會抖）
const sm = { x: 0, y: 0, t: 0 };
// opts.point：左右用「指向」（像遙控器轉動 Core2）而不是左右傾斜
export function readControl(fireBtn, opts = {}) {
  const L = level();
  let x, y, fire;
  const dz = v => Math.sign(v) * Math.max(0, Math.abs(v) - L.dead) / (L.sens - L.dead);
  if (cfg.touchMode) { x = drag.x / L.sens; y = drag.y / L.sens; fire = !!touchBtn[fireBtn]; }
  else if (opts.point) { x = input.w / L.span; y = dz(input.p); fire = input.f; }
  else { x = dz(input.r); y = dz(input.p); fire = input.f; }
  if (keys.ArrowLeft) x = -1; if (keys.ArrowRight) x = 1;
  if (keys.ArrowUp) y = -1; if (keys.ArrowDown) y = 1;
  if (keys[' ']) fire = true;
  if (cfg.invX) x = -x;
  if (cfg.invY) y = -y;
  x = clamp(x, -1, 1); y = clamp(-y, -1, 1);
  const now = performance.now(), dt = Math.min(.1, (now - (sm.t || now)) / 1000); sm.t = now;
  const k = 1 - Math.exp(-dt * (opts.point ? Math.max(12, L.smooth) : L.smooth));
  sm.x += (x - sm.x) * k; sm.y += (y - sm.y) * k;
  return { x: sm.x, y: sm.y, fire };
}

// ---------------- 音效（即時合成）----------------
export let ac = null;
let master = null, noiseBuf = null;
export function audioInit() {
  if (!ac) {
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) return;
    ac = new AC();
    master = ac.createGain(); master.connect(ac.destination);
    noiseBuf = ac.createBuffer(1, ac.sampleRate, ac.sampleRate);
    const d = noiseBuf.getChannelData(0);
    for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
  }
  if (ac.state !== 'running') ac.resume();
  applyVol();
}
for (const ev of ['touchstart', 'pointerdown', 'keydown']) addEventListener(ev, audioInit, { passive: true });
function applyVol() { if (master) master.gain.value = cfg.sound ? (cfg.vol / 100) * .9 : 0; }
export const audioOK = () => ac && ac.state === 'running' && cfg.sound;
export const audioNow = () => (ac ? ac.currentTime : performance.now() / 1000);
export const out = () => master;
function env(g, t, a, peak, dec) {
  g.gain.setValueAtTime(0.0001, t);
  g.gain.exponentialRampToValueAtTime(peak, t + a);
  g.gain.exponentialRampToValueAtTime(0.0001, t + a + dec);
}
export function noise(t, dur, f0, f1, peak, q = 1, type = 'lowpass', dest) {
  if (!ac) return;
  const src = ac.createBufferSource(); src.buffer = noiseBuf; src.playbackRate.value = .5 + Math.random();
  const f = ac.createBiquadFilter(); f.type = type; f.Q.value = q;
  f.frequency.setValueAtTime(f0, t); f.frequency.exponentialRampToValueAtTime(f1, t + dur);
  const g = ac.createGain(); env(g, t, .005, peak, dur);
  src.connect(f).connect(g).connect(dest || master); src.start(t); src.stop(t + dur + .05);
}
export function tone(t, type, f0, f1, dur, peak, attack = .004, dest) {
  if (!ac) return;
  const o = ac.createOscillator(); o.type = type;
  o.frequency.setValueAtTime(f0, t); o.frequency.exponentialRampToValueAtTime(f1, t + dur);
  const g = ac.createGain(); env(g, t, attack, peak, dur);
  o.connect(g).connect(dest || master); o.start(t); o.stop(t + dur + .05);
}
// 雪橇鈴鐺聲：幾個高頻金屬泛音
export function jingle(t, peak = .12) {
  if (!ac) return;
  for (let i = 0; i < 3; i++) {
    const f = 2600 + Math.random() * 1800;
    tone(t + i * .012, 'triangle', f, f * .98, .22, peak);
    tone(t + i * .012, 'sine', f * 1.51, f * 1.5, .15, peak * .5);
  }
  noise(t, .08, 9000, 6000, peak * .6, 1, 'highpass');
}
// 音樂盒／鐘琴音色
export function bell(t, freq, dur = .9, peak = .18, dest) {
  tone(t, 'sine', freq, freq, dur, peak, .003, dest);
  tone(t, 'sine', freq * 2.76, freq * 2.76, dur * .35, peak * .3, .002, dest);
  tone(t, 'triangle', freq * 2, freq * 2, dur * .5, peak * .25, .003, dest);
}

// ---------------- 《Jingle Bells》副歌（J. L. Pierpont 1857，公有領域）----------------
// [音名, 拍數]；4/4 拍，G 大調
const N = { D4: 293.66, G4: 392.0, A4: 440.0, B4: 493.88, C5: 523.25, D5: 587.33, E5: 659.25 };
const M1 = [['B4', 1], ['B4', 1], ['B4', 2], ['B4', 1], ['B4', 1], ['B4', 2], ['B4', 1], ['D5', 1], ['G4', 1.5], ['A4', .5], ['B4', 4]];
const M2 = [['C5', 1], ['C5', 1], ['C5', 1.5], ['C5', .5], ['C5', 1], ['B4', 1], ['B4', 1], ['B4', .5], ['B4', .5]];
export const JINGLE = [...M1, ...M2, ['B4', 1], ['A4', 1], ['A4', 1], ['B4', 1], ['A4', 2], ['D5', 2],
  ...M1, ...M2, ['D5', 1], ['D5', 1], ['C5', 1], ['A4', 1], ['G4', 4]].map(([n, b]) => [N[n], b]);
// 每小節的和弦根音（低音伴奏用）
export const JINGLE_BASS = ['G', 'G', 'G', 'G', 'C', 'G', 'A', 'D', 'G', 'G', 'G', 'G', 'C', 'G', 'D', 'G']
  .map(n => ({ G: 98.0, C: 130.81, A: 110.0, D: 146.83 })[n]);
