#pragma once

namespace monad {

inline constexpr const char kWebUiHtml[] = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<title>MONAD-PICO // Maschine MK3</title>
<style>
:root{
  --active-accent:#38BDF8;
  --active-glow:rgba(56,189,248,.45);
}
*{box-sizing:border-box;margin:0;padding:0}
body{
  font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;
  background:radial-gradient(circle at 50% 0%,#1d212b 0%,#0d0f14 65%,#07080b 100%);
  color:#e5e7eb;min-height:100vh;padding:12px 16px;
  display:flex;flex-direction:column;align-items:center;justify-content:center;
  user-select:none;-webkit-user-select:none;overflow-x:hidden;
}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace}
.wrap{width:100%;max-width:1080px}
.topbar{
  display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;
  gap:8px;margin-bottom:8px;padding:0 4px;
}
.brand{display:flex;align-items:center;gap:9px}
.ws-led{
  width:9px;height:9px;border-radius:50%;background:#ef4444;
  box-shadow:0 0 8px #ef4444;transition:background .2s,box-shadow .2s;flex-shrink:0;
}
.ws-led.on{background:#34d399;box-shadow:0 0 9px #34d399}
h1{font-size:12px;font-weight:600;letter-spacing:.16em;color:#cbd5e1;text-transform:uppercase}
h1 span{color:#64748b}
.telem{display:flex;flex-wrap:wrap;gap:12px;font-size:11px;color:#94a3b8}
.telem b{color:#e2e8f0;font-weight:600}
.chassis{
  background:linear-gradient(180deg,#1d2028 0%,#14161c 18%,#101217 100%);
  border-radius:16px;padding:14px 16px;
  box-shadow:0 24px 60px rgba(0,0,0,.78),0 1px 0 rgba(255,255,255,.08) inset,
    0 -2px 0 rgba(0,0,0,.7) inset,0 0 0 1px rgba(255,255,255,.06);
}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.grid4{display:grid;grid-template-columns:repeat(4,1fr);gap:8px}
.hw-btn{
  background:linear-gradient(180deg,#2a2e38 0%,#1b1e25 100%);
  border:1px solid #0a0b0e;border-radius:8px;padding:6px 6px 7px;
  display:flex;flex-direction:column;align-items:center;gap:5px;cursor:pointer;
  box-shadow:0 2px 4px rgba(0,0,0,.65),0 1px 0 rgba(255,255,255,.08) inset;
  color:#e2e8f0;transition:transform .08s;
}
.hw-btn:active{transform:translateY(1px)}
.hw-btn.dim{opacity:.42;cursor:default}
.hw-led{
  width:40px;max-width:85%;height:3px;border-radius:999px;background:#2c313c;
  transition:background .15s,box-shadow .15s;
}
.hw-lbl{font-size:10px;font-weight:600;letter-spacing:.07em;white-space:nowrap}
.bezel{
  background:linear-gradient(180deg,#06070a 0%,#0b0d12 100%);
  border:1px solid #040507;border-radius:12px;padding:10px;margin:10px 0 12px;
  box-shadow:0 4px 20px rgba(0,0,0,.9) inset,0 1px 0 rgba(255,255,255,.07);
}
.scr-box{
  position:relative;width:100%;aspect-ratio:480/272;border-radius:6px;overflow:hidden;
  background:#090A0F;box-shadow:0 0 0 1px rgba(255,255,255,.05);
}
.scr-box canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
.scr-lcd{image-rendering:pixelated;image-rendering:crisp-edges}
.scr-ov{pointer-events:none}
.enc-col{display:flex;flex-direction:column;align-items:center;gap:4px}
.enc-well{
  width:48px;height:48px;border-radius:50%;padding:3px;position:relative;
  background:radial-gradient(circle at 50% 55%,#07080b 55%,#1d2028 100%);
  box-shadow:0 3px 8px rgba(0,0,0,.85) inset,0 1px 0 rgba(255,255,255,.06);
  cursor:ns-resize;touch-action:none;transition:box-shadow .15s;
}
.enc-well.touched{
  box-shadow:0 0 0 2px var(--active-accent),0 0 14px var(--active-glow),
    0 3px 8px rgba(0,0,0,.85) inset;
}
.enc-svg{width:100%;height:100%;display:block;pointer-events:none}
.enc-lbl{
  font-size:9px;color:#94a3b8;letter-spacing:.05em;text-transform:uppercase;
  max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;
}
.sec-div{border-top:1px solid rgba(255,255,255,.06);margin-top:10px;padding-top:10px}
.sec-hdr{
  display:flex;justify-content:space-between;align-items:center;
  margin-bottom:7px;font-size:10px;color:#64748b;letter-spacing:.08em;text-transform:uppercase;
}
.tracks{display:grid;grid-template-columns:repeat(8,1fr);gap:6px}
.trk-pill{
  background:linear-gradient(180deg,#232731 0%,#171a21 100%);
  border:1px solid #0b0d11;border-radius:7px;padding:6px 7px;
  display:flex;align-items:center;justify-content:space-between;gap:4px;
  cursor:pointer;color:#e2e8f0;transition:border-color .12s,opacity .12s;
}
.trk-pill.active{background:linear-gradient(180deg,#2d3240 0%,#1d212b 100%)}
.trk-dot{width:7px;height:7px;border-radius:50%;flex-shrink:0}
.trk-name{font-size:10px;font-weight:600}
.trk-mute{
  font-size:8px;font-weight:700;color:#fb7185;background:rgba(251,113,133,.14);
  border:1px solid rgba(251,113,133,.35);border-radius:3px;padding:0 3px;display:none;
}
.trk-pill.muted{opacity:.55}
.trk-pill.muted .trk-mute{display:inline-block}
.pad-bar{display:flex;align-items:center;justify-content:space-between;margin-bottom:7px;gap:8px}
.oct-ctrl{display:flex;align-items:center;gap:6px}
.oct-btn{
  background:#232731;border:1px solid #0b0d11;border-radius:5px;color:#e2e8f0;
  width:24px;height:22px;font-size:12px;font-weight:700;cursor:pointer;
}
.oct-btn:active{transform:translateY(1px)}
.oct-val{font-size:10px;color:#cbd5e1;min-width:52px;text-align:center}
.pad-grid{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}
.pad{
  position:relative;height:44px;border-radius:7px;cursor:pointer;touch-action:none;
  background:linear-gradient(180deg,#262a34 0%,#181b22 100%);
  border:1px solid #0b0d11;border-bottom:2px solid var(--pad-col,var(--active-accent));
  display:flex;flex-direction:column;align-items:flex-start;justify-content:space-between;
  padding:5px 8px;color:#e2e8f0;transition:transform .05s,box-shadow .08s,background .08s;
}
.pad.black{background:linear-gradient(180deg,#1a1d24 0%,#111318 100%)}
.pad.drum-k{--pad-col:#FB7185}
.pad.drum-s{--pad-col:#FBBF24}
.pad.drum-ch{--pad-col:#38BDF8}
.pad.drum-oh{--pad-col:#A78BFA}
.pad.step-off{border-bottom-color:#262b36}
.pad.step-on{
  background-color:#14171f;
  background-image:linear-gradient(180deg,var(--active-pad-hi,#38BDF888) 0%,var(--active-pad-lo,#38BDF844) 100%);
  border-color:var(--active-accent);
  color:#ffffff;
  box-shadow:0 0 14px var(--active-glow,rgba(56,189,248,.53)),0 0 18px var(--active-pad-lo,#38BDF844) inset;
}
.pad.step-on .pad-sub{color:rgba(255,255,255,.85)}
.pad.step-ph{
  background:linear-gradient(180deg,#f8fafc 0%,#cbd5e1 100%);
  color:#0f172a;
  box-shadow:0 0 14px rgba(255,255,255,.65);
}
.pad.step-sel{box-shadow:0 0 0 1.5px #ffffff inset}
.pad.step-on.step-sel{box-shadow:0 0 0 1.5px #ffffff inset,0 0 16px var(--active-glow,rgba(56,189,248,.53)),0 0 18px var(--active-pad-lo,#38BDF844) inset}
.pad.step-dim{opacity:.42}
.pad.lit{
  transform:translateY(1px);
  background:linear-gradient(180deg,#333947 0%,#222631 100%);
  box-shadow:0 0 0 1px var(--pad-col,var(--active-accent)),0 0 14px var(--pad-col,var(--active-accent));
}
.pad-main{font-size:10px;font-weight:700;letter-spacing:.04em;pointer-events:none}
.pad-sub{font-size:9px;color:#94a3b8;pointer-events:none;align-self:flex-end}
.hints{margin-top:8px;font-size:10px;color:#64748b;display:flex;flex-wrap:wrap;justify-content:space-between;gap:6px;padding:0 4px}
@media(max-width:860px){
  .grid2{grid-template-columns:1fr}
  .tracks{grid-template-columns:repeat(4,1fr)}
}
</style>
</head>
<body>
<main class="wrap">
  <div class="topbar">
    <div class="brand">
      <span id="ws-led" class="ws-led" title="WebSocket Status"></span>
      <h1 class="mono">MONAD-PICO <span>//</span> MASCHINE MK3 x LUCKFOX PICO MINI B</h1>
    </div>
    <div class="telem mono">
      <span>ENG: <b id="t-eng">---</b></span>
      <span>CPU: <b id="t-load">0.0%</b></span>
      <span>NET: <b id="t-kbps">0.0 KB/s</b></span>
      <span>AUDIO: <b id="t-aud">---</b></span>
    </div>
  </div>

  <section class="chassis">
    <div class="grid2">
      <div class="grid4" id="btns-l">
        <button class="hw-btn" data-btn="0"><div class="hw-led"></div><span class="hw-lbl mono">1 SOUND</span></button>
        <button class="hw-btn" data-btn="1"><div class="hw-led"></div><span class="hw-lbl mono">2 SEQ</span></button>
        <button class="hw-btn" data-btn="2"><div class="hw-led"></div><span class="hw-lbl mono">3 SAMPLER</span></button>
        <button class="hw-btn" data-btn="3"><div class="hw-led"></div><span class="hw-lbl mono">4 MIX / FX</span></button>
      </div>
      <div class="grid4" id="btns-r">
        <button class="hw-btn" id="btn-play" data-btn="14"><div class="hw-led"></div><span class="hw-lbl mono">PLAY</span></button>
        <button class="hw-btn" data-btn="5"><div class="hw-led"></div><span class="hw-lbl mono">ENGINE</span></button>
        <button class="hw-btn" id="btn-mute" data-btn="4"><div class="hw-led"></div><span class="hw-lbl mono">MUTE TRK</span></button>
        <button class="hw-btn" id="btn-dirty"><div class="hw-led"></div><span class="hw-lbl mono">DIRTY RECT</span></button>
      </div>
    </div>

    <div class="bezel">
      <div class="grid2">
        <div class="scr-box">
          <canvas id="canvas-left" class="scr-lcd" width="480" height="272"></canvas>
          <canvas id="dirty-left" class="scr-ov" width="480" height="272"></canvas>
        </div>
        <div class="scr-box">
          <canvas id="canvas-right" class="scr-lcd" width="480" height="272"></canvas>
          <canvas id="dirty-right" class="scr-ov" width="480" height="272"></canvas>
        </div>
      </div>
    </div>

    <div class="grid2">
      <div class="grid4" id="enc-l"></div>
      <div class="grid4" id="enc-r"></div>
    </div>

    <div class="sec-div">
      <div class="sec-hdr mono">
        <span>Tracks (1-8)</span>
        <span id="trk-summary">TRK 1</span>
      </div>
      <div class="tracks" id="tracks"></div>
    </div>

    <div class="sec-div">
      <div class="pad-bar mono">
        <span style="font-size:10px;color:#64748b;letter-spacing:.08em;text-transform:uppercase">Pads (A W S E D F T G Y H U J K)</span>
        <div class="oct-ctrl">
          <button class="oct-btn mono" id="pad-mode" style="width:auto;padding:0 8px">MODE: NOTE</button>
          <button class="oct-btn mono" id="oct-dn">-</button>
          <span class="oct-val mono" id="oct-lbl">OCT 2 (C2)</span>
          <button class="oct-btn mono" id="oct-up">+</button>
        </div>
      </div>
      <div class="pad-grid" id="pads"></div>
    </div>
  </section>

  <div class="hints mono">
    <span>Space: Play/Stop | F1-F4: Views | 1-8: Tracks | M: Mute | N: Engine | Z/X: Octave | Tab: Dirty</span>
    <span>Click Steps on Left Screen in SEQ | Drag/Scroll Encoders (Shift=Fine)</span>
  </div>
</main>

<script>
(() => {
const W = 480, H = 272;
const COLORS = ['#38BDF8','#FB7185','#A78BFA','#34D399','#FBBF24','#F472B6','#60A5FA','#2DD4BF'];
const NOTES = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'];
const BLACK = new Set([1,3,6,8,10]);
const KEYS = 'awsedftgyhujk';
const DRUM_LO = ['KICK','KICK+','SNARE','SNARE+','SNARE2','CH 1','CH 2','CH 3','CH 4','OH 1','OH 2','OH 3'];
const DRUM_HI = ['KICK HI','KICK HI+','SNR HI','SNR HI+','SNR2 HI','CH 1','CH 2','CH 3','CH 4','OH 1','OH 2','OH 3'];

const panel = {
  view: 0, track: 0, engine: 0, engineName: '---', touched: -1, muted: 0,
  playing: false, seqMask: 0, seqLen: 16, seqSel: 0, seqStep: 0, seqNote: 'C3',
  encoders: [0.5,0.5,0.5,0.5,0.5,0.5,0.5,0.5],
  paramNames: ['P1','P2','P3','P4','CUTOFF','RESO','DECAY','FX SEND'],
  audioLoad: 0, kbPerSec: 0, audioDesc: '---'
};

let octave = 2;
let lastView = 0;
let padMode = 'note';
let dirtyOn = false;
let dirtyRects = [];
let rafId = 0;
let ws = null;
let dragEnc = -1, hoverEnc = -1, lastY = 0;
const heldKeyNotes = new Map();
const heldPadNotes = new Map();
const noteCounts = new Map();

function send(msg) {
  if (ws && ws.readyState === 1) ws.send(msg);
}

function noteName(n) {
  return NOTES[n % 12] + (Math.floor(n / 12) - 1);
}

function noteOn(n) {
  const c = (noteCounts.get(n) || 0) + 1;
  noteCounts.set(n, c);
  if (c === 1) send('on:' + n + ':0.85');
  syncPadLit();
}

function noteOff(n) {
  const c = (noteCounts.get(n) || 0) - 1;
  if (c <= 0) {
    noteCounts.delete(n);
    send('off:' + n);
  } else {
    noteCounts.set(n, c);
  }
  syncPadLit();
}

function releaseAllNotes() {
  heldKeyNotes.clear();
  heldPadNotes.clear();
  for (const n of Array.from(noteCounts.keys())) send('off:' + n);
  noteCounts.clear();
  syncPadLit();
}

// --- Screens & RGB565 decoder ---
const lcds = [document.getElementById('canvas-left'), document.getElementById('canvas-right')];
const ovs = [document.getElementById('dirty-left'), document.getElementById('dirty-right')];
const ctxs = lcds.map(c => c.getContext('2d'));
const octx = ovs.map(c => c.getContext('2d'));
const imgs = ctxs.map(c => c.createImageData(W, H));

function drawDirtyOverlay() {
  rafId = 0;
  const now = performance.now();
  octx[0].clearRect(0, 0, W, H);
  octx[1].clearRect(0, 0, W, H);
  if (!dirtyOn) { dirtyRects = []; return; }
  dirtyRects = dirtyRects.filter(r => now - r.t < 550);
  for (const r of dirtyRects) {
    const a = 1 - (now - r.t) / 550;
    const c = octx[r.s];
    c.fillStyle = 'rgba(251,191,36,' + (a * 0.16).toFixed(3) + ')';
    c.strokeStyle = 'rgba(251,191,36,' + (a * 0.92).toFixed(3) + ')';
    c.lineWidth = 1.5;
    c.fillRect(r.x, r.y, r.w, r.h);
    c.strokeRect(r.x + 0.75, r.y + 0.75, Math.max(1, r.w - 1.5), Math.max(1, r.h - 1.5));
  }
  if (dirtyRects.length) rafId = requestAnimationFrame(drawDirtyOverlay);
}

function handleBinary(buf) {
  if (buf.byteLength < 10) return;
  const dv = new DataView(buf);
  const type = dv.getUint8(0);
  const scr = dv.getUint8(1);
  if (type !== 1 || scr > 1) return;
  const x = dv.getUint16(2, true);
  const y = dv.getUint16(4, true);
  const w = dv.getUint16(6, true);
  const h = dv.getUint16(8, true);
  if (!w || !h || x + w > W || y + h > H) return;
  if (buf.byteLength < 10 + w * h * 2) return;

  const data = imgs[scr].data;
  let si = 10;
  for (let row = 0; row < h; row++) {
    let di = ((y + row) * W + x) * 4;
    for (let col = 0; col < w; col++) {
      const p = dv.getUint16(si, true);
      si += 2;
      data[di++] = (p >> 11) * 255 / 31;
      data[di++] = ((p >> 5) & 63) * 255 / 63;
      data[di++] = (p & 31) * 255 / 31;
      data[di++] = 255;
    }
  }
  ctxs[scr].putImageData(imgs[scr], 0, 0, x, y, w, h);

  if (dirtyOn) {
    dirtyRects.push({ s: scr, x, y, w, h, t: performance.now() });
    if (dirtyRects.length > 64) dirtyRects.shift();
    if (!rafId) rafId = requestAnimationFrame(drawDirtyOverlay);
  }
}

// --- Build Encoders ---
const encEls = [];
const encL = document.getElementById('enc-l');
const encR = document.getElementById('enc-r');
for (let i = 0; i < 8; i++) {
  const col = document.createElement('div');
  col.className = 'enc-col';
  const well = document.createElement('div');
  well.className = 'enc-well';
  well.innerHTML =
    '<svg class="enc-svg" viewBox="0 0 48 48">' +
    '<circle cx="24" cy="24" r="19" fill="none" stroke="#232732" stroke-width="2.5" stroke-dasharray="89.5 120" transform="rotate(135 24 24)" stroke-linecap="round"/>' +
    '<circle class="enc-arc" cx="24" cy="24" r="19" fill="none" stroke="var(--active-accent)" stroke-width="2.5" stroke-dasharray="0 120" transform="rotate(135 24 24)" stroke-linecap="round"/>' +
    '<circle cx="24" cy="24" r="14.5" fill="#1b1e26" stroke="#363c4a" stroke-width="1"/>' +
    '<g class="enc-ndl" transform="rotate(-135 24 24)">' +
    '<rect x="22.8" y="10.5" width="2.4" height="8" rx="1.2" fill="#e2e8f0"/>' +
    '</g></svg>';
  const lbl = document.createElement('span');
  lbl.className = 'enc-lbl mono';
  lbl.textContent = panel.paramNames[i];
  col.append(well, lbl);
  (i < 4 ? encL : encR).appendChild(col);
  encEls.push({
    well, lbl,
    arc: well.querySelector('.enc-arc'),
    ndl: well.querySelector('.enc-ndl')
  });

  well.addEventListener('pointerenter', () => {
    hoverEnc = i;
    if (dragEnc < 0) send('ec:' + i + ':1');
    renderEncoders();
  });
  well.addEventListener('pointerleave', () => {
    if (hoverEnc === i) hoverEnc = -1;
    if (dragEnc !== i) send('ec:' + i + ':0');
    renderEncoders();
  });
  well.addEventListener('pointerdown', e => {
    e.preventDefault();
    well.setPointerCapture(e.pointerId);
    dragEnc = i;
    lastY = e.clientY;
    send('ec:' + i + ':1');
    renderEncoders();
  });
  well.addEventListener('pointermove', e => {
    if (dragEnc !== i) return;
    const d = (lastY - e.clientY) * 0.0055 * (e.shiftKey ? 0.2 : 1.0);
    if (d !== 0) {
      send('et:' + i + ':' + d.toFixed(4));
      lastY = e.clientY;
    }
  });
  const endDrag = e => {
    if (dragEnc !== i) return;
    if (well.hasPointerCapture(e.pointerId)) well.releasePointerCapture(e.pointerId);
    dragEnc = -1;
    if (hoverEnc !== i) send('ec:' + i + ':0');
    renderEncoders();
  };
  well.addEventListener('pointerup', endDrag);
  well.addEventListener('pointercancel', endDrag);
  well.addEventListener('wheel', e => {
    e.preventDefault();
    const d = (-Math.sign(e.deltaY)) * 0.035 * (e.shiftKey ? 0.2 : 1.0);
    if (d !== 0) send('et:' + i + ':' + d.toFixed(4));
  }, { passive: false });
}

// --- Build Tracks ---
const trkContainer = document.getElementById('tracks');
const trkEls = [];
for (let i = 0; i < 8; i++) {
  const b = document.createElement('button');
  b.className = 'trk-pill mono';
  b.innerHTML =
    '<span style="display:flex;align-items:center;gap:5px">' +
    '<span class="trk-dot" style="background:' + COLORS[i] + ';box-shadow:0 0 6px ' + COLORS[i] + '"></span>' +
    '<span class="trk-name">T' + (i + 1) + '</span></span>' +
    '<span class="trk-mute">MUTED</span>';
  b.addEventListener('click', () => send('b:' + (6 + i) + ':1'));
  trkContainer.appendChild(b);
  trkEls.push(b);
}

// --- Build 16 Pads (bottom-left 0..3 to top-right 12..15) ---
const padGrid = document.getElementById('pads');
const padEls = [];
for (let row = 0; row < 4; row++) {
  for (let col = 0; col < 4; col++) {
    const idx = (3 - row) * 4 + col;
    const p = document.createElement('button');
    p.className = 'pad mono';
    p.innerHTML = '<span class="pad-main"></span><span class="pad-sub"></span>';
    padGrid.appendChild(p);
    padEls[idx] = {
      el: p,
      main: p.querySelector('.pad-main'),
      sub: p.querySelector('.pad-sub'),
      note: 36 + idx
    };
    p.addEventListener('pointerdown', e => {
      e.preventDefault();
      if (padMode === 'steps') {
        send('st:' + idx);
        return;
      }
      p.setPointerCapture(e.pointerId);
      const note = padEls[idx].note;
      heldPadNotes.set(e.pointerId, note);
      noteOn(note);
    });
    const up = e => {
      if (p.hasPointerCapture(e.pointerId)) p.releasePointerCapture(e.pointerId);
      const note = heldPadNotes.get(e.pointerId);
      if (note !== undefined) {
        heldPadNotes.delete(e.pointerId);
        noteOff(note);
      }
    };
    p.addEventListener('pointerup', up);
    p.addEventListener('pointercancel', up);
  }
}

// Click steps directly on the left screen in SEQ view.
lcds[0].addEventListener('pointerdown', e => {
  if (panel.view !== 1) return;
  const r = lcds[0].getBoundingClientRect();
  const x = (e.clientX - r.left) * W / r.width;
  const y = (e.clientY - r.top) * H / r.height;
  if (x >= 16 && x < 16 + 16 * 28 && y >= 36 && y <= 184) {
    send('st:' + Math.floor((x - 16) / 28));
  }
});
document.getElementById('pad-mode').addEventListener('click', () => {
  padMode = padMode === 'steps' ? 'note' : 'steps';
  renderPads();
});

// --- Hardware Buttons ---
document.querySelectorAll('[data-btn]').forEach(btn => {
  btn.addEventListener('click', () => send('b:' + btn.dataset.btn + ':1'));
});

function toggleDirty() {
  dirtyOn = !dirtyOn;
  if (!dirtyOn) {
    dirtyRects = [];
    octx[0].clearRect(0, 0, W, H);
    octx[1].clearRect(0, 0, W, H);
  }
  renderPanel();
}
document.getElementById('btn-dirty').addEventListener('click', toggleDirty);

function setOctave(next) {
  octave = Math.max(0, Math.min(7, next));
  renderPads();
}
document.getElementById('oct-dn').addEventListener('click', () => setOctave(octave - 1));
document.getElementById('oct-up').addEventListener('click', () => setOctave(octave + 1));

// --- Renderers ---
function renderEncoders() {
  const accent = COLORS[panel.track] || COLORS[0];
  for (let i = 0; i < 8; i++) {
    const v = Math.max(0, Math.min(1, panel.encoders[i] ?? 0));
    const deg = -135 + v * 270;
    const e = encEls[i];
    e.ndl.setAttribute('transform', 'rotate(' + deg.toFixed(1) + ' 24 24)');
    e.arc.setAttribute('stroke-dasharray', (v * 89.5).toFixed(1) + ' 120');
    e.lbl.textContent = panel.paramNames[i] || ('P' + (i + 1));
    const active = panel.touched === i || dragEnc === i || hoverEnc === i;
    e.well.classList.toggle('touched', active);
    e.lbl.style.color = active ? accent : '#94a3b8';
  }
}

function renderPads() {
  document.getElementById('pad-mode').textContent = 'MODE: ' + (padMode === 'steps' ? 'STEPS' : 'NOTE');
  const base = octave * 12 + 12;
  document.getElementById('oct-lbl').textContent = 'OCT ' + octave + ' (' + noteName(base) + ')';
  const isDrum = panel.engine === 2;
  const len = Math.max(1, panel.seqLen || 16);
  const ph = panel.playing ? (panel.seqStep % len) : -1;
  for (let i = 0; i < 16; i++) {
    const pe = padEls[i];
    pe.el.classList.remove('black', 'drum-k', 'drum-s', 'drum-ch', 'drum-oh', 'step-off', 'step-on', 'step-ph', 'step-sel', 'step-dim');
    if (padMode === 'steps') {
      const on = ((panel.seqMask >> i) & 1) === 1 && i < len;
      pe.main.textContent = 'S' + (i + 1);
      pe.sub.textContent = i === panel.seqSel ? (panel.seqNote || '') : (on ? 'ON' : '');
      pe.el.classList.add(on ? 'step-on' : 'step-off');
      if (i === ph) pe.el.classList.add('step-ph');
      if (i === panel.seqSel) pe.el.classList.add('step-sel');
      if (i >= len) pe.el.classList.add('step-dim');
      continue;
    }
    const n = base + i;
    pe.note = n;
    const pc = n % 12;
    const nn = noteName(n);
    if (isDrum) {
      const tbl = n >= 48 ? DRUM_HI : DRUM_LO;
      pe.main.textContent = tbl[pc];
      pe.sub.textContent = nn;
      pe.el.classList.add(pc <= 1 ? 'drum-k' : pc <= 4 ? 'drum-s' : pc <= 8 ? 'drum-ch' : 'drum-oh');
    } else {
      pe.main.textContent = nn;
      pe.sub.textContent = 'P' + (i + 1);
      if (BLACK.has(pc)) pe.el.classList.add('black');
    }
  }
  syncPadLit();
}

function syncPadLit() {
  for (let i = 0; i < 16; i++) {
    const pe = padEls[i];
    pe.el.classList.toggle('lit', padMode === 'note' && (noteCounts.get(pe.note) || 0) > 0);
  }
}

function renderPanel() {
  const accent = COLORS[panel.track] || COLORS[0];
  document.documentElement.style.setProperty('--active-accent', accent);
  document.documentElement.style.setProperty('--active-glow', accent + '88');
  document.documentElement.style.setProperty('--active-pad-hi', accent + '88');
  document.documentElement.style.setProperty('--active-pad-lo', accent + '44');

  document.querySelectorAll('#btns-l .hw-btn').forEach((b, i) => {
    const led = b.querySelector('.hw-led');
    const on = panel.view === i;
    led.style.background = on ? accent : '#2c313c';
    led.style.boxShadow = on ? '0 0 10px ' + accent : 'none';
  });

  const playLed = document.querySelector('#btn-play .hw-led');
  playLed.style.background = panel.playing ? '#34D399' : '#2c313c';
  playLed.style.boxShadow = panel.playing ? '0 0 10px #34D399' : 'none';

  const engBtn = document.querySelector('#btns-r [data-btn="5"] .hw-led');
  engBtn.style.background = accent;
  engBtn.style.boxShadow = '0 0 8px ' + accent;

  const isMuted = ((panel.muted >> panel.track) & 1) === 1;
  const muteLed = document.querySelector('#btn-mute .hw-led');
  muteLed.style.background = isMuted ? '#fb7185' : '#2c313c';
  muteLed.style.boxShadow = isMuted ? '0 0 10px #fb7185' : 'none';

  const dirtyLed = document.querySelector('#btn-dirty .hw-led');
  dirtyLed.style.background = dirtyOn ? '#fbbf24' : '#2c313c';
  dirtyLed.style.boxShadow = dirtyOn ? '0 0 10px #fbbf24' : 'none';

  trkEls.forEach((b, i) => {
    const active = i === panel.track;
    b.classList.toggle('active', active);
    b.classList.toggle('muted', ((panel.muted >> i) & 1) === 1);
    b.style.borderColor = active ? COLORS[i] : '#0b0d11';
  });

  document.getElementById('t-eng').textContent = panel.engineName || '---';
  document.getElementById('t-load').textContent = (panel.audioLoad ?? 0).toFixed(1) + '%';
  document.getElementById('t-kbps').textContent = (panel.kbPerSec ?? 0).toFixed(1) + ' KB/s';
  document.getElementById('t-aud').textContent = panel.audioDesc || '---';
  document.getElementById('trk-summary').textContent =
    'TRK ' + (panel.track + 1) + ' | ' + (panel.engineName || '---') + (isMuted ? ' | MUTED' : '');

  renderEncoders();
  renderPads();
}

// --- Keyboard Shortcuts (matching SdlMk3) ---
window.addEventListener('keydown', e => {
  if (e.altKey || e.ctrlKey || e.metaKey) return;
  if (e.key === 'Tab') { e.preventDefault(); toggleDirty(); return; }
  if (e.key === ' ') { e.preventDefault(); if (!e.repeat) send('b:14:1'); return; }
  if (e.key === 'F1' || e.key === 'F2' || e.key === 'F3' || e.key === 'F4') {
    e.preventDefault();
    send('b:' + (Number(e.key[1]) - 1) + ':1');
    return;
  }
  if (e.repeat) return;
  const k = e.key.toLowerCase();
  if (k >= '1' && k <= '8') { send('b:' + (5 + Number(k)) + ':1'); return; }
  if (k === 'm') { send('b:4:1'); return; }
  if (k === 'n') { send('b:5:1'); return; }
  if (k === 'z') { setOctave(octave - 1); return; }
  if (k === 'x') { setOctave(octave + 1); return; }
  const semi = KEYS.indexOf(k);
  if (semi >= 0 && !heldKeyNotes.has(k)) {
    const note = octave * 12 + 12 + semi;
    heldKeyNotes.set(k, note);
    noteOn(note);
  }
});

window.addEventListener('keyup', e => {
  const k = e.key.toLowerCase();
  const note = heldKeyNotes.get(k);
  if (note !== undefined) {
    heldKeyNotes.delete(k);
    noteOff(note);
  }
});

window.addEventListener('blur', releaseAllNotes);

// --- WebSocket Connection ---
const wsLed = document.getElementById('ws-led');
function connect() {
  const proto = location.protocol === 'https:' ? 'wss://' : 'ws://';
  ws = new WebSocket(proto + location.host + '/ws');
  ws.binaryType = 'arraybuffer';
  ws.onopen = () => {
    wsLed.classList.add('on');
    ws.send('sync');
  };
  ws.onmessage = e => {
    if (e.data instanceof ArrayBuffer) {
      handleBinary(e.data);
      return;
    }
    try {
      const msg = JSON.parse(e.data);
      if (msg.type === 'panel') {
        Object.assign(panel, msg);
        if (panel.view !== lastView) {
          lastView = panel.view;
          padMode = panel.view === 1 ? 'steps' : 'note';
        }
        renderPanel();
      }
    } catch (_) {}
  };
  ws.onclose = () => {
    wsLed.classList.remove('on');
    releaseAllNotes();
    setTimeout(connect, 1500);
  };
  ws.onerror = () => ws.close();
}

renderPanel();
connect();
})();
</script>
</body>
</html>
)HTML";

} // namespace monad
