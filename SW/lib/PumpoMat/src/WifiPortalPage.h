#pragma once
// Self-contained UTF-8 page for both the desktop and future SoftAP transports.
namespace pumpomat {
static const char wifiPortalPage[]=R"PORTAL(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wi-Fi setup · Sprinkl</title>
<style>
*{box-sizing:border-box}body{margin:0;background:linear-gradient(150deg,#daf3ea,#f1f6f5 48%) fixed;color:#12383b;font:16px/1.45 system-ui,sans-serif}
main{width:min(100%,470px);margin:auto;padding:clamp(12px,4vw,24px)}
header,.row,button.net,.brand,.tools{display:flex;align-items:center;justify-content:space-between;gap:10px}
header{margin:10px 2px 22px}.brand{font-size:24px;letter-spacing:-1px;font-weight:800;gap:5px}
#clock{font-size:13px;font-variant-numeric:tabular-nums;border-radius:18px;background:#ffffffa0;padding:6px 11px}
section{background:white;border:1px solid #dce8e4;border-radius:22px;padding:clamp(15px,5vw,26px);box-shadow:0 16px 42px #15403e0b}
h1,h2,p{margin:0}h1{font-size:27px;letter-spacing:-1px;line-height:1.2;margin-bottom:8px}h2{font-size:15px}
p,small,footer{color:#516b6c;font-size:14px}footer{text-align:center;padding:16px 0;font-size:12px}
button,input{font:inherit;border:0;background:none;color:inherit;min-height:44px}button{font-size:14px;color:#006d60;font-weight:650;cursor:pointer;padding:0 4px}
button:disabled{opacity:.5;cursor:default}button:hover{color:#004339}button:focus-visible,input:focus-visible{outline:3px solid #14aa95;outline-offset:2px}
.tools{margin-top:14px}#networks{border:1px solid #dae5e3;border-radius:14px;overflow:hidden}
button.net{width:100%;text-align:left;justify-content:start;padding:11px 12px;color:#153d40;font-size:16px}
.net+.net{border-top:1px solid #e1ece9}.net[aria-pressed=true]{background:#e5f7ef;color:#006451}
.net span{min-width:0;flex:1;overflow-wrap:anywhere;white-space:pre-wrap}.net small{display:block;font-size:12px;font-weight:450}
.net:after{content:'';width:14px;height:14px;border:2px solid #b5c9c7;border-radius:50%}
.net[aria-pressed=true]:after{background:#007767;border-color:#007767;box-shadow:inset 0 0 0 3px white}
.bars{display:flex;gap:2px;align-items:end;width:22px;justify-content:center}.bars i{background:#dae5e3;width:4px;border-radius:2px}
label{font-weight:650;display:block;font-size:14px;margin:16px 0 6px}
.field,input{border:1px solid #acc5c2;border-radius:11px;width:100%}input{padding:10px;min-width:0}
.field{display:flex;align-items:center;padding-right:10px}.field input{border:0}.field input::-ms-reveal{display:none}
.field:focus-within{outline:3px solid #14aa95;outline-offset:2px}.field input:focus-visible{outline:none}
button.net:focus-visible{outline-offset:-3px}
.primary{background:#006e60;color:white;border-radius:12px;width:100%;margin-top:16px;font-size:16px;min-height:48px}
.primary:hover{background:#00574c;color:white}#cancel{display:block;margin:6px auto -9px;color:#526e6e}
#error{color:#932f17;background:#fff1e9;padding:10px;border-radius:10px;margin-top:12px}
#progress,#done{padding:22px 0;overflow-wrap:anywhere;text-align:center}
#progress:before{content:'';display:block;margin:0 auto 18px;width:24px;height:24px;border-radius:50%;border:4px solid #d3ebe5;border-top-color:#007767;animation:spin 1s linear infinite}
@keyframes spin{to{transform:rotate(360deg)}}@media(prefers-reduced-motion:reduce){#progress:before{animation:none}}
#done h1{color:#007163}#note{margin-top:8px}#networkName{overflow-wrap:anywhere}
[hidden]{display:none!important}
</style></head><body>
<main>
<header><div class="brand"><svg width="26" height="30" viewBox="0 0 26 30" aria-hidden="true"><path fill="#007866" d="M13 0C10 6 2 12 2 18a11 11 0 0 0 22 0C24 12 16 6 13 0"/><path fill="none" d="M7 18q0 5 5 6" stroke="#aaf2d4" stroke-linecap="round" stroke-width="3"/></svg>Sprinkl</div><span id="clock">Wi-Fi setup</span></header>
<section>
<form id="setup" autocomplete="off">
<h1>Connect to Wi-Fi</h1>
<p id="note">Choose a network for your controller.</p>
<div class="tools"><h2>Available networks</h2><button type="button" id="scan">Rescan</button></div>
<div id="networks"></div>
<div id="manual" hidden><label for="ssid">Network name</label><input id="ssid" autocapitalize="none" spellcheck="false" placeholder="Exact SSID"></div>
<div id="secret" hidden><label for="password">Network password</label><div class="field"><input id="password" type="password" autocomplete="new-password" spellcheck="false" autocapitalize="none"><button id="show" type="button">Show</button></div></div>
<p id="error" role="alert" hidden></p>
<button id="connect" class="primary" disabled>Connect</button>
</form>
<div id="progress" role="status" hidden><h1 id="stage"></h1><p id="networkName"></p></div>
<div id="done" role="status" hidden><h1 id="result"></h1><p id="detail"></p></div>
<button id="cancel" type="button">Cancel setup</button>
</section><footer>PumpoMat &nbsp; / &nbsp; Local Wi-Fi setup</footer>
</main>
<script>
'use strict';
const el=id=>document.getElementById(id);
const key=location.hash.slice(1);
history.replaceState(null,'',location.pathname);
let selected=null, ended=false, posting=false, testing=false, lastError='', version=0, misses=0;
const problems={password:'Incorrect password. Check it and try again.',missing:'Network not found. Check the name or rescan.',dhcp:'The router did not assign an IP address. Check DHCP and try again.',timeout:'Connection timed out. Check the router and try again.',storage:'Settings could not be saved. Try again.'};
function finish(title,detail){
  ended=true; el('password').value=''; el('setup').hidden=el('progress').hidden=el('cancel').hidden=true;
  el('clock').hidden=true; el('result').textContent=title; el('detail').textContent=detail; el('done').hidden=false;
}
function closed(){if(!ended)finish('Setup closed','Open mobile setup again from the controller to start a new session.')}
async function api(path,data){
  const headers={'X-Setup-Key':key};
  if(data)headers['Content-Type']='application/json';
  const r=await fetch('/'+path,{method:data?'POST':'GET',headers,cache:'no-store',body:data?JSON.stringify(data):undefined});
  if(r.status===403||r.status===410)closed();
  if(!r.ok)throw Error(r.status);
  return r.json();
}
function error(message){el('error').textContent=message;el('error').hidden=!message}
function mask(){el('password').type='password';el('show').textContent='Show'}
function choose(net){
  selected=net;
  for(const button of el('networks').children)button.setAttribute('aria-pressed',button.item===net);
  el('manual').hidden=!net.manual;el('secret').hidden=!net.locked;
  el('password').value='';mask();el('connect').disabled=false;error('');
  el('password').placeholder=net.manual?'Leave blank for an open network':'Enter password';
}
async function scan(){
  el('scan').disabled=true; el('scan').textContent='Scanning…';
  try{
    let list=await api('scan');
    while(list.scanning&&!ended&&!testing){
      await new Promise(resolve=>setTimeout(resolve,450));
      list=await api('scan');
    }
    if(ended||testing||!Array.isArray(list))return;
    const old=selected;
    el('networks').replaceChildren();
    el('connect').disabled=true;selected=null;el('manual').hidden=el('secret').hidden=true;
    el('password').value='';mask();error('');
    for(const n of [...list,{manual:true,ssid:'Other network',locked:true}]){
      const b=document.createElement('button');b.type='button';b.className='net';b.item=n;b.setAttribute('aria-pressed','false');
      const bars=document.createElement('div');bars.className='bars';bars.setAttribute('aria-hidden','true');
      if(n.manual)bars.textContent='+';
      else for(let i=0;i<3;i++){
        const bar=document.createElement('i');bar.style.height=(6+i*5)+'px';
        if(n.signal>=[-95,-75,-55][i])bar.style.background='#087d70';
        bars.append(bar);
      }
      const name=document.createElement('span');name.textContent=n.ssid;
      const sub=document.createElement('small');sub.textContent=n.manual?'Enter a hidden network name':(n.locked?'WPA2':'Open')+' · '+n.signal+' dBm';
      name.append(sub);b.append(bars,name);b.onclick=()=>choose(n);el('networks').append(b);
      if(old&&old.ssid===n.ssid&&!!old.manual===!!n.manual)choose(n);
    }
  }catch{closed()}finally{el('scan').disabled=false;el('scan').textContent='Rescan'}
}
function progress(state,ssid){
  testing=true;el('setup').hidden=true;el('progress').hidden=false;
  el('stage').textContent=state==='dhcp'?'Getting an IP address…':'Joining network…';
  el('networkName').textContent=ssid;
}
async function poll(){
  if(ended)return;
  const current=version;
  try{
    if(posting)return;
    const s=await api('status');
    misses=0;
    if(ended||posting||current!==version)return;
    el('clock').textContent=Math.floor(s.seconds/60)+':'+String(s.seconds%60).padStart(2,'0')+' left';
    if(s.simulated)el('note').textContent='Simulator only. Use a fictional network password.';
    if(s.state==='connected')return finish('Connected',s.ssid+' · '+s.address+' — '+(s.simulated?'Virtual router connected.':'You can close this page.'));
    if(s.state!=='ready')return progress(s.state,s.ssid);
    testing=false;el('setup').hidden=false;el('progress').hidden=true;
    if(s.error&&lastError!==s.error)error(problems[s.error]||'Unable to connect. Try again.');
    lastError=s.error;
  }catch{
    // The ESP32 hotspot can change channel while joining a router.
    if(testing&&!ended){
      if(++misses>=12)finish('Check the controller','Check Wi-Fi Status on the controller for the result and IP address.');
    }else closed();
  }finally{if(!ended)setTimeout(poll,testing?350:1000)}
}
el('show').onclick=()=>{
  if(el('password').type==='text')mask();
  else{el('password').type='text';el('show').textContent='Hide'}
};
el('scan').onclick=scan;
el('setup').oninput=()=>error('');
el('setup').onsubmit=async e=>{
  e.preventDefault();if(!selected||posting||testing||ended)return;
  const ssid=selected.manual?el('ssid').value:selected.ssid;
  const password=selected.locked?el('password').value:'';
  const bytes=s=>new TextEncoder().encode(s).length;
  if(!ssid||bytes(ssid)>32)return error('Enter a network name of 1–32 bytes.');
  if((password||(!selected.manual&&selected.locked))&&(bytes(password)<8||bytes(password)>63))
    return error('Enter a password of 8–63 bytes.');
  posting=true;version++;lastError='';error('');progress('joining',ssid);el('password').value='';mask();
  try{await api('connect',{ssid,password})}
  catch(e){if(!ended&&e.message!=='409'&&!(e instanceof TypeError))closed()}
  finally{posting=false}
};
el('cancel').onclick=async()=>{
  if(ended)return;
  version++;posting=true;
  try{await api('cancel',{});finish('Setup cancelled','Your previous network settings are unchanged.')}
  catch{closed()}
};
if(key){poll();scan()}else closed();
window.addEventListener('pagehide',()=>{el('password').value='';mask()});
</script></body></html>)PORTAL";
}
