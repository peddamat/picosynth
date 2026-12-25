#pragma once

namespace monad {

inline constexpr const char kWebFilesHtml[] = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<title>picosynth files</title>
<style>
*{box-sizing:border-box}
body{margin:0 auto;padding:16px;max-width:900px;background:#0d0f14;color:#e5e7eb;font:15px/1.5 system-ui,sans-serif}
a{color:#38b8ff}
h1{font-size:20px;margin:0}
h2{font-size:16px;margin:24px 0 4px}
header{display:flex;gap:16px;align-items:baseline;flex-wrap:wrap}
.note{color:#94a3b8}
.drop{border:1px dashed #475569;border-radius:6px;padding:8px 12px;margin:4px 0 8px}
.drop.over{border-color:#38b8ff;background:#13202c}
button{font:inherit;color:#e2e8f0;background:#1b1e26;border:1px solid #475569;border-radius:4px;padding:3px 10px;cursor:pointer}
ul{list-style:none;margin:0;padding:0;max-height:45vh;overflow:auto}
li{display:flex;justify-content:space-between;gap:12px;padding:2px 4px;border-top:1px solid #1b1e26}
li a{overflow-wrap:anywhere;text-decoration:none}
li span{color:#94a3b8;white-space:nowrap}
#log div.bad{color:#fb7185}
</style>
</head>
<body>
<header>
  <h1>Files on the card</h1>
  <span id="free" class="note"></span>
  <a href="/">Back to the groovebox</a>
</header>
<div id="log" role="status"></div>
<div id="folders"></div>
<script>
'use strict';
const KINDS = {
  SAMPLES: ['WAV, SoundFont (.sf2) and DX7 banks (.syx)', /\.(wav|sf2|syx)$/i],
  PROJECTS: ['Projects (.monad)', /\.monad$/i],
  BUNDLES: ['Projects with their files. Choose or drop the whole folder of a bundle', /\.(monad|wav|sf2|syx)$/i],
};
const el = (tag, props, ...inside) => {
  const e = Object.assign(document.createElement(tag), props);
  e.append(...inside);
  return e;
};
const size = n => n < 1e6 ? Math.ceil(n / 1e3) + ' KB' : n < 1e9 ? (n / 1e6).toFixed(1) + ' MB' : (n / 1e9).toFixed(1) + ' GB';
const url = (folder, name) => '/files/card/' + [folder, ...name.split('/')].map(encodeURIComponent).join('/');
const log = document.getElementById('log');
const say = (text, bad) => { const e = el('div', {textContent: text, className: bad ? 'bad' : ''}); log.append(e); return e; };
let card = null, busy = false;

function put(folder, name, file, line) {
  return new Promise(done => {
    const x = new XMLHttpRequest();
    const known = card[folder].some(f => f[0].toLowerCase() === name.toLowerCase());
    if (known && !confirm(name + ' is on the card already. Replace it?')) { line.textContent = name + ': kept'; done(true); return; }
    x.open('PUT', url(folder, name) + (known ? '?replace=1' : ''));
    x.upload.onprogress = e => { line.textContent = name + ': ' + Math.floor(100 * e.loaded / Math.max(1, e.total)) + ' %'; };
    x.onload = () => {
      const good = x.status === 200 || x.status === 201;
      line.textContent = name + ': ' + (good ? 'done' : x.responseText || 'failed (' + x.status + ')');
      line.className = good ? '' : 'bad';
      done(good);
    };
    x.onerror = () => { line.textContent = name + ': the connection was lost'; line.className = 'bad'; done(false); };
    x.send(file);
  });
}

// files: [path below the folder, File]
async function upload(folder, files) {
  if (busy) say('Wait until the upload is done, then choose them again', true);
  if (busy || !card) return;
  busy = true;
  log.textContent = '';
  const good = files.filter(f => KINDS[folder][1].test(f[0]) && !f[0].split('/').some(p => p.startsWith('.')));
  if (good.length < files.length) say((files.length - good.length) + ' files of other kinds were left out');
  // The project last, so that a bundle is not in the list before it is whole.
  good.sort((a, b) => /\.monad$/i.test(a[0]) - /\.monad$/i.test(b[0]));
  for (const [name, file] of good) if (!await put(folder, name, file, say(name + ': waiting'))) break;
  busy = false;
  load();
}

async function dropped(items) {
  const files = [];
  const walk = async (entry, path) => {
    if (entry.isFile) files.push([path + entry.name, await new Promise((r, e) => entry.file(r, e))]);
    if (!entry.isDirectory) return;
    const reader = entry.createReader();
    for (;;) {
      const some = await new Promise((r, e) => reader.readEntries(r, e));
      if (!some.length) break;
      for (const s of some) await walk(s, path + entry.name + '/');
    }
  };
  const entries = [...items].map(i => i.webkitGetAsEntry()).filter(Boolean);
  for (const e of entries) await walk(e, '');
  return files;
}

function show() {
  document.getElementById('free').textContent = size(card.free) + ' free' + (card.all ? '' : ', not all files are shown');
  const root = document.getElementById('folders');
  root.textContent = '';
  for (const folder of Object.keys(KINDS)) {
    const wholeFolder = folder === 'BUNDLES';
    const input = el('input', {type: 'file', multiple: true, hidden: true, webkitdirectory: wholeFolder});
    input.onchange = () => upload(folder, [...input.files].map(f => [f.webkitRelativePath || f.name, f]));
    const drop = el('div', {className: 'drop'},
                    el('button', {textContent: wholeFolder ? 'Choose a folder' : 'Choose files', onclick: () => input.click()}),
                    ' or drop them here. ', el('span', {className: 'note', textContent: KINDS[folder][0]}), input);
    drop.ondragover = e => { e.preventDefault(); drop.classList.add('over'); };
    drop.ondragleave = () => drop.classList.remove('over');
    drop.ondrop = async e => {
      e.preventDefault();
      drop.classList.remove('over');
      try { upload(folder, await dropped(e.dataTransfer.items)); }
      catch (error) { say('The browser cannot read what was dropped', true); }
    };
    const list = el('ul', {});
    for (const [name, bytes] of card[folder])
      list.append(el('li', {}, el('a', {href: url(folder, name), download: name.split('/').pop(), textContent: name}),
                     el('span', {textContent: size(bytes)})));
    root.append(el('h2', {textContent: folder}), drop, list);
  }
}

async function load() {
  try {
    const r = await fetch('/files/list');
    if (!r.ok) { say(await r.text(), true); return; }
    card = await r.json();
    show();
  } catch (e) { say('The groovebox does not answer', true); }
}
window.ondragover = window.ondrop = e => e.preventDefault();
load();
</script>
</body>
</html>
)HTML";

}  // namespace monad
