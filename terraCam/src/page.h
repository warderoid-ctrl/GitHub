#pragma once

// The setup page: live preview, IR switch, and settings. Served at "/".
// The stream lives on port 81 of whatever host the page was loaded from,
// so it works on the home network and on the setup hotspot alike.
static const char PAGE_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>terraCam</title>
<style>
:root{--shell:#17321B;--lime:#E5F15C;--coral:#E83B68;--teal:#66CCCC}
*{box-sizing:border-box}
body{margin:0;font:15px/1.4 system-ui,sans-serif;background:var(--shell);color:#eef}
main{max-width:760px;margin:auto;padding:16px}
h1{color:var(--lime);margin:.2em 0 .6em;font-size:24px}
h2{font-size:15px;color:var(--teal);margin:1.4em 0 .5em;text-transform:uppercase;letter-spacing:.08em}
#view{width:100%;background:#000;border-radius:8px;min-height:200px;display:block}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin:8px 0}
button,a.btn{background:var(--lime);color:var(--shell);border:0;border-radius:6px;padding:8px 14px;font-weight:700;cursor:pointer;text-decoration:none}
button.off{background:#355;color:#eef}
label{display:block;margin:8px 0 2px;font-size:13px;color:#cdd}
input,select{width:100%;padding:8px;border-radius:6px;border:1px solid #476;background:#0d1f10;color:#eef;font:inherit}
.check{display:flex;gap:8px;align-items:center}.check input{width:auto}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:0 12px}
#msg{color:var(--lime);min-height:1.4em}
small{color:#9ab}
#tllist{display:grid;grid-template-columns:repeat(auto-fill,minmax(160px,1fr));gap:10px}
.tl{background:#0d1f10;border-radius:8px;padding:6px;font-size:13px}
.tl img{width:100%;border-radius:4px;display:block;background:#000;aspect-ratio:4/3;object-fit:cover}
.tl a{color:var(--teal)}.tl .del{color:var(--coral);cursor:pointer;float:right}
code{color:var(--lime)}
</style></head><body><main>
<h1>terraCam</h1>
<img id="view" alt="Live view">
<div class="row">
  <button id="ir" class="off">IR light: off</button>
  <a class="btn" href="/snapshot" target="_blank">Snapshot</a>
  <small id="stat"></small>
</div>
<p><small>terraForge: set the machine's camera to <code id="url"></code></small></p>

<h2>Timelapse</h2>
<div class="row"><span id="tlstat">…</span></div>
<div class="row">
  <button id="tlstart" type="button">Start recording</button>
  <button id="tlstop" type="button" class="off">Stop</button>
</div>
<div id="tllist"></div>

<form id="f">
<h2>Timelapse settings</h2>
<label class="check"><input type="checkbox" name="follow">Record every job the plotter runs</label>
<div class="grid">
<div><label>Plotter address</label><input name="fluidncHost" placeholder="terrapen.local"></div>
<div><label>Seconds between frames</label><input name="tlInterval" type="number" min="1" max="600"></div>
</div>
<h2>Picture</h2>
<div class="grid">
<div><label>Resolution</label><select name="frameSize">
<option>QVGA</option><option>VGA</option><option>SVGA</option><option>XGA</option>
<option>HD</option><option>SXGA</option><option>UXGA</option><option>QXGA</option></select></div>
<div><label>JPEG quality (4 best, 40 smallest)</label><input name="quality" type="number" min="4" max="40"></div>
<div><label>Max frames per second</label><input name="maxFps" type="number" min="1" max="30"></div>
<div></div>
<label class="check"><input type="checkbox" name="hmirror">Mirror</label>
<label class="check"><input type="checkbox" name="vflip">Flip vertically</label>
<label class="check"><input type="checkbox" name="irOnBoot">IR light on at power-up</label>
</div>
<h2>Network</h2>
<label>Wi-Fi name</label><input name="ssid" autocomplete="off">
<label>Wi-Fi password <small id="passnote"></small></label><input name="pass" type="password" autocomplete="new-password">
<label>Name on the network (<code>name.local</code>)</label><input name="host">
<div class="row"><button>Save</button><span id="msg"></span></div>
<small>Network changes restart the camera.</small>
</form>
</main>
<script>
const $=s=>document.querySelector(s), f=$('#f');
const streamUrl='http://'+location.hostname+':81/stream';
$('#view').src=streamUrl;
let irOn=false;
function showIr(){const b=$('#ir');b.textContent='IR light: '+(irOn?'on':'off');b.className=irOn?'':'off'}
async function load(){
  const s=await (await fetch('/settings')).json();
  for(const [k,v] of Object.entries(s)){const el=f.elements[k];if(!el)continue;
    if(el.type==='checkbox')el.checked=v;else el.value=v}
  $('#passnote').textContent=s.hasPass?'(saved; leave blank to keep it)':'';
  $('#url').textContent='http://'+s.host+'.local:81/stream';
}
async function status(){
  try{const s=await (await fetch('/status')).json();irOn=s.ir;showIr();
    $('#stat').textContent=s.width+'×'+s.height+' · '+s.ip+' · Wi-Fi '+s.rssi+' dBm'}catch(e){}
}
function fmtDur(s){s=s|0;const h=s/3600|0,m=(s%3600)/60|0;return h?h+'h '+m+'m':m+'m '+(s%60)+'s'}
function fmtDate(t){return t?new Date(t*1000).toLocaleString([], {dateStyle:'medium',timeStyle:'short'}):''}
async function timelapses(){
  try{
    const r=await (await fetch('/timelapses')).json();
    if(!r.sd){$('#tlstat').textContent='No SD card: put one in and restart.';$('#tllist').innerHTML='';return}
    const c=r.current;
    $('#tlstat').textContent=(r.recording?'● Recording '+c.job+': '+c.frames+' frames'+(c.paused?' (paused)':''):'Not recording')+' · '+r.freeMB+' MB free';
    const items=r.items.sort((a,b)=>b.id.localeCompare(a.id));
    $('#tllist').innerHTML=items.map(t=>'<div class="tl"><a href="/timelapses/frame?id='+t.id+'" target="_blank"><img loading="lazy" src="/timelapses/frame?id='+t.id+'&n=0"></a>'+
      (t.recording?'':'<span class="del" data-id="'+t.id+'">delete</span>')+
      '<b>'+(t.job||t.id)+'</b><br><small>'+(t.frames||0)+' frames · '+fmtDur(t.durationS)+'<br>'+fmtDate(t.started)+'</small></div>').join('');
    for(const d of document.querySelectorAll('.del'))d.onclick=async()=>{
      if(!confirm('Delete timelapse '+d.dataset.id+'?'))return;
      await fetch('/timelapses/delete?id='+d.dataset.id,{method:'POST'});timelapses()};
  }catch(e){}
}
$('#tlstart').onclick=async()=>{await fetch('/timelapse/start?job=manual',{method:'POST'});setTimeout(timelapses,800)};
$('#tlstop').onclick=async()=>{await fetch('/timelapse/stop',{method:'POST'});setTimeout(timelapses,2500)};
$('#ir').onclick=async()=>{irOn=!irOn;showIr();await fetch('/ir?on='+(irOn?1:0),{method:'POST'})};
f.onsubmit=async e=>{e.preventDefault();
  const body=new URLSearchParams();
  for(const el of f.elements){if(!el.name)continue;
    body.append(el.name,el.type==='checkbox'?(el.checked?'1':'0'):el.value)}
  const r=await fetch('/settings',{method:'POST',body});
  const j=await r.json();$('#msg').textContent=j.restart?'Saved. Restarting…':'Saved.';
  if(!j.restart){$('#view').src=streamUrl+'?t='+Date.now();status()}
};
load();status();timelapses();setInterval(status,5000);setInterval(timelapses,10000);
</script></body></html>)HTML";
