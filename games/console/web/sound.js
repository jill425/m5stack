// 賽車的聲音：和 carsound.h 使用相同的方法，但是 iPad 的喇叭比較大，所以保留低音，並使用立體聲。
// Core2 的網頁不是 https，不能用 AudioWorklet，所以使用 ScriptProcessor。
export const car = { on: false, rev: .12, speed: 0, throttle: false, limiter: false, skid: false, gravel: false, up: 0, down: 0, pan: 0 };
let ac = null, master;
const TAU = Math.PI * 2, sine = new Float32Array(257), fire = new Float32Array(257);
for (let i = 0; i <= 256; i++) {
  const t = i / 256;
  sine[i] = Math.sin(t * TAU);
  fire[i] = (Math.exp(-5 * t) * Math.sin(TAU * (2.2 * t + .1)) + .55 * Math.exp(-3 * t) * Math.sin(TAU * 5 * t) + .25 * Math.sin(TAU * t)) * (1 - t);
}
const look = (t, p) => { const f = p * 256, i = f | 0; return t[i] + (t[i + 1] - t[i]) * (f - i); };
const frac = v => v - Math.floor(v), noise = () => Math.random() * 2 - 1;
const CYL = [1, .78, .93, .7];

export function makeSynth(rate) {
  const k = 16000 / rate, dt = 1 / rate;      // 係數原本是給 16 kHz 使用
  const K = c => 1 - Math.pow(1 - c, k), D = c => Math.pow(c, k);
  const kr = K(.0022), kl = K(.002), klim = K(.02), ksp = K(.00025), kh = K(.35), kp = K(.45), ks = K(.001), kg = K(.18), khp = K(.004), ksub = K(.03);
  const dBlow = D(.99965), dPop = D(.9965), dSt = D(.985);
  let r = .12, load = 0, ph = 0, cyl = 0, jit = 1, limPh = 0, limA = 1, lp = 0, hp = 0, gp = 0, spool = 0, tp = 0, hl = 0, blow = 0, bp = 0,
    pops = 0, popA = 0, popLp = 0, sk = 0, gr = 0, skP = 0, skW = 0, grLp = 0, st = 0, up = car.up, down = car.down, was = false, vol = 0, sub = 0, w = 0, nk = 0;
  return (L, R, n) => {
    if (up !== car.up) { up = car.up; blow = 1; pops = .1; }
    if (down !== car.down) { down = car.down; pops = .35; }
    if (was && !car.throttle) pops = Math.max(pops, .45);
    was = car.throttle;
    const skT = car.skid ? 1 : 0, grT = car.gravel ? 1 : 0, spd = car.speed, pan = car.pan * .35;
    for (let i = 0; i < n; i++) {
      vol += ((car.on ? 1 : 0) - vol) * ks;
      r += (car.rev - r) * kr;
      load += ((car.throttle ? 1 : .25) - load) * kl;
      let cut = 1;
      if (car.limiter) { limPh = frac(limPh + 17 * dt); if (limPh > .55) cut = .25; }
      limA += (cut - limA) * klim;
      const rpm = 1100 + r * 6900;
      ph += rpm / 30 * dt;
      if (ph >= 1) { ph -= 1; cyl = (cyl + 1) & 3; jit = 1 + .12 * noise(); }
      nk += k; if (nk >= 1) { nk -= 1; w = noise(); }      // 雜音保持 16 kHz 的音色
      const p2 = (cyl + ph) * .25;
      let e = look(fire, ph) * CYL[cyl] * jit + .4 * look(sine, p2) + .28 * look(sine, frac(p2 * 2)) + w * .13 * load * (.4 + r);
      e *= (.75 + 1.9 * load * (.5 + .5 * r)) * limA;
      e = e / (1 + Math.abs(e));
      lp += (e - lp) * K1(.26 + .42 * r * load, k);
      sub += (lp - sub) * ksub;
      let y = (lp + sub * .7) * (.45 + .35 * load);
      gp = frac(gp + (180 + spd * 27) * dt);
      y += look(sine, gp) * .075 * Math.min(spd / 25, 1) * (.4 + .6 * load);
      spool += ((car.throttle ? r * r : 0) - spool) * ksp;
      tp = frac(tp + (1500 + spool * 2600) * dt);
      const hiss = w - hl; hl += (w - hl) * kh;
      y += look(sine, tp) * .03 * spool;
      if (blow > .001) { bp = frac(bp + 28 * dt); y += hiss * blow * .22 * (.7 + .3 * look(sine, bp)); blow *= dBlow; }
      if (pops > 0) { pops -= dt; if (r > .45 && Math.random() < k / 2048) popA = .6 + .4 * Math.random(); }
      if (popA > .002) { popLp += (w - popLp) * kp; y += popLp * popA * 1.3; popA *= dPop; }
      sk += (skT - sk) * ks; gr += (grT - gr) * ks;
      let side = 0;
      if (sk > .01) {
        skW = frac(skW + 7 * dt); skP = frac(skP + (840 + 90 * look(sine, skW)) * dt);
        side += (look(sine, skP) * .3 + look(sine, frac(skP * 2)) * .18 + hiss * .3) * sk * .4;
      }
      if (gr > .01) {
        grLp += (w - grLp) * kg;
        if (Math.random() < k / 256) st = 1;
        st *= dSt;
        side += (grLp * 1.1 + hiss * st * .9) * gr * Math.min(spd / 12, 1) * .5;
      }
      y += side + hiss * .05 * Math.min(spd / 60, 1);        // 風聲
      y /= 1 + .35 * Math.abs(y);
      hp += (y - hp) * khp;
      y = (y - hp) * .62 * vol;
      L[i] = y * (1 - pan); R[i] = y * (1 + pan);
    }
  };
}
const K1 = (c, k) => 1 - Math.pow(1 - c, k);

export const running = () => !!ac && ac.state === 'running';
export function initSound() {
  if (ac) { ac.resume(); return; }
  const AC = window.AudioContext || window.webkitAudioContext;
  if (!AC) return;
  ac = new AC();
  const comp = ac.createDynamicsCompressor();
  master = ac.createGain(); master.gain.value = .8;
  master.connect(comp); comp.connect(ac.destination);
  const node = ac.createScriptProcessor(1024, 0, 2), synth = makeSynth(ac.sampleRate);
  node.onaudioprocess = ev => synth(ev.outputBuffer.getChannelData(0), ev.outputBuffer.getChannelData(1), 1024);
  node.connect(master);
  window._keep = node;                          // Safari 會回收沒有人用的節點
  ac.resume();
}
export function setVolume(v) { if (master) master.gain.value = v; }
export function tone(f, ms, vol = .22, type = 'square', delay = 0) {
  if (!running()) return;
  const t = ac.currentTime + delay, o = ac.createOscillator(), g = ac.createGain();
  o.type = type; o.frequency.value = f;
  g.gain.setValueAtTime(vol, t); g.gain.setValueAtTime(vol, t + ms / 1000 * .7); g.gain.linearRampToValueAtTime(0, t + ms / 1000);
  o.connect(g); g.connect(master); o.start(t); o.stop(t + ms / 1000 + .02);
}

// 其他遊戲的音效
function sweep(f0, f1, ms, vol = .2, type = 'square', delay = 0) {
  if (!running()) return;
  const t = ac.currentTime + delay, o = ac.createOscillator(), g = ac.createGain();
  o.type = type; o.frequency.setValueAtTime(f0, t); o.frequency.exponentialRampToValueAtTime(f1, t + ms / 1000);
  g.gain.setValueAtTime(vol, t); g.gain.exponentialRampToValueAtTime(.001, t + ms / 1000);
  o.connect(g); g.connect(master); o.start(t); o.stop(t + ms / 1000);
}
let nbuf = null;
function hiss(f0, f1, ms, vol = .4, type = 'lowpass') {
  if (!running()) return;
  if (!nbuf) { nbuf = ac.createBuffer(1, ac.sampleRate, ac.sampleRate); const d = nbuf.getChannelData(0); for (let i = 0; i < d.length; i++) d[i] = noise(); }
  const t = ac.currentTime, s = ac.createBufferSource(), f = ac.createBiquadFilter(), g = ac.createGain();
  s.buffer = nbuf; s.loop = true; f.type = type; f.frequency.setValueAtTime(f0, t); f.frequency.exponentialRampToValueAtTime(f1, t + ms / 1000);
  g.gain.setValueAtTime(vol, t); g.gain.exponentialRampToValueAtTime(.001, t + ms / 1000);
  s.connect(f); f.connect(g); g.connect(master); s.start(t, Math.random() * .5); s.stop(t + ms / 1000);
}
export const sfx = {
  laser() { sweep(1500, 280, 130, .09, 'sawtooth'); }, boom(big) { hiss(big ? 1500 : 2600, 80, big ? 900 : 380, big ? .9 : .5); sweep(big ? 160 : 220, 35, big ? 700 : 280, .4, 'sine'); },
  hit() { hiss(4000, 900, 90, .25, 'bandpass'); }, hurt() { hiss(1800, 100, 450, .8); sweep(150, 45, 400, .3); },
  pick() { tone(1568, 60, .1, 'triangle'); tone(2093, 110, .1, 'triangle', .05); }, power() { [784, 1047, 1319, 1568].forEach((f, i) => tone(f, 90, .13, 'triangle', i * .06)); },
  level() { [523, 659, 784].forEach((f, i) => tone(f, 130, .14, 'triangle', i * .1)); }, over() { [523, 440, 349, 262].forEach((f, i) => tone(f, 220, .16, 'triangle', i * .2)); },
  boss() { for (let i = 0; i < 3; i++) sweep(300, 520, 260, .14, 'sawtooth', i * .32); }, warn() { tone(1175, 60, .12); tone(1175, 60, .12, 'square', .1); },
  toss() { hiss(700, 2600, 170, .25, 'bandpass'); }, splat() { hiss(1900, 200, 190, .55); sweep(170, 60, 150, .25, 'sine'); }, jump() { sweep(300, 760, 170, .13, 'triangle'); }, slide() { hiss(3000, 500, 330, .3, 'bandpass'); }, move() { hiss(1400, 700, 80, .14, 'bandpass'); },
};

// ---------- 領航員：使用 iPad 內建的語音，不需要網路 ----------
export const VOICES = [['zh', '領航員：中文'], ['en', '領航員：English'], ['', '領航員：關閉']];
let voice = localStorage.getItem('rally_voice') ?? 'zh';
export const voiceName = () => VOICES.find(v => v[0] === voice)[1];
export function nextVoice() { voice = VOICES[(VOICES.findIndex(v => v[0] === voice) + 1) % 3][0]; localStorage.setItem('rally_voice', voice); }
export function say(zh, en) {
  if (!voice || !window.speechSynthesis) return false;
  const u = new SpeechSynthesisUtterance(voice === 'zh' ? zh : en), want = voice === 'zh' ? 'zh-TW' : 'en-GB';
  const all = speechSynthesis.getVoices(), low = v => v.lang.replace('_', '-');
  const v = all.find(v => low(v) === want) || all.find(v => low(v).startsWith(voice));
  if (v) u.voice = v;
  u.lang = want; u.rate = 1.25; u.volume = 1;
  speechSynthesis.cancel(); speechSynthesis.speak(u);
  return true;
}
