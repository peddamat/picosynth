#!/usr/bin/env python3
"""Makes a page to listen to every factory sound and to mark which to keep and which to drop.

usage: python3 tools/make_listening_page.py PHRASES OUT.html [SONG.wav...]

PHRASES is a folder written by `audio_test phrases PHRASES`: a WAV file for each sound, named "ENGINE NAME.wav". Needs
ffmpeg with Opus. Everything is in the one file, so it works from a disk without a server. The marks stay in the browser, and a
button copies them as text.
"""
import base64
import concurrent.futures
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KINDS = "kits perc bass sub keys organ bells pluck strings brass voice pad lead stab chip fx start".split()
ENGINES = dict(kit="KIT", poly="POLY", daisy="ANALOG", plaits="PLAITS", dx7="DX7", soundfont="SF2", sampler="SAMPLER")

PAGE = r"""<!DOCTYPE html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>picosynth: listen and choose</title>
<style>
:root{color-scheme:dark;--bg:#0b0b0c;--panel:#1a1a1c;--raised:#2b2b2e;--text:#f4f4f4;--dim:#a0a0a4;--accent:#ff8a3c;--keep:#4bd37b;--drop:#ff5a5a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:16px/1.4 "Barlow Semi Condensed","Segoe UI",system-ui,sans-serif}
header{position:sticky;top:0;background:var(--bg);padding:14px 18px 10px;border-bottom:1px solid var(--raised);z-index:1}
h1{font-size:19px;margin:0 0 4px}p{margin:0 0 8px;color:var(--dim)}
.row{display:flex;flex-wrap:wrap;gap:5px;margin-top:6px}
button{font:inherit;color:var(--text);background:var(--panel);border:1px solid transparent;border-radius:5px;padding:5px 10px;cursor:pointer}
button:hover{background:var(--raised)}button:focus-visible{outline:2px solid var(--accent)}
.row button.on{background:var(--accent);color:#000}
main{padding:10px 18px 60px;max-width:1100px}
.sound{display:grid;grid-template-columns:minmax(150px,1.1fr) 76px 68px minmax(180px,3fr) auto;gap:10px;align-items:center;padding:5px 8px;border-radius:6px}
.sound:hover{background:var(--panel)}.sound.now{background:var(--raised)}
.sound .name{text-align:left;font-weight:600}.sound small{color:var(--dim)}.sound .about{color:var(--dim)}
.marks{display:flex;gap:4px}.marks .on.keep{background:var(--keep);color:#000}.marks .on.drop{background:var(--drop);color:#000}
input{font:inherit;width:140px;background:var(--panel);color:var(--text);border:1px solid var(--raised);border-radius:5px;padding:4px 7px}
textarea{width:100%;height:170px;margin-top:10px;background:var(--panel);color:var(--text);border:1px solid var(--raised);font:13px/1.4 monospace}
@media(max-width:820px){.sound{grid-template-columns:1fr auto}.sound .about{grid-column:1/-1;order:5}}
</style>
<header><h1>Listen and choose</h1>
<p><span id="count"></span> Space plays again, up and down move, K keeps, D drops. Marks stay in this browser.</p>
<div class="row" id="kinds"></div><div class="row" id="engines"></div>
<div class="row"><button id="unmarked">Only unmarked</button><button id="copy">Copy my marks as text</button></div>
<textarea id="out" hidden readonly></textarea></header>
<main id="list"></main>
<script>
const SOUNDS=__SOUNDS__;
const KEY="picosynth-marks-1";let marks={};try{marks=JSON.parse(localStorage.getItem(KEY)||"{}")}catch(e){}
let kind="all",engine="all",only=false,now=null;const audio=new Audio();
const $=id=>document.getElementById(id),id=s=>s.engine+"/"+s.name;
const save=()=>{try{localStorage.setItem(KEY,JSON.stringify(marks))}catch(e){}count()};
const shown=()=>SOUNDS.filter(s=>(kind==="all"||s.kind===kind)&&(engine==="all"||s.engine===engine)&&(!only||!(marks[id(s)]||{}).m||s===now));
function count(){const v=Object.values(marks);$("count").textContent=SOUNDS.length+" entries, "+v.filter(m=>m.m==="keep").length+" kept, "+v.filter(m=>m.m==="drop").length+" dropped."}
function play(s){now=s;audio.src="data:audio/ogg;base64,"+s.audio;audio.play();document.querySelectorAll(".sound").forEach(e=>e.classList.toggle("now",e.dataset.id===id(s)));
 const e=document.querySelector(".sound.now");if(e)e.scrollIntoView({block:"nearest"})}
function mark(s,m){const o=marks[id(s)]=marks[id(s)]||{};o.m=o.m===m?"":m;save();draw()}
function el(tag,cls,text){const e=document.createElement(tag);if(cls)e.className=cls;if(text!=null)e.textContent=text;return e}
function draw(){const list=$("list");list.textContent="";for(const s of shown()){const m=marks[id(s)]||{},r=el("div","sound"+(s===now?" now":""));r.dataset.id=id(s);
 const n=el("button","name",s.name);n.onclick=()=>play(s);r.append(n,el("small","",s.kind.toUpperCase()),el("small","",s.title),el("span","about",s.about));
 const k=el("div","marks");for(const w of["keep","drop"]){const b=el("button",w+(m.m===w?" on":""),w);b.onclick=()=>mark(s,w);k.append(b)}
 const i=el("input");i.placeholder="note";i.value=m.note||"";i.setAttribute("aria-label","Note for "+s.name);i.oninput=()=>{(marks[id(s)]=marks[id(s)]||{}).note=i.value;save()};k.append(i);r.append(k);list.append(r)}}
function tabs(where,names,get,set){const box=$(where);for(const [value,text] of names){const b=el("button","",text);b.onclick=()=>{set(value);[...box.children].forEach(c=>c.classList.toggle("on",c===b));draw()};if(value===get())b.className="on";box.append(b)}}
const uniq=f=>[...new Set(SOUNDS.map(f))];
tabs("kinds",[["all","ALL"],...uniq(s=>s.kind).map(k=>[k,k.toUpperCase()])],()=>kind,v=>kind=v);
tabs("engines",[["all","ALL ENGINES"],...uniq(s=>s.engine).map(e=>[e,SOUNDS.find(s=>s.engine===e).title])],()=>engine,v=>engine=v);
$("unmarked").onclick=e=>{only=!only;e.target.classList.toggle("on",only);draw()};
$("copy").onclick=()=>{const t=SOUNDS.filter(s=>marks[id(s)]&&(marks[id(s)].m||marks[id(s)].note)).map(s=>(marks[id(s)].m||"note")+"\t"+id(s)+(marks[id(s)].note?"\t"+marks[id(s)].note:"")).join("\n");
 const o=$("out");o.hidden=false;o.value=t||"Nothing is marked yet.";o.select();if(navigator.clipboard)navigator.clipboard.writeText(t).catch(()=>{})};
addEventListener("keydown",e=>{if(/INPUT|TEXTAREA/.test(e.target.tagName))return;const l=shown(),at=l.indexOf(now),k=e.key.toLowerCase();
 if(k===" "||k==="arrowdown"||k==="arrowup"){e.preventDefault();const s=k===" "?now||l[0]:l[Math.max(0,Math.min(l.length-1,at+(k==="arrowdown"?1:-1)))];if(s)play(s)}
 else if((k==="k"||k==="d")&&now&&!e.ctrlKey&&!e.metaKey)mark(now,k==="k"?"keep":"drop")});
count();draw();
</script></html>
"""


def opus(path, rate):
    done = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-c:a", "libopus", "-b:a", rate, "-f", "ogg", "-"],
                          capture_output=True, check=True)
    return base64.b64encode(done.stdout).decode("ascii")


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    folder, out, songs = sys.argv[1], sys.argv[2], sys.argv[3:]
    sounds = []
    with open(os.path.join(ROOT, "presets", "factory.sounds"), encoding="utf-8") as f:
        for line in f:
            m = re.match(r'sound engine=(\w+) category=(\w+) name="([^"]*)".* about="(.*)"$', line.rstrip("\n"))
            if m:
                sounds.append(dict(engine=m[1], title=ENGINES[m[1]], kind=m[2], name=m[3], about=m[4]))
    sounds.sort(key=lambda s: KINDS.index(s["kind"]))
    paths = [os.path.join(folder, f"{s['engine']} {s['name']}.wav") for s in sounds]
    for path in songs:
        name = os.path.splitext(os.path.basename(path))[0]
        sounds.insert(0, dict(engine="demo", title="SONG", kind="songs", name=name, about="A demo song made of factory sounds only."))
        paths.insert(0, path)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for sound, audio in zip(sounds, pool.map(lambda p: opus(p, "96k" if p in songs else "56k"), paths)):
            sound["audio"] = audio
    # "</" would end the script
    text = PAGE.replace("__SOUNDS__", json.dumps(sounds).replace("</", "<\\/"))
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"{out}: {len(sounds)} entries, {len(text) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
