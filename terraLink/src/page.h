#pragma once
// The setup page, served at http://terralink.local/
static const char SETUP_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>terraLink setup</title>
<style>
:root{--shell:#17321B;--lime:#E5F15C;--coral:#E83B68;--teal:#66CCCC}
*{box-sizing:border-box}body{margin:0;background:var(--shell);color:#f4f6ee;font:16px/1.45 system-ui,sans-serif}
main{max-width:560px;margin:0 auto;padding:20px 16px 60px}
h1{font-size:26px;margin:8px 0 2px;color:var(--lime)}h2{font-size:17px;margin:26px 0 8px;color:var(--teal)}
p{margin:6px 0;color:#cfd8cc}.card{background:#1f4024;border-radius:12px;padding:14px 16px;margin:10px 0}
label{display:flex;justify-content:space-between;align-items:center;gap:12px;margin:9px 0}
input,select{font:inherit;width:48%;padding:8px 10px;border-radius:8px;border:1px solid #3d6143;background:#12281a;color:#fff}
input[type=checkbox]{width:22px;height:22px}
button{font:inherit;font-weight:700;border:0;border-radius:10px;padding:11px 18px;background:var(--lime);color:var(--shell);cursor:pointer;margin:6px 6px 0 0}
button.alt{background:#2d5533;color:#fff}button.stop{background:var(--coral);color:#fff}
#st{font-weight:700}.ok{color:var(--lime)}.bad{color:var(--coral)}small{color:#9fb09d}
</style></head><body><main>
<h1>terraLink</h1><p>AxiDraw and NextDraw bridge for terraDial and terraForge.</p>
<div class="card"><div>Plotter: <span id="st">checking…</span></div><small id="fw"></small><br><small id="net"></small></div>

<form id="f">
<h2>Plotter</h2><div class="card">
<label>Model<select name="model" id="model"></select></label>
<label>Travel X (mm)<input name="tx" type="number" step="0.1" min="10"></label>
<label>Travel Y (mm)<input name="ty" type="number" step="0.1" min="10"></label>
<label>Steps per mm<input name="spm" type="number" step="0.001" min="1"></label>
<label>Origin at bottom-left (flip Y)<input name="flipy" type="checkbox"></label>
<small>Home is wherever the carriage sits when the motors switch on. Push it to the home corner by hand before the first move.</small>
</div>

<h2>Pen lift</h2><div class="card">
<label>Servo<select name="servo"><option value="0">Standard</option><option value="1">Brushless (narrow-band)</option></select></label>
<label>Pen-up height (%)<input name="penup" type="number" min="0" max="100"></label>
<label>Pen-down height (%)<input name="pendown" type="number" min="0" max="100"></label>
<label>Raise speed (%)<input name="rateup" type="number" min="1" max="100"></label>
<label>Lower speed (%)<input name="ratedown" type="number" min="1" max="100"></label>
<label>Settle time (ms)<input name="settle" type="number" min="0" max="2000"></label>
<label>G-code Z for pen up (mm)<input name="penz" type="number" step="0.1" min="0.5"></label>
<button type="button" class="alt" onclick="pen(1)">Test: pen up</button>
<button type="button" class="alt" onclick="pen(0)">Test: pen down</button><br>
<small>Save first: the test buttons use the saved heights.</small>
</div>

<h2>Speed</h2><div class="card">
<label>Pen-down speed (mm/s)<input name="vdown" type="number" min="1" max="220"></label>
<label>Pen-up speed (mm/s)<input name="vup" type="number" min="1" max="220"></label>
<label>Pen-down acceleration (mm/s²)<input name="adown" type="number" min="50" max="5000"></label>
<label>Pen-up acceleration (mm/s²)<input name="aup" type="number" min="50" max="5000"></label>
<label>Cornering (mm)<input name="corner" type="number" step="0.005" min="0.005" max="1"></label>
<small>G-code feed rates still apply; these are the limits.</small>
</div>

<h2>Wi-Fi</h2><div class="card">
<label>Network name<input name="ssid" maxlength="32"></label>
<label>Password<input name="pass" type="password" maxlength="64" placeholder="unchanged"></label>
<label>Name on the network<input name="host" maxlength="31" pattern="[A-Za-z0-9-]+"></label>
<small>Changing Wi-Fi restarts the bridge. In terraDial, set the machine host to this name.</small>
</div>
<button>Save</button><button type="button" class="stop" onclick="cmd('%18')">Stop plotter</button>
<button type="button" class="alt" onclick="cmd('$MD')">Motors off</button>
<span id="msg"></span>
</form>

<h2>Firmware update</h2><div class="card">
<input type="file" id="fwfile" accept=".bin" style="width:100%"><button type="button" class="alt" onclick="upd()">Upload firmware</button> <span id="um"></span>
</div>
<script>
const M={"axidraw-v3":["AxiDraw V3 / SE/A4",300,218],"axidraw-a3":["AxiDraw V3/A3 / SE/A3",430,297],
"axidraw-xlx":["AxiDraw V3 XLX",595,218],"axidraw-mini":["AxiDraw MiniKit",160,101.6],
"axidraw-a1":["AxiDraw SE/A1",864,594],"axidraw-a2":["AxiDraw SE/A2",594,432],"custom":["NextDraw / other (enter travel)",0,0]};
const f=document.getElementById('f'),ms=document.getElementById('model');
for(const k in M){const o=document.createElement('option');o.value=k;o.textContent=M[k][0];ms.appendChild(o)}
ms.onchange=()=>{const m=M[ms.value];if(m[1]){f.tx.value=m[1];f.ty.value=m[2]}};
fetch('/api/config').then(r=>r.json()).then(c=>{for(const k in c){const e=f[k];if(!e)continue;if(e.type=='checkbox')e.checked=!!c[k];else e.value=c[k]}});
function st(){fetch('/api/status').then(r=>r.json()).then(s=>{const e=document.getElementById('st');
e.textContent=s.plotter?('connected, '+s.state):'not found on USB';e.className=s.plotter?'ok':'bad';
document.getElementById('fw').textContent=(s.ebb||'')+(s.usb?' ('+s.usb+')':'');
document.getElementById('net').textContent=s.ip+' · terraLink '+s.version+(s.ap?' · setup hotspot':'')}).catch(()=>{})}
st();setInterval(st,2000);
f.onsubmit=e=>{e.preventDefault();const d=new URLSearchParams(new FormData(f));d.set('flipy',f.flipy.checked?1:0);
fetch('/api/config',{method:'POST',body:d}).then(r=>r.text()).then(t=>document.getElementById('msg').textContent=t)};
function pen(u){fetch('/api/pen?up='+u,{method:'POST'})}
function cmd(c){fetch('/command?plain='+c)}
function upd(){const x=document.getElementById('fwfile').files[0];if(!x)return;const d=new FormData();d.append('firmware',x);
document.getElementById('um').textContent='uploading…';fetch('/update',{method:'POST',body:d}).then(r=>r.text()).then(t=>document.getElementById('um').textContent=t)}
</script></main></body></html>)HTML";
