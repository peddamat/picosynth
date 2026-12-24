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
  --active-accent:#38B8FF;
  --active-glow:rgba(56,189,248,.48);
  --active-pad-hi:#38B8FF88;
  --active-pad-lo:#38B8FF44;
}
*{box-sizing:border-box;margin:0;padding:0}
body{
  font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;
  background-color:#090b10;
  background-image:radial-gradient(circle at 50% 0%,#1d212b 0%,#0d0f14 65%,#07080b 100%);
  color:#e5e7eb;min-height:100vh;padding:10px 14px;
  display:flex;flex-direction:column;align-items:center;justify-content:center;
  user-select:none;-webkit-user-select:none;overflow-x:hidden;
}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace}
.wrap{width:100%;max-width:1180px}
.topbar{
  display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;
  gap:8px;margin-bottom:6px;padding:0 4px;
}
.brand{display:flex;align-items:center;gap:8px}
.ws-led{
  width:9px;height:9px;border-radius:50%;background-color:#ef4444;
  box-shadow:0 0 8px #ef4444;transition:background-color .2s,box-shadow .2s;flex-shrink:0;
}
.ws-led.on{background-color:#34d399;box-shadow:0 0 9px #34d399}
h1{font-size:12px;font-weight:600;letter-spacing:.16em;color:#cbd5e1;text-transform:uppercase}
h1 span{color:#64748b}
.telem{display:flex;flex-wrap:wrap;gap:12px;font-size:11px;color:#94a3b8}
.telem b{color:#e2e8f0;font-weight:600}
.rear-knobs{
  display:flex;justify-content:flex-end;align-items:flex-end;
  gap:88px;padding-right:48px;margin-bottom:-1px;position:relative;z-index:0;
}
.rear-knob{
  width:26px;height:12px;border-radius:4px 4px 0 0;
  background-color:#1a1c22;
  background-image:linear-gradient(90deg,#101115 0%,#2f333d 32%,#1d2026 70%,#0d0e11 100%);
  border:1px solid #090a0d;border-bottom:none;
  box-shadow:0 -1px 2px rgba(255,255,255,.09) inset;
}
.chassis{
  position:relative;z-index:1;
  background-color:#16171b;
  background-image:linear-gradient(180deg,#212328 0%,#191b1f 18%,#15161a 100%);
  border-radius:14px;padding:14px 16px;
  display:flex;flex-direction:column;gap:14px;
  box-shadow:0 28px 70px rgba(0,0,0,.85),0 1.5px 0 rgba(255,255,255,.08) inset,
    0 -2px 0 rgba(0,0,0,.75) inset,0 0 0 1px rgba(255,255,255,.07);
}
.upper{display:grid;grid-template-columns:176px 1fr;gap:14px;align-items:stretch}
.left-col{display:flex;flex-direction:column;justify-content:space-between;gap:10px}
.mode-grid{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.hw-btn{
  background-color:#1f2128;
  background-image:linear-gradient(180deg,#292c34 0%,#1a1c22 100%);
  border:1px solid #090a0d;border-radius:4px;color:#d1d5db;
  padding:5px 7px;text-align:left;cursor:pointer;
  display:flex;flex-direction:column;justify-content:space-between;
  box-shadow:0 2px 3px rgba(0,0,0,.65),0 1px 0 rgba(255,255,255,.08) inset;
  transition:transform .06s,border-color .12s,box-shadow .12s,color .12s;
}
.hw-btn:hover{background-image:linear-gradient(180deg,#323640 0%,#21242b 100%)}
.hw-btn:active{transform:translateY(1px);box-shadow:0 1px 2px rgba(0,0,0,.85)}
.hw-btn.dim{opacity:.44}
.hw-btn.dim:hover{opacity:.58}
.hw-btn.active{
  border-color:var(--active-accent);color:#ffffff;
  box-shadow:0 0 8px var(--active-glow),0 1px 0 rgba(255,255,255,.16) inset;
}
.hw-btn.lit-amber{
  border-color:#fbbf24;color:#fef3c7;
  box-shadow:0 0 10px rgba(251,191,36,.48),0 1px 0 rgba(255,255,255,.18) inset;
}
.hw-btn.lit-cyan{
  border-color:#22d3ee;color:#cffafe;
  box-shadow:0 0 10px rgba(34,211,238,.52),0 1px 0 rgba(255,255,255,.18) inset;
}
.hw-btn.lit-red{
  border-color:#fb7185;color:#ffe4e6;
  box-shadow:0 0 10px rgba(251,113,133,.55),0 1px 0 rgba(255,255,255,.18) inset;
}
.hw-btn.lit-green{
  border-color:#34d399;color:#d1fae5;
  box-shadow:0 0 10px rgba(52,211,153,.52),0 1px 0 rgba(255,255,255,.18) inset;
}
.hw-btn.play-on{
  border-color:#22c55e;color:#dcfce7;
  box-shadow:0 0 11px rgba(34,197,94,.55),0 1px 0 rgba(255,255,255,.18) inset;
}
.btn-t{font-size:8.5px;font-weight:700;letter-spacing:.06em;line-height:1.15;white-space:nowrap}
.btn-s{font-size:7.5px;color:#6b7280;line-height:1.1;white-space:nowrap}
.hw-btn.active .btn-s{color:#cbd5e1}
.h40{height:38px}.h36{height:34px}.h28{height:27px}.h44{height:42px}.h74{height:74px}
.brand-mark{display:flex;align-items:center;gap:7px;padding:4px 2px 0}
.brand-ring{
  width:19px;height:19px;border-radius:50%;border:2px solid #e5e7eb;
  display:inline-flex;align-items:center;justify-content:center;
  font-size:10px;font-weight:700;color:#f3f4f6;
}
.brand-txt{font-size:15px;font-weight:700;letter-spacing:.08em;color:#f3f4f6}
.disp-col{display:flex;flex-direction:column;gap:10px}
.display-bay{
  background-color:#07080c;
  background-image:linear-gradient(180deg,#06070a 0%,#090b0f 100%);
  border:1px solid #040507;border-radius:8px;padding:10px;
  display:flex;flex-direction:column;gap:9px;
  box-shadow:0 4px 20px rgba(0,0,0,.9) inset,0 1px 0 rgba(255,255,255,.07);
}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.grid4{display:grid;grid-template-columns:repeat(4,1fr);gap:8px}
.soft-btn{
  background-color:#e5e7eb;
  background-image:linear-gradient(180deg,#f3f4f6 0%,#d1d5db 100%);
  border:1px solid #08090c;border-radius:5px;padding:5px 4px;
  display:flex;flex-direction:column;align-items:center;gap:4px;
  color:#111827;cursor:pointer;
  box-shadow:0 2px 5px rgba(0,0,0,.7),0 1px 0 rgba(255,255,255,.95) inset,
    0 0 8px rgba(255,255,255,.22);
  transition:transform .06s,box-shadow .12s;
}
.soft-btn:active{transform:translateY(1px)}
.soft-btn.active{
  box-shadow:0 0 0 1.5px var(--btn-accent,var(--active-accent)),
    0 0 12px var(--btn-accent,var(--active-accent)),0 1px 0 rgba(255,255,255,.9) inset;
}
.soft-led{
  width:38px;max-width:85%;height:3px;border-radius:999px;background-color:#9ca3af;
  transition:background-color .12s,box-shadow .12s;
}
.soft-lbl{font-size:8.5px;font-weight:700;letter-spacing:.06em;white-space:nowrap}
.scr-box{
  position:relative;width:100%;aspect-ratio:480/272;border-radius:4px;overflow:hidden;
  background-color:#090A0F;box-shadow:0 0 0 1px rgba(255,255,255,.06);
}
.scr-box canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
.scr-lcd{image-rendering:pixelated;image-rendering:crisp-edges;cursor:pointer}
.scr-ov{pointer-events:none}
.enc-col{display:flex;flex-direction:column;align-items:center;gap:4px}
.enc-well{
  width:46px;height:46px;border-radius:50%;padding:3px;position:relative;
  background-color:#111318;
  background-image:radial-gradient(circle at 50% 55%,#07080b 55%,#23262e 100%);
  box-shadow:0 3px 8px rgba(0,0,0,.85) inset,0 1px 0 rgba(255,255,255,.07);
  cursor:ns-resize;touch-action:none;transition:box-shadow .15s;
}
.enc-well.touched{
  box-shadow:0 0 0 2px var(--active-accent),0 0 14px var(--active-glow),
    0 3px 8px rgba(0,0,0,.85) inset;
}
.enc-svg{width:100%;height:100%;display:block;pointer-events:none}
.enc-lbl{
  font-size:8.5px;color:#94a3b8;letter-spacing:.04em;text-transform:uppercase;
  max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;
}
.lower{
  display:grid;grid-template-columns:1fr 86px 1.18fr;gap:14px;
  padding-top:10px;border-top:1px solid rgba(255,255,255,.06);
}
.low-left{display:flex;flex-direction:column;justify-content:space-between;gap:12px}
.nav-row{display:grid;grid-template-columns:112px 1fr 1fr;gap:8px;align-items:start}
.nav-pad{
  display:grid;grid-template-columns:12px 68px 12px;grid-template-rows:12px 68px 12px;
  place-items:center;margin:2px auto 0;
}
.nav-arrow{
  width:11px;height:11px;border-radius:50%;background-color:#374151;border:none;
  cursor:pointer;display:flex;align-items:center;justify-content:center;
  color:#d1d5db;font-size:7px;line-height:1;transition:background-color .12s,box-shadow .12s;
}
.nav-arrow:hover{background-color:#e5e7eb;color:#111827;box-shadow:0 0 8px #ffffff}
.nav-well{
  width:68px;height:68px;border-radius:50%;padding:7px;
  background-color:#111318;
  background-image:radial-gradient(circle at 50% 55%,#07080b 55%,#23262e 100%);
  box-shadow:0 3px 8px rgba(0,0,0,.85) inset,0 1px 0 rgba(255,255,255,.07);
}
.nav-knob{
  width:100%;height:100%;border-radius:50%;position:relative;cursor:pointer;
  background-color:#1b1e26;
  background-image:radial-gradient(circle at 35% 30%,#3a3f4d 0%,#20232c 48%,#12141a 100%);
  box-shadow:0 6px 14px rgba(0,0,0,.85),0 1px 1px rgba(255,255,255,.18) inset;
  display:flex;align-items:center;justify-content:center;transition:box-shadow .12s,transform .06s;
}
.nav-knob:hover{box-shadow:0 0 0 1.5px var(--active-accent),0 6px 14px rgba(0,0,0,.85)}
.nav-knob:active{transform:scale(.96)}
.nav-cap{
  width:16px;height:16px;border-radius:50%;background-color:#0b0c10;
  border:1px solid rgba(255,255,255,.14);pointer-events:none;
}
.stack-col{display:flex;flex-direction:column;gap:6px}
.strip-btn{
  background-color:#1e2026;
  background-image:linear-gradient(180deg,#272930 0%,#1c1e23 100%);
  border:1px solid #090a0d;border-radius:3px;color:#9ca3af;
  padding:4px 7px;text-align:left;cursor:pointer;
  display:flex;flex-direction:column;justify-content:center;
  box-shadow:0 2px 3px rgba(0,0,0,.6),0 1px 0 rgba(255,255,255,.08) inset;
  transition:border-color .1s,color .1s,box-shadow .1s;
}
.strip-btn:active{transform:translateY(1px)}
.strip-btn.dim{opacity:.44}
.strip-btn.active{
  color:#ffffff;border-color:#e5e7eb;
  box-shadow:0 0 9px rgba(255,255,255,.28),0 1px 0 rgba(255,255,255,.2) inset;
}
.strip-btn.overlay-ring{
  outline:1.5px solid var(--active-accent);outline-offset:1px;
}
.smart-wrap{display:flex;flex-direction:column;gap:6px}
.smart-leds{display:flex;align-items:center;justify-content:space-between;padding:0 5px}
.smart-dot{width:4px;height:4px;border-radius:999px;background-color:#2c303a;transition:background-color .06s,box-shadow .06s}
.smart-dot.lit{background-color:var(--active-accent);box-shadow:0 0 6px var(--active-accent)}
.smart-ribbon{
  position:relative;height:20px;border-radius:3px;border:1px solid #08090c;
  background-color:#101218;
  background-image:linear-gradient(180deg,#0b0c10 0%,#16181e 50%,#0d0e12 100%);
  box-shadow:0 2px 6px rgba(0,0,0,.85) inset,0 1px 0 rgba(255,255,255,.06);
  cursor:ew-resize;touch-action:none;overflow:hidden;
}
.smart-cursor{
  position:absolute;top:1px;bottom:1px;width:4px;margin-left:-2px;border-radius:1px;
  background-color:#ffffff;box-shadow:0 0 8px #ffffff;display:none;pointer-events:none;
}
.grp-hdr{
  display:flex;justify-content:space-between;align-items:center;
  font-size:9px;color:#64748b;letter-spacing:.08em;text-transform:uppercase;margin-bottom:4px;
}
.grp-grid{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}
.grp-btn{
  position:relative;height:36px;border-radius:4px;border:1px solid #090a0d;
  background-color:#1b1e25;
  background-image:linear-gradient(180deg,#252832 0%,#16181e 100%);
  color:#e5e7eb;padding:4px 7px;cursor:pointer;
  display:flex;align-items:center;justify-content:space-between;
  box-shadow:0 2px 4px rgba(0,0,0,.65),0 1px 0 rgba(255,255,255,.09) inset;
  transition:transform .06s,box-shadow .12s,border-color .12s,opacity .12s;
}
.grp-btn:active{transform:translateY(1px)}
.grp-btn.active{
  border-color:#ffffff;
  box-shadow:0 0 0 1px #ffffff,0 0 12px var(--grp-col,#38B8FF);
}
.grp-btn.muted{opacity:.58}
.grp-bar{
  position:absolute;left:0;right:0;bottom:0;height:3px;border-radius:0 0 3px 3px;
  background-color:var(--grp-col,#38B8FF);
}
.grp-l{display:flex;align-items:center;gap:5px}
.grp-dot{
  width:7px;height:7px;border-radius:50%;background-color:var(--grp-col,#38B8FF);
  box-shadow:0 0 6px var(--grp-col,#38B8FF);flex-shrink:0;
}
.grp-name{font-size:10px;font-weight:700}
.grp-badges{display:flex;gap:3px}
.badge-m,.badge-s{
  font-size:8px;font-weight:700;border-radius:2px;padding:0 3px;display:none;
}
.badge-m{color:#fb7185;background-color:rgba(251,113,133,.18);border:1px solid rgba(251,113,133,.45)}
.badge-s{color:#22d3ee;background-color:rgba(34,211,238,.18);border:1px solid rgba(34,211,238,.45)}
.grp-btn.muted .badge-m{display:inline-block}
.grp-btn.soloed .badge-s{display:inline-block}
.t-grid{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}
.t-play{color:#4ade80}.t-rec{color:#f87171}.t-stop{color:#e5e7eb}
.shift-badge{
  background-color:#e5e7eb;color:#111827;padding:1px 4px;border-radius:2px;
  font-weight:700;font-size:8px;width:fit-content;letter-spacing:.06em;
}
.center-col{display:grid;grid-template-columns:1fr;gap:6px;align-content:start}
.low-right{display:flex;flex-direction:column;gap:8px}
.pad-mode-row{display:grid;grid-template-columns:repeat(4,1fr);gap:7px}
.pad-grid{display:grid;grid-template-columns:repeat(4,1fr);gap:8px;flex:1;min-height:296px}
.pad{
  position:relative;border-radius:5px;border:1px solid #090a0d;
  border-bottom:3px solid var(--active-accent);
  background-color:#1c1f27;
  background-image:linear-gradient(180deg,#272b35 0%,#16181f 100%);
  color:#e5e7eb;padding:7px 9px;cursor:pointer;touch-action:none;overflow:hidden;
  display:flex;flex-direction:column;justify-content:space-between;align-items:flex-start;
  box-shadow:0 3px 6px rgba(0,0,0,.75),0 1px 0 rgba(255,255,255,.14) inset;
  transition:transform .05s,box-shadow .08s,border-color .08s,opacity .08s;
}
.pad:active,.pad.lit{
  transform:translateY(1px);
  background-color:#262b38;
  background-image:linear-gradient(180deg,#343a49 0%,#212530 100%);
  box-shadow:0 0 0 1px var(--active-accent),0 0 14px var(--active-glow);
}
.pad.step-off{border-bottom-color:#262b36}
.pad.step-on{
  background-color:#14171f;
  background-image:linear-gradient(180deg,var(--active-pad-hi) 0%,var(--active-pad-lo) 100%);
  border-color:var(--active-accent);color:#ffffff;
  box-shadow:0 0 14px var(--active-glow),0 0 18px var(--active-pad-lo) inset;
}
.pad.step-on .pad-sub{color:rgba(255,255,255,.85)}
.pad.step-ph{
  background-color:#e2e8f0;
  background-image:linear-gradient(180deg,#ffffff 0%,#cbd5e1 100%);
  color:#0f172a;border-color:#ffffff;
  box-shadow:0 0 16px rgba(255,255,255,.75);
}
.pad.step-ph .pad-sub{color:#334155}
.pad.step-sel{box-shadow:0 0 0 2px #ffffff inset}
.pad.step-on.step-sel{
  box-shadow:0 0 0 2px #ffffff inset,0 0 16px var(--active-glow),0 0 18px var(--active-pad-lo) inset;
}
.pad.step-dim{opacity:.42}
.pad-main{font-size:10.5px;font-weight:700;letter-spacing:.04em;pointer-events:none;text-align:left}
.pad-sub{font-size:9px;color:#94a3b8;pointer-events:none;align-self:flex-end}
.hints{
  margin-top:8px;font-size:10px;color:#64748b;padding:0 4px;
  display:flex;flex-wrap:wrap;justify-content:space-between;gap:6px;
}
.midi-bar{
  display:flex;flex-wrap:wrap;align-items:center;gap:8px;margin-bottom:6px;padding:0 4px;
  font-size:11px;color:#94a3b8;
}
.midi-bar button,.midi-chip{
  font:inherit;color:#e2e8f0;background:#1b1e26;border:1px solid #363c4a;border-radius:4px;
  padding:3px 8px;cursor:pointer;
}
.midi-bar button.on{border-color:#fbbf24;color:#fbbf24}
.midi-chip:hover{border-color:#fb7185;text-decoration:line-through}
#midi-maps{display:flex;flex-wrap:wrap;gap:4px}
body.learning .chassis{cursor:crosshair}
.learn-target{outline:2px solid #fbbf24;outline-offset:2px}
@media(max-width:960px){
  .upper,.lower{grid-template-columns:1fr}
  .center-col{grid-template-columns:repeat(3,1fr)}
  .rear-knobs{display:none}
}
@media(max-width:680px){
  .grid2{grid-template-columns:1fr}
  .pad-grid{min-height:240px}
}
</style>
</head>
<body>
<main class="wrap">
  <div class="topbar">
    <div class="brand">
      <span id="ws-led" class="ws-led" title="WebSocket Status"></span>
      <h1 class="mono">MONAD-PICO <span>//</span> MASCHINE MK3 <span>x</span> LUCKFOX PICO MINI B</h1>
    </div>
    <div class="telem mono">
      <span>ENG: <b id="t-eng">---</b></span>
      <span>CPU: <b id="t-load">0.0%</b></span>
      <span>NET: <b id="t-kbps">0.0 KB/s</b></span>
      <span>AUDIO: <b id="t-aud">---</b></span>
      <span>KEY: <b id="t-key">C MINOR O2</b></span>
    </div>
  </div>

  <div class="midi-bar mono">
    <button id="midi-connect">CONNECT MIDI</button>
    <button id="midi-pads" hidden>KEYS AS PADS</button>
    <button id="midi-learn" hidden>LEARN</button>
    <button id="midi-clear" hidden>RESET MAP</button>
    <span id="midi-status"></span>
    <span id="midi-maps"></span>
  </div>

  <div class="rear-knobs">
    <div class="rear-knob" title="Mic Gain"></div>
    <div class="rear-knob" title="Headphones"></div>
    <div class="rear-knob" title="Master"></div>
  </div>

  <section class="chassis">
    <div class="upper">
      <div class="left-col">
        <div class="mode-grid">
          <button class="hw-btn h40" data-btn="0" data-view-mark="0"><span class="btn-t">CHANNEL</span><span class="btn-s">MIDI</span></button>
          <button class="hw-btn h40" data-btn="0" data-view-mark="0"><span class="btn-t">PLUG-IN</span><span class="btn-s">Instance</span></button>
          <button class="hw-btn h40" data-btn="1" data-view-mark="1"><span class="btn-t">ARRANGER</span></button>
          <button class="hw-btn h40" data-btn="3" data-view-mark="3"><span class="btn-t">MIXER</span></button>
          <button class="hw-btn h40" data-btn="48" id="b-browser"><span class="btn-t">BROWSER</span><span class="btn-s">+Plug-In</span></button>
          <button class="hw-btn h40" data-btn="2" data-view-mark="2"><span class="btn-t">SAMPLING</span></button>
          <button class="hw-btn h28" id="b-pgprev" data-btn="52" title="Previous 16 steps (left arrow key)"><span class="btn-t">&lt;</span></button>
          <button class="hw-btn h28" id="b-pgnext" data-btn="53" title="Next 16 steps (right arrow key)"><span class="btn-t">&gt;</span></button>
          <button class="hw-btn h36" data-btn="49" id="b-file"><span class="btn-t">FILE</span><span class="btn-s">Save</span></button>
          <button class="hw-btn h36 dim"><span class="btn-t">SETTINGS</span></button>
          <button class="hw-btn h36" id="b-auto" data-btn="50"><span class="btn-t">AUTO</span></button>
          <button class="hw-btn h36" id="b-macro" data-btn="51"><span class="btn-t">MACRO</span><span class="btn-s">Set</span></button>
        </div>
        <div class="brand-mark">
          <span class="brand-ring">&#9678;</span>
          <span class="brand-txt">MASCHINE</span>
        </div>
      </div>

      <div class="disp-col">
        <div class="display-bay">
          <div class="grid2">
            <div class="grid4" id="soft-l">
              <button class="soft-btn" data-btn="0" data-soft-view="0"><div class="soft-led"></div><span class="soft-lbl mono">1 SOUND</span></button>
              <button class="soft-btn" data-btn="1" data-soft-view="1"><div class="soft-led"></div><span class="soft-lbl mono">2 SEQ</span></button>
              <button class="soft-btn" data-btn="2" data-soft-view="2"><div class="soft-led"></div><span class="soft-lbl mono">3 SAMPLER</span></button>
              <button class="soft-btn" data-btn="3" data-soft-view="3"><div class="soft-led"></div><span class="soft-lbl mono">4 MIX/FX</span></button>
            </div>
            <div class="grid4" id="soft-r">
              <button class="soft-btn" id="btn-play" data-btn="14"><div class="soft-led"></div><span class="soft-lbl mono">PLAY</span></button>
              <button class="soft-btn" id="btn-engine" data-btn="5"><div class="soft-led"></div><span class="soft-lbl mono">ENGINE</span></button>
              <button class="soft-btn" id="btn-mute" data-btn="4"><div class="soft-led"></div><span class="soft-lbl mono">MUTE</span></button>
              <button class="soft-btn" id="btn-dirty"><div class="soft-led"></div><span class="soft-lbl mono">DIRTY</span></button>
            </div>
          </div>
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
      </div>
    </div>

    <div class="lower">
      <div class="low-left">
        <div class="nav-row">
          <div class="nav-pad">
            <div></div>
            <button class="nav-arrow" data-btn="24" title="Octave Up">&#9650;</button>
            <div></div>
            <button class="nav-arrow" data-btn="21" title="Previous Track">&#9664;</button>
            <div class="nav-well">
              <div id="nav-enc" class="nav-knob" title="4D Nav Encoder: Click=Push, Wheel=Turn">
                <div class="nav-cap"></div>
              </div>
            </div>
            <button class="nav-arrow" data-btn="22" title="Next Track">&#9654;</button>
            <div></div>
            <button class="nav-arrow" data-btn="23" title="Octave Down">&#9660;</button>
            <div></div>
          </div>
          <div class="stack-col">
            <button class="hw-btn h36" id="b-vol" data-btn="35"><span class="btn-t">VOLUME</span><span class="btn-s">[Master]</span></button>
            <button class="hw-btn h36" id="b-swing" data-btn="34"><span class="btn-t">SWING</span><span class="btn-s">[Groove]</span></button>
            <button class="hw-btn h36" id="b-tempo" data-btn="33"><span class="btn-t">TEMPO</span><span class="btn-s">[BPM]</span></button>
          </div>
          <div class="stack-col">
            <button class="hw-btn h74" id="b-rpt" data-btn="36"><span class="btn-t">NOTE REPEAT</span><span class="btn-s">Ratchet</span></button>
            <button class="hw-btn h36" id="b-lock" data-btn="47"><span class="btn-t">LOCK</span><span class="btn-s">Snap/Revert</span></button>
          </div>
        </div>

        <div class="smart-wrap" title="Smart Strip: drag or tap">
          <div class="grid4">
            <button class="strip-btn" data-btn="37" data-sm="0"><span class="btn-t">PITCH</span></button>
            <button class="strip-btn" data-btn="38" data-sm="1"><span class="btn-t">MOD</span></button>
            <button class="strip-btn" id="b-perform" data-hold-btn="39" data-sm="2" title="Tap: strip moves all filters. Hold (or key Q): pads play effects. SHIFT + PERFORM keeps them on the pads"><span class="btn-t">PERFORM</span><span class="btn-s">Hold: FX</span></button>
            <button class="strip-btn" data-btn="40" data-sm="3"><span class="btn-t">NOTES</span></button>
          </div>
          <div class="smart-leds" id="smart-leds"></div>
          <div class="smart-ribbon" id="smart-ribbon"><div class="smart-cursor" id="smart-cursor"></div></div>
        </div>

        <div>
          <div class="grp-hdr mono">
            <span>Groups A-H (Tracks 1-8)</span>
            <span id="trk-summary">TRK 1 | ---</span>
          </div>
          <div class="grp-grid" id="groups"></div>
        </div>

        <div class="t-grid">
          <button class="hw-btn h36" id="t-restart" data-btn="27"><span class="btn-t">RESTART</span><span class="btn-s">Loop</span></button>
          <button class="hw-btn h36" id="t-erase" data-hold-btn="30"><span class="btn-t">ERASE</span><span class="btn-s">Hold+Pad</span></button>
          <button class="hw-btn h36" id="t-tap" data-btn="31"><span class="btn-t">TAP</span><span class="btn-s">Tempo</span></button>
          <button class="hw-btn h36" id="t-follow" data-btn="32"><span class="btn-t">FOLLOW</span><span class="btn-s">Grid</span></button>
          <button class="hw-btn h44" id="t-play" data-btn="14"><span class="btn-t t-play">&#9658; PLAY</span></button>
          <button class="hw-btn h44" id="t-rec" data-btn="29"><span class="btn-t t-rec">&#9679; REC</span><span class="btn-s">Quant</span></button>
          <button class="hw-btn h44" id="t-stop" data-btn="28"><span class="btn-t t-stop">&#9632; STOP</span><span class="btn-s">x2 Panic</span></button>
          <button class="hw-btn h44" id="t-shift" title="Hold Shift for fine 0.2x / Erase Track / Cond & Ratchet"><span class="shift-badge">SHIFT</span><span class="btn-s">Hold / 0.2x</span></button>
        </div>
      </div>

      <div class="center-col">
        <button class="hw-btn h36" id="c-fvel" data-btn="20"><span class="btn-t">FIXED VEL</span><span class="btn-s">16 Vel</span></button>
        <button class="hw-btn h36" id="c-scene" data-btn="41"><span class="btn-t">SCENE</span><span class="btn-s">Section</span></button>
        <button class="hw-btn h36" id="c-pat" data-btn="42"><span class="btn-t">PATTERN</span><span class="btn-s">Slots</span></button>
        <button class="hw-btn h36" id="c-events" data-btn="43"><span class="btn-t">EVENTS</span><span class="btn-s">P-Lock</span></button>
        <button class="hw-btn h36" id="c-var" data-btn="44"><span class="btn-t">VARIATION</span><span class="btn-s">Mutate</span></button>
        <button class="hw-btn h36" id="c-dup" data-hold-btn="45"><span class="btn-t">DUPLICATE</span><span class="btn-s">Hold+Pad</span></button>
        <button class="hw-btn h36" id="c-sel" data-btn="46"><span class="btn-t">SELECT</span><span class="btn-s">Chain</span></button>
        <button class="hw-btn h36" id="c-solo" data-btn="15"><span class="btn-t">SOLO</span></button>
        <button class="hw-btn h36" id="c-mute" data-btn="4"><span class="btn-t">MUTE</span><span class="btn-s">Choke</span></button>
      </div>

      <div class="low-right">
        <div class="pad-mode-row">
          <button class="strip-btn h36" data-btn="16" data-pm="0"><span class="btn-t">PAD MODE</span></button>
          <button class="strip-btn h36" data-btn="17" data-pm="1"><span class="btn-t">KEYBOARD</span></button>
          <button class="strip-btn h36" data-btn="18" data-pm="2"><span class="btn-t">CHORDS</span></button>
          <button class="strip-btn h36" data-btn="19" data-pm="3"><span class="btn-t">STEP</span></button>
        </div>
        <div class="pad-grid" id="pads"></div>
      </div>
    </div>
  </section>

  <div class="hints mono">
    <span>Space: Play | F1-F4: Views | 1-8: Tracks | M: Mute | L: Solo | N: Engine | Z/X: Oct | Q (hold): Perform | R: Auto | C (hold): Erase | Tab: Dirty</span>
    <span>Keys: A W S E D F T G Y H U J K | Shift+Drag/Wheel Encoders: 0.2x Fine | Click Steps in SEQ</span>
  </div>
</main>

<script>
(() => {
const W = 480, H = 272;
const COLORS = ['#38B8FF','#FF8838','#A888FF','#38E090','#FFD038','#FF68B0','#5878FF','#30E0D0'];
const GROUPS = ['A','B','C','D','E','F','G','H'];
const KEYS = 'awsedftgyhujk';

const panel = {
  view: 0, track: 0, engine: 0, engineName: '---', touched: -1,
  muted: 0, solo: 0, playing: false,
  rec: false, follow: true, eraseHeld: false, noteRepeat: false,
  repeatRate: 3, stripMode: 0, stripPos: -1, masterVolume: 1.0,
  perform: false, throwHeld: 0, throwAmount: 0.7,
  overlay: 0, transportFocus: 0,
  automation: false, macroAssign: false, lockActive: false, eventsMode: false, dupHeld: false,
  activePat: 0, activeScene: 0, songChain: false,
  padMode: 0, padOverlay: false, fixedVel: false,
  octave: 2, root: 'C', scale: 'MINOR', chord: '7TH',
  seqMask: 0, seqLen: 16, seqPage: 0, seqPages: 1, seqSel: 0, seqStep: 0, seqNote: 'C3',
  padLabels: Array.from({length: 16}, (_, i) => 'P' + (i + 1)),
  encoders: [0.5,0.5,0.5,0.5,0.5,0.5,0.5,0.5],
  paramNames: ['P1','P2','P3','P4','CUTOFF','RESO','DECAY','FX SEND'],
  audioLoad: 0, kbPerSec: 0, audioDesc: '---'
};

let dirtyOn = false, dirtyRects = [], rafId = 0, ws = null;
let dragEnc = -1, hoverEnc = -1, lastY = 0, fineLock = false, stripDrag = false;
const heldKeyNotes = new Map();
const heldPads = new Map();
const litPads = new Set();

function send(msg) {
  if (ws && ws.readyState === 1) ws.send(msg);
}

function releaseAll() {
  for (const n of heldKeyNotes.values()) send('off:' + n);
  heldKeyNotes.clear();
  for (const idx of heldPads.values()) send('ph:' + idx + ':0');
  heldPads.clear();
  litPads.clear();
  if (stripDrag) { stripDrag = false; send('sr:-1'); }
  send('b:26:0');
  send('b:30:0');
  send('b:45:0');
  send('b:39:0');
  syncPadLit();
}

// --- Screens & RGB565 decoder ---
const lcds = [document.getElementById('canvas-left'), document.getElementById('canvas-right')];
const ovs = [document.getElementById('dirty-left'), document.getElementById('dirty-right')];
const ctxs = lcds.map(c => c.getContext('2d'));
const octx = ovs.map(c => c.getContext('2d'));
const imgs = ctxs.map(c => c.createImageData(W, H));

function drawDirty() {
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
  if (dirtyRects.length) rafId = requestAnimationFrame(drawDirty);
}

function handleBinary(buf) {
  if (buf.byteLength < 10) return;
  const dv = new DataView(buf);
  const type = dv.getUint8(0), scr = dv.getUint8(1);
  if (type !== 1 || scr > 1) return;
  const x = dv.getUint16(2, true), y = dv.getUint16(4, true);
  const w = dv.getUint16(6, true), h = dv.getUint16(8, true);
  if (!w || !h || x + w > W || y + h > H || buf.byteLength < 10 + w * h * 2) return;
  const data = imgs[scr].data;
  let si = 10;
  for (let row = 0; row < h; row++) {
    let di = ((y + row) * W + x) * 4;
    for (let col = 0; col < w; col++) {
      const p = dv.getUint16(si, true);
      si += 2;
      data[di++] = ((p >> 11) * 255) / 31;
      data[di++] = (((p >> 5) & 63) * 255) / 63;
      data[di++] = ((p & 31) * 255) / 31;
      data[di++] = 255;
    }
  }
  ctxs[scr].putImageData(imgs[scr], 0, 0, x, y, w, h);
  if (dirtyOn) {
    dirtyRects.push({ s: scr, x, y, w, h, t: performance.now() });
    if (dirtyRects.length > 64) dirtyRects.shift();
    if (!rafId) rafId = requestAnimationFrame(drawDirty);
  }
}

lcds[0].addEventListener('pointerdown', e => {
  if (panel.view !== 1) return;
  const r = lcds[0].getBoundingClientRect();
  const x = (e.clientX - r.left) * W / r.width;
  const y = (e.clientY - r.top) * H / r.height;
  // Like seq::StepAt in SeqView.cpp: four groups of four steps, 24 pixels each.
  if (x >= 0 && x < W && y >= 56 && y < 186) {
    const inGroup = Math.min(3, Math.max(0, Math.floor((x % 120 - 11) / 24)));
    send('st:' + (Math.floor(x / 120) * 4 + inGroup));
  }
});

// --- 8 Touch-Capacitive Encoders ---
const encEls = [];
const encL = document.getElementById('enc-l'), encR = document.getElementById('enc-r');
for (let i = 0; i < 8; i++) {
  const col = document.createElement('div');
  col.className = 'enc-col';
  const well = document.createElement('div');
  well.className = 'enc-well';
  well.dataset.midi = 'enc:' + i;
  well.innerHTML =
    '<svg class="enc-svg" viewBox="0 0 48 48">' +
    '<circle cx="24" cy="24" r="19" fill="none" stroke="#232732" stroke-width="2.5" stroke-dasharray="89.5 120" transform="rotate(135 24 24)" stroke-linecap="round"/>' +
    '<circle class="enc-arc" cx="24" cy="24" r="19" fill="none" stroke="var(--active-accent)" stroke-width="2.5" stroke-dasharray="0 120" transform="rotate(135 24 24)" stroke-linecap="round"/>' +
    '<circle cx="24" cy="24" r="14.5" fill="#1b1e26" stroke="#363c4a" stroke-width="1"/>' +
    '<g class="enc-ndl" transform="rotate(-135 24 24)"><rect x="22.8" y="10.5" width="2.4" height="8" rx="1.2" fill="#e2e8f0"/></g>' +
    '</svg>';
  const lbl = document.createElement('span');
  lbl.className = 'enc-lbl mono';
  lbl.textContent = panel.paramNames[i];
  col.append(well, lbl);
  (i < 4 ? encL : encR).appendChild(col);
  encEls.push({ well, lbl, arc: well.querySelector('.enc-arc'), ndl: well.querySelector('.enc-ndl') });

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
    const fine = (e.shiftKey || fineLock) ? 0.2 : 1.0;
    const d = (lastY - e.clientY) * 0.0055 * fine;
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
    const fine = (e.shiftKey || fineLock) ? 0.2 : 1.0;
    const d = (-Math.sign(e.deltaY)) * 0.035 * fine;
    if (d !== 0) send('et:' + i + ':' + d.toFixed(4));
  }, { passive: false });
}

// --- 4D Nav Encoder ---
const navEnc = document.getElementById('nav-enc');
navEnc.addEventListener('click', () => send('b:25:1'));
navEnc.addEventListener('wheel', e => {
  e.preventDefault();
  if (e.deltaY !== 0) send('nt:' + (e.deltaY < 0 ? 1 : -1));
}, { passive: false });

// --- Smart Strip 25 live LEDs & touch ribbon ---
const smartLeds = document.getElementById('smart-leds');
const smartDots = [];
for (let i = 0; i < 25; i++) {
  const d = document.createElement('span');
  d.className = 'smart-dot';
  smartLeds.appendChild(d);
  smartDots.push(d);
}
const smartRibbon = document.getElementById('smart-ribbon');
const smartCursor = document.getElementById('smart-cursor');
function sendStripPos(e) {
  const r = smartRibbon.getBoundingClientRect();
  const p = Math.max(0, Math.min(1, (e.clientX - r.left) / Math.max(1, r.width)));
  panel.stripPos = p;
  send('sr:' + p.toFixed(3));
  renderStrip();
}
smartRibbon.addEventListener('pointerdown', e => {
  e.preventDefault();
  smartRibbon.setPointerCapture(e.pointerId);
  stripDrag = true;
  sendStripPos(e);
});
smartRibbon.addEventListener('pointermove', e => {
  if (stripDrag) sendStripPos(e);
});
const endStrip = e => {
  if (!stripDrag) return;
  if (smartRibbon.hasPointerCapture(e.pointerId)) smartRibbon.releasePointerCapture(e.pointerId);
  stripDrag = false;
  panel.stripPos = -1;
  send('sr:-1');
  renderStrip();
};
smartRibbon.addEventListener('pointerup', endStrip);
smartRibbon.addEventListener('pointercancel', endStrip);

function renderStrip() {
  const touched = panel.perform || panel.stripPos >= 0;
  const value = panel.perform && panel.stripPos < 0 ? panel.throwAmount : panel.stripPos;
  const pos = touched ? Math.max(0, Math.min(1, value)) : 0.5;
  const aLed = Math.round(pos * 24);
  for (let i = 0; i < 25; i++) {
    let lit = false;
    if (touched) {
      if (panel.perform) lit = i <= aLed;
      else if (panel.stripMode === 0) lit = i >= Math.min(12, aLed) && i <= Math.max(12, aLed);
      else if (panel.stripMode === 1 || panel.stripMode === 2) lit = i <= aLed;
      else lit = Math.abs(i - aLed) <= 1;
    } else if (panel.stripMode === 0 && i === 12) {
      lit = true;
    }
    smartDots[i].classList.toggle('lit', lit);
  }
  smartCursor.style.display = touched ? 'block' : 'none';
  if (touched) smartCursor.style.left = (pos * 100).toFixed(1) + '%';
  document.querySelectorAll('[data-sm]').forEach(b => {
    b.classList.toggle('active', panel.perform ? b.dataset.sm === '2' : Number(b.dataset.sm) === panel.stripMode);
  });
}

// --- Group Buttons A-H (Tracks 1-8) ---
const grpContainer = document.getElementById('groups');
const grpEls = [];
for (let i = 0; i < 8; i++) {
  const b = document.createElement('button');
  b.className = 'grp-btn mono';
  b.style.setProperty('--grp-col', COLORS[i]);
  b.innerHTML =
    '<span class="grp-l"><span class="grp-dot"></span><span class="grp-name">' + GROUPS[i] + '</span></span>' +
    '<span class="grp-badges"><span class="badge-s">S</span><span class="badge-m">M</span></span>' +
    '<span class="grp-bar"></span>';
  b.addEventListener('click', () => send('b:' + (6 + i) + ':1'));
  b.dataset.midi = 'b:' + (6 + i);
  grpContainer.appendChild(b);
  grpEls.push(b);
}

// --- 16 Performance Pads (0..3 bottom -> 12..15 top) ---
const padGrid = document.getElementById('pads');
const padEls = [];
for (let row = 0; row < 4; row++) {
  for (let col = 0; col < 4; col++) {
    const idx = (3 - row) * 4 + col;
    const p = document.createElement('button');
    p.className = 'pad mono';
    p.innerHTML = '<span class="pad-main"></span><span class="pad-sub"></span>';
    padGrid.appendChild(p);
    p.dataset.midi = 'pad:' + idx;
    padEls[idx] = { el: p, main: p.querySelector('.pad-main'), sub: p.querySelector('.pad-sub') };
    p.addEventListener('pointerdown', e => {
      e.preventDefault();
      send('ph:' + idx + ':0.85');
      if (panel.padMode === 3 && !panel.perform) return;
      p.setPointerCapture(e.pointerId);
      heldPads.set(e.pointerId, idx);
      litPads.add(idx);
      syncPadLit();
    });
    const up = e => {
      if (p.hasPointerCapture(e.pointerId)) p.releasePointerCapture(e.pointerId);
      const pidx = heldPads.get(e.pointerId);
      if (pidx !== undefined) {
        heldPads.delete(e.pointerId);
        litPads.delete(pidx);
        send('ph:' + pidx + ':0');
        syncPadLit();
      }
    };
    p.addEventListener('pointerup', up);
    p.addEventListener('pointercancel', up);
  }
}

// --- Generic Buttons & Toggles ---
document.querySelectorAll('[data-btn]').forEach(btn => {
  btn.addEventListener('click', () => send('b:' + btn.dataset.btn + ':1'));
});
document.querySelectorAll('[data-hold-btn]').forEach(btn => {
  const id = btn.dataset.holdBtn;
  btn.addEventListener('pointerdown', e => {
    e.preventDefault();
    btn.setPointerCapture(e.pointerId);
    send('b:' + id + ':1');
  });
  const rel = e => {
    if (btn.hasPointerCapture(e.pointerId)) btn.releasePointerCapture(e.pointerId);
    send('b:' + id + ':0');
  };
  btn.addEventListener('pointerup', rel);
  btn.addEventListener('pointercancel', rel);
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

document.getElementById('t-shift').addEventListener('click', () => {
  fineLock = !fineLock;
  send('b:26:' + (fineLock ? '1' : '0'));
  renderPanel();
});

// --- Render Functions ---
function renderEncoders() {
  const accent = COLORS[panel.track] || COLORS[0];
  for (let i = 0; i < 8; i++) {
    const v = Math.max(0, Math.min(1, panel.encoders[i] ?? 0));
    const deg = -135 + v * 270;
    const e = encEls[i];
    e.ndl.setAttribute('transform', 'rotate(' + deg.toFixed(1) + ' 24 24)');
    e.arc.setAttribute('stroke-dasharray', (v * 89.5).toFixed(1) + ' 120');
    e.lbl.textContent = (panel.paramNames && panel.paramNames[i]) || '';
    const active = panel.touched === i || dragEnc === i || hoverEnc === i;
    e.well.classList.toggle('touched', active);
    e.lbl.style.color = active ? accent : '#94a3b8';
  }
}

function syncPadLit() {
  for (let i = 0; i < 16; i++) {
    padEls[i].el.classList.toggle('lit', panel.perform ? ((panel.throwHeld >> i) & 1) === 1 : panel.padMode !== 3 && litPads.has(i));
  }
}

function renderPads() {
  const isStep = panel.padMode === 3 && !panel.perform;
  const len = Math.max(1, panel.seqLen || 16);
  const ph = panel.playing ? (panel.seqStep % len) : -1;
  const first = (panel.seqPage || 0) * 16;
  const labels = panel.padLabels || [];
  for (let i = 0; i < 16; i++) {
    const pe = padEls[i];
    pe.el.classList.remove('step-off', 'step-on', 'step-ph', 'step-sel', 'step-dim');
    pe.main.textContent = labels[i] || (isStep ? ('S' + (first + i + 1)) : ('P' + (i + 1)));
    if (isStep) {
      const on = ((panel.seqMask >> i) & 1) === 1 && first + i < len;
      pe.sub.textContent = first + i === panel.seqSel ? (panel.seqNote || '') : (on ? 'ON' : '');
      pe.el.classList.add(on ? 'step-on' : 'step-off');
      if (first + i === ph) pe.el.classList.add('step-ph');
      if (first + i === panel.seqSel) pe.el.classList.add('step-sel');
      if (first + i >= len) pe.el.classList.add('step-dim');
    } else {
      pe.sub.textContent = String(i + 1);
    }
  }
  syncPadLit();
}

function setSoftLed(btn, on, col) {
  btn.classList.toggle('active', on);
  btn.style.setProperty('--btn-accent', col);
  const led = btn.querySelector('.soft-led');
  led.style.backgroundColor = on ? col : '#9ca3af';
  led.style.boxShadow = on ? '0 0 8px ' + col : 'none';
}

function renderPanel() {
  const accent = COLORS[panel.track] || COLORS[0];
  document.documentElement.style.setProperty('--active-accent', accent);
  document.documentElement.style.setProperty('--active-glow', accent + '88');
  document.documentElement.style.setProperty('--active-pad-hi', accent + '88');
  document.documentElement.style.setProperty('--active-pad-lo', accent + '44');

  document.querySelectorAll('[data-soft-view]').forEach(b => {
    setSoftLed(b, Number(b.dataset.softView) === panel.view, accent);
  });
  document.querySelectorAll('[data-view-mark]').forEach(b => {
    b.classList.toggle('active', Number(b.dataset.viewMark) === panel.view);
  });

  const isMuted = ((panel.muted >> panel.track) & 1) === 1;
  const isSolo = ((panel.solo >> panel.track) & 1) === 1;

  setSoftLed(document.getElementById('btn-play'), !!panel.playing, '#38E070');
  setSoftLed(document.getElementById('btn-engine'), true, accent);
  setSoftLed(document.getElementById('btn-mute'), isMuted, '#F8F8F8');
  setSoftLed(document.getElementById('btn-dirty'), dirtyOn, '#FBBF24');

  document.getElementById('t-play').classList.toggle('play-on', !!panel.playing);
  document.getElementById('t-rec').classList.toggle('lit-red', !!panel.rec);
  document.getElementById('t-follow').classList.toggle('lit-green', !!panel.follow);
  document.getElementById('t-erase').classList.toggle('lit-amber', !!panel.eraseHeld);
  document.getElementById('t-stop').classList.toggle('lit-amber', !panel.playing);
  document.getElementById('b-rpt').classList.toggle('lit-cyan', !!panel.noteRepeat);
  const trOv = panel.overlay === 2;
  document.getElementById('b-tempo').classList.toggle('active', trOv && panel.transportFocus === 0);
  document.getElementById('b-swing').classList.toggle('active', trOv && panel.transportFocus === 1);
  document.getElementById('b-vol').classList.toggle('active', trOv && panel.transportFocus === 2);
  document.getElementById('t-shift').classList.toggle('active', fineLock);
  document.getElementById('c-fvel').classList.toggle('lit-amber', !!panel.fixedVel);
  document.getElementById('b-lock').classList.toggle('lit-amber', !!panel.lockActive);
  document.getElementById('c-events').classList.toggle('lit-red', !!panel.eventsMode);
  document.getElementById('c-dup').classList.toggle('lit-cyan', !!panel.dupHeld);
  document.getElementById('c-pat').classList.toggle('active', panel.overlay === 3);
  document.getElementById('c-scene').classList.toggle('active', panel.overlay === 3);
  document.getElementById('b-browser').classList.toggle('active', panel.overlay === 4);
  document.getElementById('b-pgprev').classList.toggle('lit-amber', panel.seqPage > 0);
  document.getElementById('b-pgnext').classList.toggle('lit-amber', panel.seqPage + 1 < panel.seqPages);
  document.getElementById('b-auto').classList.toggle('lit-red', !!panel.automation);
  document.getElementById('b-file').classList.toggle('active', panel.overlay === 5);
  document.getElementById('b-macro').classList.toggle('active', panel.overlay === 6);
  document.getElementById('b-macro').classList.toggle('lit-amber', !!panel.macroAssign);
  document.getElementById('c-sel').classList.toggle('lit-green', !!panel.songChain);
  document.getElementById('c-solo').classList.toggle('lit-cyan', isSolo);
  document.getElementById('c-mute').classList.toggle('lit-red', isMuted);

  document.querySelectorAll('[data-pm]').forEach(b => {
    const active = Number(b.dataset.pm) === panel.padMode;
    b.classList.toggle('active', active);
    b.classList.toggle('overlay-ring', active && (panel.overlay === 1 || !!panel.padOverlay));
  });

  grpEls.forEach((b, i) => {
    b.classList.toggle('active', i === panel.track);
    b.classList.toggle('muted', ((panel.muted >> i) & 1) === 1);
    b.classList.toggle('soloed', ((panel.solo >> i) & 1) === 1);
  });

  document.getElementById('t-eng').textContent = panel.engineName || '---';
  document.getElementById('t-load').textContent = (panel.audioLoad ?? 0).toFixed(1) + '%';
  document.getElementById('t-kbps').textContent = (panel.kbPerSec ?? 0).toFixed(1) + ' KB/s';
  document.getElementById('t-aud').textContent = panel.audioDesc || '---';
  const chd = panel.padMode === 2 && panel.chord ? (' ' + panel.chord) : '';
  document.getElementById('t-key').textContent =
    (panel.root || 'C') + ' ' + (panel.scale || 'MINOR') + chd + ' O' + (panel.octave ?? 2);
  document.getElementById('trk-summary').textContent =
    'TRK ' + (panel.track + 1) + ' (' + GROUPS[panel.track] + ') | ' + (panel.engineName || '---') +
    (isMuted ? ' | M' : '') + (isSolo ? ' | S' : '');

  renderStrip();
  renderEncoders();
  renderPads();
}

// --- Keyboard Shortcuts ---
window.addEventListener('keydown', e => {
  if (e.altKey || e.ctrlKey || e.metaKey) return;
  if (e.key === 'Shift') { if (!e.repeat) send('b:26:1'); return; }
  if (e.key === 'Tab') { e.preventDefault(); toggleDirty(); return; }
  if (e.key === ' ') { e.preventDefault(); if (!e.repeat) send('b:14:1'); return; }
  if (e.key === 'F1' || e.key === 'F2' || e.key === 'F3' || e.key === 'F4') {
    e.preventDefault();
    if (!e.repeat) send('b:' + (Number(e.key[1]) - 1) + ':1');
    return;
  }
  if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') { e.preventDefault(); if (!e.repeat) send('b:' + (e.key === 'ArrowLeft' ? 52 : 53) + ':1'); return; }
  if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { e.preventDefault(); send('nt:' + (e.key === 'ArrowDown' ? 1 : -1)); return; }
  if (e.key === 'Enter') { e.preventDefault(); if (!e.repeat) send('b:25:1'); return; }
  if (e.repeat) return;
  const k = e.key.toLowerCase();
  if (k >= '1' && k <= '8') { send('b:' + (5 + Number(k)) + ':1'); return; }
  if (k === 'q') { send('b:39:1'); return; }
  if (k === 'c') { send('b:30:1'); return; }
  if (k === 'r') { send('b:50:1'); return; }
  if (k === 'm') { send('b:4:1'); return; }
  if (k === 'l') { send('b:15:1'); return; }
  if (k === 'n') { send('b:5:1'); return; }
  if (k === 'b') { send('b:48:1'); return; }
  if (k === 'p') { send('b:49:1'); return; }
  if (k === 'z') { send('b:23:1'); return; }
  if (k === 'x') { send('b:24:1'); return; }
  const semi = KEYS.indexOf(k);
  if (semi >= 0 && !heldKeyNotes.has(k)) {
    const note = (panel.octave ?? 2) * 12 + 12 + semi;
    heldKeyNotes.set(k, note);
    send('on:' + note + ':0.85');
  }
});

window.addEventListener('keyup', e => {
  if (e.key === 'Shift' && !fineLock) { send('b:26:0'); return; }
  const k = e.key.toLowerCase();
  if (k === 'q') { send('b:39:0'); return; }
  if (k === 'c') { send('b:30:0'); return; }
  const note = heldKeyNotes.get(k);
  if (note !== undefined) {
    heldKeyNotes.delete(k);
    send('off:' + note);
  }
});

window.addEventListener('blur', releaseAll);

// --- MIDI keyboard (Web MIDI) ---
// The browser reads the keyboard and sends the same commands as the mouse, so the server needs nothing new.
// A binding maps a source ('cc:channel:number', 'note:channel:number' or 'pb:channel') to a target.
const MIDI_STORE = 'monad-midi-map';
// Buttons that act while held: SHIFT and every hold button on the page.
const HOLD_BUTTONS = [26, ...[...document.querySelectorAll('[data-hold-btn]')].map(b => Number(b.dataset.holdBtn))];
let bindings = {};
try { bindings = JSON.parse(localStorage.getItem(MIDI_STORE)) || {}; } catch (_) {}

let midiAccess = null, learning = false, learnTarget = '', learnEl = null;
const midiNotes = new Map();   // 'channel:note' -> note that is sounding
const midiSustained = new Set();
const midiDown = new Map();    // source -> what to send when the bound button or pad is let go
const midiLast = new Map();    // source -> last knob value, 0..127
let sustain = false, pitchHeld = false;

// KEYS AS PADS: 16 keys in a row act as the pads, so they follow PAD, KEYBOARD, CHORDS and STEP.
const PADS_STORE = 'monad-midi-pads';
let padKeys = null, padArming = false;  // padKeys: { ch, note } of pad 1
try { padKeys = JSON.parse(localStorage.getItem(PADS_STORE)); } catch (_) {}

function setPadKeys(keys) {
  releaseMidi();
  padKeys = keys;
  padArming = false;
  try { localStorage.setItem(PADS_STORE, JSON.stringify(keys)); } catch (_) {}
  renderMidi();
}

function padKeyTarget(ch, note) {
  if (!padKeys || ch !== padKeys.ch || note < padKeys.note || note > padKeys.note + 15) return undefined;
  return 'pad:' + (note - padKeys.note);
}

const midiEl = id => document.getElementById(id);

function targetName(t) {
  const [kind, n] = t.split(':');
  if (kind === 'enc') return 'KNOB ' + (Number(n) + 1);
  if (kind === 'pad') return 'PAD ' + (Number(n) + 1);
  if (kind === 'strip') return 'SMART STRIP';
  if (kind === 'nav') return '4D TURN';
  if (n >= 6 && n <= 13) return 'GROUP ' + GROUPS[n - 6];
  const el = document.querySelector('[data-btn="' + n + '"] .btn-t, [data-hold-btn="' + n + '"] .btn-t, ' +
                                    '[data-btn="' + n + '"] .soft-lbl');
  if (el) return el.textContent.replace(/^\W*(\d )?/, '');
  if (n === '26') return 'SHIFT';
  return { 21: 'PREV TRACK', 22: 'NEXT TRACK', 23: 'OCT DOWN', 24: 'OCT UP', 25: '4D PUSH' }[n] || 'BUTTON ' + n;
}

function sourceName(src) {
  const [kind, ch, n] = src.split(':');
  const where = ' ch' + (Number(ch) + 1);
  if (kind === 'pb') return 'PITCH WHEEL' + where;
  return (kind === 'cc' ? 'CC ' : 'NOTE ') + n + where;
}

function saveBindings() {
  try { localStorage.setItem(MIDI_STORE, JSON.stringify(bindings)); } catch (_) {}
  renderMidi();
}

function renderMidi() {
  const list = midiEl('midi-maps');
  list.textContent = '';
  for (const src of Object.keys(bindings)) {
    const chip = document.createElement('button');
    chip.className = 'midi-chip';
    chip.textContent = sourceName(src) + ' → ' + targetName(bindings[src]);
    chip.title = 'Click to remove';
    chip.addEventListener('click', () => { releaseMidi(); delete bindings[src]; saveBindings(); });
    list.appendChild(chip);
  }
  const pads = midiEl('midi-pads');
  pads.hidden = !midiAccess;
  pads.classList.toggle('on', padArming || !!padKeys);
  pads.textContent = padKeys ? 'KEYS AS PADS: NOTES ' + padKeys.note + '–' + (padKeys.note + 15) : 'KEYS AS PADS';
  midiEl('midi-learn').classList.toggle('on', learning);
  midiEl('midi-learn').hidden = !midiAccess;
  midiEl('midi-clear').hidden = !midiAccess || !(Object.keys(bindings).length || padKeys);
  if (!midiAccess) return;
  const names = [...midiAccess.inputs.values()].filter(p => p.state === 'connected').map(p => p.name);
  midiEl('midi-status').textContent = learning
    ? (learnTarget ? 'Now move or press a control on the keyboard for ' + targetName(learnTarget)
                   : 'Click a control on the page')
    : padArming ? 'Press the key that should be pad 1' : (names.join(', ') || 'No MIDI device found');
}

function setLearnTarget(target, el) {
  if (learnEl) learnEl.classList.remove('learn-target');
  learnTarget = target;
  learnEl = el || null;
  if (learnEl) learnEl.classList.add('learn-target');
  renderMidi();
}

function setLearning(on) {
  releaseMidi();
  padArming = false;
  learning = on;
  document.body.classList.toggle('learning', on);
  setLearnTarget('', null);
}

// While learning, a click on the page picks a target and does not reach the control.
function learnClick(e) {
  if (!learning || !e.target.closest('.chassis')) return;
  e.preventDefault();
  e.stopPropagation();
  if (e.type !== 'pointerdown') return;
  const el = e.target.closest('[data-midi],[data-btn],[data-hold-btn],#smart-ribbon,#nav-enc,#t-shift');
  if (!el) return;
  let target = el.dataset.midi;
  if (!target) {
    if (el.id === 'smart-ribbon') target = 'strip';
    else if (el.id === 'nav-enc') target = 'nav';
    else if (el.id === 't-shift') target = 'b:26';
    else target = 'b:' + (el.dataset.btn || el.dataset.holdBtn);
  }
  setLearnTarget(target, el);
}
['pointerdown', 'pointerup', 'click'].forEach(t => document.addEventListener(t, learnClick, true));

// Buttons and pads. value is 0..127.
function midiPress(src, target, value, isNote) {
  const down = isNote ? value > 0 : value >= 64;
  if (down === midiDown.has(src)) return;
  if (!down) {
    const off = midiDown.get(src);
    midiDown.delete(src);
    if (off) send(off);
    if (off.startsWith('ph:')) { litPads.delete(Number(off.split(':')[1])); syncPadLit(); }
    return;
  }
  const [kind, n] = target.split(':');
  if (kind === 'pad') {
    send('ph:' + n + ':' + (isNote ? (value / 127).toFixed(3) : '0.85'));
    midiDown.set(src, 'ph:' + n + ':0');
    litPads.add(Number(n));
    syncPadLit();
  } else {
    send('b:' + n + ':1');
    midiDown.set(src, HOLD_BUTTONS.includes(Number(n)) ? 'b:' + n + ':0' : '');
  }
}

// Knobs, sliders and wheels. The page's encoders are endless, so a knob sends how far it moved.
// The two ends send a full turn, which brings a knob and its parameter back together.
function midiTurn(src, target, value) {
  const last = midiLast.get(src);
  midiLast.set(src, value);
  if (target === 'nav') {
    if (last !== undefined && (value >> 2) !== (last >> 2)) send('nt:' + (value > last ? 1 : -1));
    return;
  }
  let d = last === undefined ? 0 : (value - last) / 127;
  if (value === 0) d = -1;
  if (value === 127) d = 1;
  if (d !== 0) send('et:' + target.split(':')[1] + ':' + d.toFixed(4));
}

function midiStrip(pos) {  // pos 0..1, or -1 to let go
  pitchHeld = pos >= 0;
  send('sr:' + (pos < 0 ? '-1' : pos.toFixed(3)));
}

function noteOff(key) {
  const note = midiNotes.get(key);
  if (note === undefined) return;
  midiNotes.delete(key);
  midiSustained.delete(key);
  send('off:' + note);
}

function releaseMidi() {
  for (const key of [...midiNotes.keys()]) noteOff(key);
  for (const off of midiDown.values()) {
    if (off) send(off);
    if (off.startsWith('ph:')) litPads.delete(Number(off.split(':')[1]));
  }
  syncPadLit();
  midiDown.clear();
  midiLast.clear();
  sustain = false;
  if (pitchHeld) midiStrip(-1);
}

function onMidi(e) {
  const [status, a = 0, b = 0] = e.data;
  const type = status & 0xF0, ch = status & 0x0F;
  const isNote = type === 0x90 || type === 0x80;
  let src, value;
  if (isNote) { src = 'note:' + ch + ':' + a; value = type === 0x90 ? b : 0; }
  else if (type === 0xB0) { src = 'cc:' + ch + ':' + a; value = b; }
  else if (type === 0xE0) { src = 'pb:' + ch; value = (b << 7) | a; }  // 0..16383, centre 8192
  else return;

  if (learning) {
    if (!learnTarget || (isNote && !value)) return;
    const continuous = learnTarget === 'strip' || learnTarget === 'nav' || learnTarget.startsWith('enc:');
    if (isNote && continuous) return;  // a key cannot turn a knob
    if (type === 0xE0 && learnTarget !== 'strip') return;
    bindings[src] = learnTarget;
    saveBindings();
    setLearnTarget('', null);
    return;
  }

  if (padArming) {
    if (isNote && value) setPadKeys({ ch, note: Math.min(a, 112) });
    return;
  }

  const target = bindings[src] || (isNote ? padKeyTarget(ch, a) : undefined);
  if (type === 0xE0) {  // the pitch wheel plays the Smart Strip unless it was mapped
    if (!target || target === 'strip') midiStrip(value === 8192 ? -1 : value / 16383);
  } else if (target) {
    if (target === 'strip') midiStrip(value / 127);
    else if (target === 'nav' || target.startsWith('enc:')) midiTurn(src, target, value);
    else midiPress(src, target, value, isNote);
  } else if (isNote) {
    const key = ch + ':' + a;
    noteOff(key);  // struck again while the pedal holds it
    if (value) {
      midiNotes.set(key, a);
      send('on:' + a + ':' + (value / 127).toFixed(3));
    }
  } else if (a === 64) {  // sustain pedal
    sustain = value >= 64;
    if (!sustain) for (const key of [...midiSustained]) noteOff(key);
  }
}

// A note-off under the pedal is kept until the pedal comes up.
function onMidiMessage(e) {
  const [status, a = 0, b = 0] = e.data;
  const off = (status & 0xF0) === 0x80 || ((status & 0xF0) === 0x90 && b === 0);
  const key = (status & 0x0F) + ':' + a;
  if (off && sustain && !learning && midiNotes.has(key)) midiSustained.add(key);
  else onMidi(e);
}

function scanMidi() {
  for (const input of midiAccess.inputs.values()) input.onmidimessage = onMidiMessage;
  renderMidi();
}

async function connectMidi() {
  if (!navigator.requestMIDIAccess) {
    midiEl('midi-status').textContent = window.isSecureContext
      ? 'This browser has no Web MIDI. Use Chrome, Edge or Firefox.'
      : 'MIDI is blocked on this address. Open the page as localhost, or see the README.';
    return;
  }
  try {
    midiAccess = await navigator.requestMIDIAccess();
  } catch (err) {
    midiEl('midi-status').textContent = 'MIDI was not allowed: ' + err.message;
    return;
  }
  midiAccess.onstatechange = e => {
    if (e.port.type === 'input' && e.port.state === 'disconnected') releaseMidi();
    scanMidi();
  };
  midiEl('midi-connect').hidden = true;
  scanMidi();
}

midiEl('midi-connect').addEventListener('click', connectMidi);
midiEl('midi-pads').addEventListener('click', () => {
  if (padKeys) { setPadKeys(null); return; }
  if (learning) setLearning(false);
  padArming = !padArming;
  renderMidi();
});
midiEl('midi-learn').addEventListener('click', () => setLearning(!learning));
midiEl('midi-clear').addEventListener('click', () => { setPadKeys(null); bindings = {}; saveBindings(); });
window.addEventListener('keydown', e => { if (e.key === 'Escape' && learning) setLearning(false); });
window.addEventListener('pagehide', releaseMidi);
renderMidi();
// Connect without a click if the browser already has permission.
if (navigator.permissions) {
  navigator.permissions.query({ name: 'midi' }).then(p => { if (p.state === 'granted') connectMidi(); }, () => {});
}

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
        renderPanel();
      }
    } catch (_) {}
  };
  ws.onclose = () => {
    wsLed.classList.remove('on');
    releaseAll();
    releaseMidi();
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

}  // namespace monad
