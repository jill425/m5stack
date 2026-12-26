// CORE2 GAMES 的 iPad 畫面：連線、選單、分數。每款遊戲的 3D 畫面在 race.js、space.js、snow.js、run.js
import * as THREE from '/three.module.min.js';
import { $, clamp, show, fmt, setT, EV } from '/core.js';
import { car, initSound, running, say, nextVoice, voiceName, setVolume, sfx } from '/sound.js';
import * as race from '/race.js';
import * as space from '/space.js';
import * as snow from '/snow.js';
import * as run from '/run.js';

const GAMES = [race, space, snow, run];
const M = { MENU: 0, SETUP: 1, PLAY: 2, PAUSED: 3, RESULT: 4, LINK: 5, READY: 6, SETTINGS: 7 };     // 和 main.cpp 相同
const INFO = [['🏎️', '打檔賽車'], ['🚀', '太空射擊'], ['⛄', '打雪人'], ['🏃', '無限跑酷']], LEVEL = ['簡單', '普通', '困難'];
let S = { gm: 0, m: M.MENU, jy: 0, vo: 6, st: 0, h: 2, b: 0 }, ws = null, linked = false, at = 0;

const renderer = new THREE.WebGLRenderer({ canvas: $('gl'), antialias: true, powerPreference: 'high-performance' });
renderer.setPixelRatio(Math.min(devicePixelRatio || 1, 1.75));
function resize() {
  renderer.setSize(innerWidth, innerHeight, false); $('gl').style.width = innerWidth + 'px'; $('gl').style.height = innerHeight + 'px';
  for (const g of GAMES) { g.cam.aspect = innerWidth / innerHeight; g.fit?.(); g.cam.updateProjectionMatrix(); }
}
addEventListener('resize', resize); resize();

// ---------------------------------------------------------------- 連線
const report = () => ws && ws.readyState === 1 && ws.send(running() ? 's1' : 's0');
function connect() {
  ws = new WebSocket(`ws://${location.hostname || '192.168.4.1'}:81/`);
  ws.onopen = () => { linked = true; report(); show($('conn'), false); race.relink(); };
  ws.onclose = () => { linked = false; car.on = false; $('conn').textContent = '沒有連接 Core2。正在重新連接…'; show($('conn'), true); setTimeout(connect, 1000); };
  ws.onerror = () => ws.close();
  ws.onmessage = e => { let d; try { d = JSON.parse(e.data); } catch { return; } onState(d); };
}
setInterval(report, 1000);

function onState(d) {
  const newRound = d.gm !== S.gm || (d.m === M.PLAY && S.m !== M.PLAY && S.m !== M.PAUSED);
  S = d; at = performance.now();
  setVolume(d.vo / 10);
  if (newRound) { GAMES[d.gm].reset?.(); banner(''); }
  GAMES[d.gm].state(d);
  if (d.gm && d.ev) events(d.ev, d.gm);
}
function events(e, gm) {
  if (e & EV.SHOOT) gm === 2 ? sfx.toss() : sfx.laser();
  if (e & EV.JUMP) sfx.jump(); if (e & EV.SLIDE) sfx.slide(); if (e & EV.MOVE) sfx.move();
  if (e & EV.HIT) sfx.hit(); if (e & EV.PICK) sfx.pick(); if (e & EV.WARN) sfx.warn();
  if (e & EV.KILL) gm === 2 ? sfx.splat() : sfx.boom(false);
  if (e & EV.BIGKILL) sfx.boom(true);
  if (e & EV.POWER) sfx.power();
  if (e & EV.LEVEL) { sfx.level(); banner(gm === 1 ? `第 ${S.g.sec} 區` : gm === 2 ? `第 ${S.g.w} 波` : `${S.g.zn * 500} 公尺！`); }
  if (e & EV.BOSS) { sfx.boss(); banner('母艦來了！'); }
  if (e & EV.HURT) { sfx.hurt(); fade(gm === 2 ? $('splat') : $('flash'), gm === 2 ? 900 : 450); }
  if (e & EV.OVER) sfx.over();
  GAMES[gm].event?.(e);
}
const fade = (el, ms) => { el.style.transition = 'none'; el.style.opacity = .95; el.offsetWidth; el.style.transition = `opacity ${ms}ms`; el.style.opacity = 0; };
let bannerT = 0;
function banner(t) { clearTimeout(bannerT); if (t) { $('banner').textContent = t; bannerT = setTimeout(() => $('banner').style.opacity = 0, 1400); } $('banner').style.opacity = t ? 1 : 0; }

// ---------------------------------------------------------------- 選單和分數
const STAGE = ['森林', '沙漠', '雪地', '夜晚'], MEDAL = ['完成', '🥉 銅牌', '🥈 銀牌', '🥇 金牌'];
const STEP = ['放開搖桿。', '把搖桿推到右邊，不要放開。', '把搖桿推到上面，不要放開。', '用玩遊戲的方式拿好 Core2，保持水平。', '像方向盤一樣，把 Core2 向右轉。'];
const HOW = [['', ''], ['傾斜 Core2：飛行。按住螢幕：射擊。', '搖桿：飛行。按住螢幕或搖桿：射擊。'], ['傾斜 Core2：瞄準。點螢幕：丟雪球。', '搖桿：瞄準。按下搖桿：丟雪球。'],
  ['在 Core2 上滑動。左右：換跑道。上：跳。下：滑。', '搖桿左右：換跑道。上：跳。下：滑。']];
let infoHtml = '';
function info(html) { if (html === infoHtml) return; infoHtml = html; $('infoBox').innerHTML = html; show($('info'), !!html); }
function drawHud() {
  const inGame = S.m === M.PLAY || S.m === M.PAUSED;
  show($('race'), S.gm === 0 && inGame); show($('arcade'), S.gm > 0 && inGame);
  show($('cross'), S.gm === 2 && S.m === M.PLAY); 
  if (S.gm && inGame && S.g) {
    const g = S.g; setT($('score'), String(S.sc));
    show($('life'), S.gm === 1); show($('hearts'), S.gm !== 1); show($('boss'), S.gm === 1 && space.boss.on);
    if (S.gm === 1) { $('life').firstChild.style.width = S.lf + '%'; $('life').firstChild.style.background = S.lf > 30 ? '#35e06a' : '#ff6a2b'; setT($('label'), `第 ${g.sec} 區${g.tr ? '　⚡三連發' : ''}`); }
    else { const max = S.gm === 2 ? 5 : g.mh; setT($('hearts'), '❤️'.repeat(g.hp) + '🤍'.repeat(max - g.hp)); setT($('label'), S.gm === 2 ? `第 ${g.w} 波${g.cb > 1 ? `　連擊 x${Math.min(5, g.cb)}` : ''}` : `${Math.floor(g.d)} 公尺${g.sh ? '　🛡️' : ''}${g.mg ? '　🧲' : ''}`); }
  }
  const nb = S.nb ? '<p style="color:#35e06a;font-weight:700">新紀錄！</p>' : '';
  if (S.m === M.PAUSED) info('<h1>暫停</h1><p>點 Core2 的螢幕，繼續。<br>按 A，離開。</p>');
  else if (S.m === M.RESULT && S.gm === 0) info(`<h2>${STAGE[S.st]}</h2><h1>${MEDAL[S.md]}</h1><div class="big">${fmt(S.t)}</div>${nb || `<p style="color:#ff6a2b;font-weight:700">比最佳紀錄慢 ${(S.t - S.b).toFixed(2)} 秒</p>`}<p>點 Core2 的螢幕，再玩一次。按 A，離開。</p>`);
  else if (S.m === M.RESULT) info(`<h2>${INFO[S.gm][1]}　${LEVEL[S.lv]}</h2><div class="big">${S.sc}</div>${nb || `<p class="dim">最高分 ${S.b}</p>`}<p>點 Core2 的螢幕，再玩一次。按 A，離開。</p>`);
  else if (S.m === M.SETUP) info(`<h2>設定${S.q % 10 < 3 ? '搖桿' : '傾斜'}</h2><h1 style="font-size:38px">${STEP[S.q % 10]}</h1><p>然後點 Core2 的螢幕。</p>${S.q >= 10 ? '<p style="color:#ff6a2b">方向不正確。請再做一次。</p>' : ''}`);
  else if (S.m === M.SETTINGS) info('<h1>設定</h1><p>請看 Core2 的螢幕。</p>');
  else if (S.m === M.READY && S.gm === 0) { const t = race.getTrack(); info(`<h2>打檔賽車</h2><h1>${STAGE[S.st]}</h1><div class="big">${fmt(S.b)}</div><p class="dim">${t ? `🥇 ${fmt(t.gold, 1)}　🥈 ${fmt(t.silver, 1)}　🥉 ${fmt(t.bronze, 1)}` : '…'}</p><p>換檔：<b>${['上推升檔，下推降檔', 'H 型 1 到 6 檔', '自動'][S.h]}</b>　輔助：<b>${S.as ? '開' : '關'}</b></p>${S.jy ? '' : '<p class="dim">接上 Joystick2，就可以自己打檔。</p>'}`); }
  else if (S.m === M.READY) info(`<h2>${INFO[S.gm][0]}</h2><h1>${INFO[S.gm][1]}</h1><p>難度：<b>${LEVEL[S.lv]}</b>　<span class="dim">最高分 ${S.b}</span></p><p>${HOW[S.gm][S.jy]}</p>`);
  else if (S.m === M.MENU || S.m === M.LINK) info(`<h2>選一款遊戲</h2><div class="cards">${INFO.map(([e, n], i) => `<div class="${i === S.gm ? 'on' : ''}"><b>${e}</b>${n}</div>`).join('')}</div><p class="dim">${S.jy ? '搖桿已連接。按下搖桿，選擇遊戲。' : '在 Core2 的螢幕點一款遊戲。'}</p>`);
  else info('');
}

// ---------------------------------------------------------------- 主迴圈
let last = performance.now();
function frame(now) {
  requestAnimationFrame(frame);
  const dt = clamp((now - last) / 1000, .001, .05); last = now;
  const g = GAMES[S.gm];
  if (S.gm || S.m !== M.PLAY) car.on = false;
  g.frame(dt, now, linked, S.m === M.PLAY ? clamp((now - at) / 1000, 0, .12) : 0, S.m === M.PLAY && linked);
  if (S.gm === 2) { const [x, y] = snow.cross(); $('cross').style.left = x * innerWidth + 'px'; $('cross').style.top = y * innerHeight + 'px'; }
  if (S.gm === 1) $('boss').firstChild.style.width = space.boss.hp + '%';
  drawHud();
  renderer.render(g.scene, g.cam);
}
$('voiceBtn').textContent = voiceName();
$('voiceBtn').onclick = () => { nextVoice(); $('voiceBtn').textContent = voiceName(); say('左，三檔', 'left 3'); };
$('startBtn').onclick = () => { initSound(); say('準備好了', 'ready'); show($('start'), false); setTimeout(report, 200); };
addEventListener('touchend', () => { if (!running() && $('start').classList.contains('hide')) initSound(); });
document.addEventListener('gesturestart', e => e.preventDefault());
connect(); requestAnimationFrame(frame);
window.__dbg = { onState, renderer };
