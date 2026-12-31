/* =====================================================================
   webpages.h  —  PROGMEM HTML for the setup splash and live dashboard
   ---------------------------------------------------------------------
   Two pages:
     SETUP_PAGE  — served in AP mode. Lists networks (/scan, /rescan),
                   takes a password, POSTs to /save; /joinfail says why
                   the last join failed. No external resources: setup
                   clients have no internet. Network names are untrusted
                   (anyone nearby picks one): textContent only.
     DASH_PAGE   — served in STA mode. Six views, chosen by the address
                   (#overview, #chimes, #timing, #sound, #records,
                   #device): one <section class="view" data-v="..."> each.

   DASH_PAGE in short:
     - Colours are CSS variables on :root, one set per data-look (light,
       dark, brass). Keep them 6-digit hex: the canvases read them.
     - `job(name, fn, interval)` runs a background request again and
       again; each one asks the device only for what the open view shows.
       poll() (/api/state) runs all the time: 5x a second where there is a
       live plot, else once a second.
     - put() / txt() write to an element only when its content changed.
     - Text shown by the "?" button is in <p class="hp">.
   Levels on the page are sound pressure: pascals internally, shown as
   dB SPL (20 µPa reference).
   ===================================================================== */
#ifndef WEBPAGES_H
#define WEBPAGES_H

#include <Arduino.h>

// ----------------------------------------------------------------------
//  SETUP / SPLASH PAGE  (AP mode)
// ----------------------------------------------------------------------
static const char SETUP_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Clockerator setup</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Ccircle cx='16' cy='16' r='15' fill='%232742ad'/%3E%3Cpath d='M16 8v8l5 4' stroke='%23fff' stroke-width='2.8' fill='none' stroke-linecap='round'/%3E%3C/svg%3E">
<style>
/* Same colours as the dashboard. No web fonts: a phone on the setup network
   has no internet, and waiting for a font would keep the page blank. */
:root{color-scheme:light;
  --bg:#f1f1ef; --panel:#ffffff; --sunk:#f6f6f4; --ink:#141829; --dim:#50566b; --line:#dcdcd8;
  --steel:#2742ad; --on:#ffffff; --wash:#e8ecfa; --hero:#1a2a70; --hero2:#26388c; --bad:#b8241b;
  --dial:#fdfdfb; --mark:#171b2c; --hand:#24399b; --bezel:#c9cde0}
@media(prefers-color-scheme:dark){:root{color-scheme:dark;
  --bg:#0e1120; --panel:#171b2f; --sunk:#10142a; --ink:#eef0f8; --dim:#a9afc8; --line:#2b3150;
  --steel:#9db1ff; --on:#0e1433; --wash:#222a50; --hero:#1b2867; --hero2:#293a86; --bad:#ff8a7e;
  --dial:#f1f2f4; --bezel:#56639f}}
*{box-sizing:border-box;min-width:0}
[hidden]{display:none!important}
html{-webkit-text-size-adjust:100%}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif}
h1,h2,p,ol{margin:0;padding:0}
button,input{font:inherit;color:inherit;touch-action:manipulation}
svg.i{width:20px;height:20px;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round;flex:none}
:focus-visible{outline:3px solid var(--steel);outline-offset:2px;border-radius:6px}
main{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.2fr);gap:20px;align-items:start;max-width:980px;margin:0 auto;padding:clamp(16px,6vh,56px) 24px 48px}
.hero{display:grid;gap:24px;justify-items:center;padding:32px;border-radius:18px;background:radial-gradient(circle at 0 0,var(--hero2),transparent 60%),var(--hero);color:#fff}
.hero div{width:100%}
h1{font-size:28px;line-height:1.15;font-weight:650;letter-spacing:-.01em;text-wrap:balance;overflow-wrap:anywhere}
.hero p{margin-top:10px;color:#ffffffde}.hero b{font-weight:600;color:#fff}
#dial{display:block;width:min(100%,250px);height:auto}
#dial text{font:700 33px Georgia,'Times New Roman',serif;fill:var(--mark);text-anchor:middle}
.off{opacity:.15}
.card{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:20px 22px}
.hd{display:flex;align-items:center;gap:14px;margin-bottom:10px}
h2{font-size:20px;line-height:1.2;font-weight:650;margin-right:auto}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:8px;min-height:44px;padding:0 16px;border-radius:9px;border:1px solid var(--line);background:var(--panel);font-weight:500;cursor:pointer;white-space:nowrap;transition:background .18s,color .18s,border-color .18s}
.btn:hover{background:var(--wash);color:var(--steel);border-color:var(--steel)}
.hd .btn{flex:none}
.btn:disabled{opacity:.55;pointer-events:none}
.go{width:100%;min-height:48px;margin-top:14px;background:var(--steel);border-color:var(--steel);color:var(--on)}.go:hover{background:var(--steel);color:var(--on);filter:brightness(1.1)}
.note{color:var(--dim);font-size:14px;margin-top:14px}
.st{display:flex;gap:10px;font-weight:500;color:var(--bad)}.st svg{margin-top:2px}
#fail{padding:12px 14px;margin-bottom:18px;border:1px solid currentColor;border-radius:10px}
#fail span span{display:block;font-weight:400;color:var(--ink);font-size:15px}
#err{margin-top:12px}#say{margin:4px 0 14px}

/* one network; the picked one holds the password box */
.net{border-top:1px solid var(--line)}
.net label{display:flex;align-items:center;gap:12px;min-height:52px;padding:4px 0;cursor:pointer}
.net input[type=radio]{width:20px;height:20px;margin:0;accent-color:var(--steel);flex:none}
.nm{font-weight:500;margin-right:auto;overflow-wrap:anywhere;padding:6px 0}
.sig{display:flex;align-items:center;gap:8px;color:var(--dim);font-size:14px;flex:none}
.sig svg.i{width:18px;height:18px}
.bars{width:20px;height:16px;fill:var(--steel)}.bars .no{fill:var(--line)}
.net.on{background:var(--wash);margin:0 -12px;padding:0 12px;border-radius:10px;border-color:transparent}
.net.on+.net{border-color:transparent}.on .bars .no{opacity:.6}
#box{padding:4px 0 16px}
#box label{display:block;min-height:0;padding:0;font-weight:500;font-size:15px;margin:8px 0 6px}
.in{display:flex;gap:8px}
.in input{flex:1;min-height:48px;border-radius:9px;border:1px solid var(--dim);background:var(--panel);padding:0 12px}
.in .btn{min-height:48px;width:48px;padding:0;flex:none}
.in .btn[aria-pressed=true]{background:var(--steel);border-color:var(--steel);color:var(--on)}
#more{width:100%;margin:10px 0 4px}

/* what to do next */
ol{list-style:none;counter-reset:n}
li{counter-increment:n;display:grid;grid-template-columns:34px minmax(0,1fr);gap:0 12px;padding:14px 0;border-top:1px solid var(--line)}
li:first-child{border:0;padding-top:4px}
li::before{content:counter(n);width:32px;height:32px;border-radius:50%;background:var(--wash);color:var(--steel);display:grid;place-items:center;font-weight:650;grid-row:1/3}
li b{font-weight:600;overflow-wrap:anywhere;padding-top:4px}li span{grid-column:2;color:var(--dim);font-size:15px}
li a{color:var(--steel);text-underline-offset:3px}

@media(max-width:760px){
  main{grid-template-columns:minmax(0,1fr);gap:14px;padding:14px 14px 40px}
  .hero{grid-template-columns:96px minmax(0,1fr);gap:16px;align-items:center;padding:16px}
  h1{font-size:23px}.hero p{font-size:15px;line-height:1.4;margin-top:6px}
  .card{padding:16px}.hd{gap:10px}h2{font-size:18px}.hd .btn{padding:0 12px}
}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
</style></head>
<body>
<svg width="0" height="0" style="position:absolute" aria-hidden="true"><defs>
<symbol id="again" viewBox="0 0 24 24"><path d="M20 11a8 8 0 10-2.3 6M20 5v6h-6"/></symbol>
<symbol id="lock" viewBox="0 0 24 24"><rect x="5" y="11" width="14" height="9" rx="2"/><path d="M8 11V8a4 4 0 018 0v3"/></symbol>
<symbol id="eye" viewBox="0 0 24 24"><path d="M2.5 12S6 5.5 12 5.5 21.5 12 21.5 12 18 18.5 12 18.5 2.5 12 2.5 12z"/><circle cx="12" cy="12" r="3"/></symbol>
<symbol id="alert" viewBox="0 0 24 24"><path d="M12 4L2.5 20h19zM12 10v4.5M12 17.2v.1"/></symbol>
</defs></svg>
<main>
  <header class="hero">
    <svg id="dial" viewBox="0 0 400 400" aria-hidden="true"></svg>
    <div><h1 id="h">Connect the Clockerator to your WiFi</h1>
    <p id="p">It gets the time from the internet. Afterwards, open <b>clockerator.local</b> on any device on the same WiFi.</p></div>
  </header>
  <section class="card" id="pick">
    <p class="st" id="fail" hidden><svg class="i" aria-hidden="true"><use href="#alert"/></svg><span></span></p>
    <div class="hd"><h2 id="lb">Choose a network</h2><button class="btn" id="scan" type="button"><svg class="i" aria-hidden="true"><use href="#again"/></svg><span>Scan again</span></button></div>
    <form id="f" novalidate>
      <p class="note" id="say" role="status">Looking for networks&hellip;</p>
      <div id="nets" role="radiogroup" aria-labelledby="lb"></div>
      <div id="park" hidden><div id="box">
        <div id="nameBox"><label for="name">Network name</label><div class="in"><input id="name" type="text" maxlength="32" autocomplete="off" autocapitalize="none" autocorrect="off" spellcheck="false"></div></div>
        <div id="passBox"><label for="pass" id="passL">Password</label><div class="in"><input id="pass" type="password" maxlength="64" autocomplete="off" autocapitalize="none" autocorrect="off" spellcheck="false">
          <button class="btn" id="show" type="button" aria-pressed="false" aria-label="Show the password" title="Show the password"><svg class="i" aria-hidden="true"><use href="#eye"/></svg></button></div></div>
        <p class="st" id="err" role="alert" hidden><svg class="i" aria-hidden="true"><use href="#alert"/></svg><span></span></p>
        <button class="btn go" id="go">Connect</button>
      </div></div>
    </form>
    <p class="note">Not in the list? The Clockerator can only use 2.4 GHz networks. If yours is one, move closer to the router and scan again.</p>
  </section>
  <section class="card" id="done" hidden>
    <div class="hd"><h2 tabindex="-1" id="dh">What to do now</h2></div>
    <ol>
      <li><b id="d1"></b><span>The setup network is gone now. Many phones switch back by themselves.</span></li>
      <li><b>Open <a href="http://clockerator.local">clockerator.local</a></b><span>Give it half a minute first. If the address doesn&rsquo;t open, look for the Clockerator in your router&rsquo;s list of devices and use its IP address.</span></li>
      <li><b>No dashboard?</b><span>If Clockerator-Setup is back in your WiFi list, it couldn&rsquo;t join. Connect to it again and this page tells you why.</span></li>
    </ol>
  </section>
</main>
<script>
{
const $=id=>document.getElementById(id), OTHER={other:1}, FEW=8;
let list=[], pick=null, all=false, tap=false;

// Network names come from the radio, so anyone nearby can choose one. They are
// only ever written as text, never as HTML.
function row(n){
  const d=document.createElement('div');d.className='net';
  const g=n.rssi>-60?3:n.rssi>-72?2:1;
  d.innerHTML='<label><input type="radio" name="n"><span class="nm"></span>'+(n.other?'':
    '<span class="sig">'+(n.lock?'<svg class="i" role="img" aria-label="needs a password"><use href="#lock"/></svg>':'')+
    '<svg class="bars" viewBox="0 0 20 16" role="img" aria-label="'+['','weak','fair','good'][g]+' signal">'+
    [1,2,3].map(i=>'<rect x="'+(i*7-7)+'" y="'+(16-i*5)+'" width="5" height="'+i*5+'" rx="1"'+(i>g?' class="no"':'')+'/>').join('')+'</svg></span>')+'</label>';
  d.querySelector('.nm').textContent=n.other?'Hidden network\u2026':n.ssid;
  d.querySelector('input').onchange=()=>choose(n,d);
  d.n=n;
  return d;
}
function place(d){
  const o=$('nets').querySelector('.on');if(o)o.classList.remove('on');
  d.classList.add('on');d.append($('box'));
  $('nameBox').hidden=!pick.other;$('passL').textContent=pick.other?'Password (leave empty if it has none)':'Password';$('passBox').hidden=!pick.other&&!pick.lock;
}
function choose(n,d){
  pick=n;$('pass').value='';oops('');place(d);
  // Straight to typing after a tap; the arrow keys keep moving through the list.
  if(tap&&(n.other||n.lock))$(n.other?'name':'pass').focus();
}
function draw(){
  const typing=$('box').contains(document.activeElement)&&document.activeElement;
  $('park').append($('box'));
  // A house with several access points shows once, with its best signal.
  const seen=new Set(),l=list.filter(n=>n.ssid).sort((a,b)=>b.rssi-a.rssi).filter(n=>!seen.has(n.ssid)&&seen.add(n.ssid));
  if(pick&&!pick.other&&!seen.has(pick.ssid))pick=null;
  const cut=!all&&l.length>FEW+1&&!(pick&&l.findIndex(n=>n.ssid===pick.ssid)>=FEW);
  $('nets').replaceChildren(...(cut?l.slice(0,FEW):l).map(row));
  if(cut){
    const b=document.createElement('button');b.type='button';b.className='btn';b.id='more';
    b.textContent='Show '+(l.length-FEW)+' more';b.onclick=()=>{all=true;draw();$('nets').children[FEW].querySelector('input').focus();};
    $('nets').append(b);
  }
  $('nets').append(row(OTHER));
  // A new scan keeps the choice, what was typed and the place in the text.
  const d=pick&&[...$('nets').children].find(e=>e.n&&(e.n===pick||!pick.other&&e.n.ssid===pick.ssid));
  if(d){pick=d.n;d.querySelector('input').checked=true;place(d);if(typing)typing.focus();}
  say(l.length?'':'No networks found. Move the Clockerator closer to your router, then scan again.');
}
function say(t){$('say').textContent=t;$('say').hidden=!t;}
function oops(t){$('err').hidden=!t;$('err').lastElementChild.textContent=t;}
const wait=ms=>new Promise(r=>setTimeout(r,ms));

async function load(tries){
  for(;;){
    try{list=await (await fetch('/scan')).json();draw();return;}
    catch(e){if(--tries<1)break;await wait(1500);}      // a scan can drop the phone for a moment
  }
  say('No answer from the Clockerator. Check that you are still on its Clockerator-Setup network, then scan again.');
}
$('scan').onclick=async function(){
  const t=this.lastElementChild;this.disabled=true;t.textContent='Scanning\u2026';
  fetch('/rescan').catch(()=>{});
  await wait(3000);await load(4);
  this.disabled=false;t.textContent='Scan again';
};
$('nets').onpointerdown=()=>{tap=true;};
addEventListener('keydown',()=>{tap=false;});
$('show').onclick=function(){
  const on=$('pass').type==='password';$('pass').type=on?'text':'password';
  this.setAttribute('aria-pressed',on);
};
$('pass').oninput=$('name').oninput=()=>oops('');

$('f').onsubmit=async e=>{
  e.preventDefault();if(!pick)return;
  const ssid=pick.other?$('name').value:pick.ssid, pass=pick.other||pick.lock?$('pass').value:'';
  const bad=(t,id)=>{oops(t);if(id)$(id).focus();};
  if(!ssid)return bad('Type the network\u2019s name.','name');
  if(!pass&&pick.lock)return bad('Type the password for this network.','pass');
  if(pass&&pass.length<8)return bad('WiFi passwords have at least 8 characters.','pass');
  const b=$('go');b.disabled=true;b.textContent='Saving\u2026';oops('');
  try{
    const j=await (await fetch('/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
      body:'ssid='+encodeURIComponent(ssid)+'&pass='+encodeURIComponent(pass)})).json();
    if(j.ok)return done(ssid);
    bad('The Clockerator could not save this. Try again.');
  }catch(x){bad('No answer. Check that you are still on the Clockerator-Setup network. If it is gone, the Clockerator is already connecting.');}
  b.disabled=false;b.textContent='Connect';
};
function done(ssid){
  $('pick').hidden=true;$('done').hidden=false;
  $('h').textContent='Connecting to '+ssid;
  $('p').textContent='The Clockerator has saved this network and is restarting.';
  $('d1').textContent='Put this device back on '+ssid;
  hands(new Date());scrollTo(0,0);$('dh').focus({preventScroll:true});
}

// Why the last try to join failed, if that is why this page is showing.
fetch('/joinfail').then(r=>r.json()).then(j=>{
  if(!j.ssid)return;
  const s=$('fail').lastElementChild,x=document.createElement('span');
  s.textContent='Couldn\u2019t join '+j.ssid;
  x.textContent=j.why==='pass'?'The password didn\u2019t work. Choose the network and type it again.':
    j.why==='gone'?'The network wasn\u2019t found. Is the router on? The Clockerator tries again by itself once you leave this page and its network.':
    'Check the password and that the router is on. The Clockerator tries again by itself once you leave this page and its network.';
  s.append(x);$('fail').hidden=false;
}).catch(()=>{});

// ---- the dial: faint hands until the clock is on its way to knowing the time ----
{
  let s='<circle cx="200" cy="200" r="197" fill="var(--bezel)"/><circle cx="200" cy="200" r="187" fill="var(--dial)"/><g stroke="var(--mark)">';
  for(let i=0;i<60;i++)s+='<path d="M200 17V'+(i%5?24:29)+'" stroke-width="'+(i%5?1.4:4)+'" transform="rotate('+i*6+' 200 200)"/>';
  s+='</g><g fill="none" stroke="var(--mark)"><circle cx="200" cy="200" r="164"/><circle cx="200" cy="200" r="118"/></g>';
  ['XII','I','II','III','IIII','V','VI','VII','VIII','IX','X','XI'].forEach((n,i)=>s+='<text x="200" y="72" transform="rotate('+i*30+' 200 200)">'+n+'</text>');
  $('dial').innerHTML=s+'<g id="hands" class="off" fill="var(--hand)"><path id="hH" d="M196 206l1.5-62c-13-8-10-24 2.5-40 12.5 16 15.5 32 2.5 40l1.5 62z"/>'+
    '<path id="hM" stroke="var(--hand)" d="M197 212l1-92c-6-5-6-13 2-24 8 11 8 19 2 24l1 92zM199 100l1-62 1 62z"/></g><circle cx="200" cy="200" r="7.5" fill="var(--bezel)" stroke="var(--mark)"/>';
}
function hands(d){
  const m=d?d.getMinutes():10,h=d?d.getHours()%12+m/60:10+m/60;
  $('hM').setAttribute('transform','rotate('+m*6+' 200 200)');$('hH').setAttribute('transform','rotate('+h*30+' 200 200)');
  $('hands').classList.toggle('off',!d);
}
hands();load(3);
}
</script>
</body></html>
)HTML";

// ----------------------------------------------------------------------
//  LIVE DASHBOARD  (STA mode)
// ----------------------------------------------------------------------
static const char DASH_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Clockerator</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Ccircle cx='16' cy='16' r='15' fill='%232742ad'/%3E%3Cpath d='M16 8v8l5 4' stroke='%23fff' stroke-width='2.8' fill='none' stroke-linecap='round'/%3E%3C/svg%3E">
<script>
// Colour set, applied before anything is drawn. Kept per browser; without a
// choice it follows the system's light/dark setting.
const LOOKQ=matchMedia('(prefers-color-scheme:dark)');
function setLook(){
  let v='';try{v=localStorage.getItem('look')||'';}catch(e){}
  document.documentElement.dataset.look=v||(LOOKQ.matches?'dark':'light');
  if(window.lookChanged)lookChanged();
  return v;
}
setLook();
if(LOOKQ.addEventListener)LOOKQ.addEventListener('change',setLook);
</script>
<link rel="preconnect" href="https://fonts.googleapis.com">
<!-- Web fonts load without holding up the page (media=print, then all): with
     WiFi up but the internet down, a plain stylesheet link stops the page from
     drawing until the font request times out. The fallbacks show until then. -->
<link href="https://fonts.googleapis.com/css2?family=Fira+Sans:wght@400;500;600&family=Fira+Sans+Condensed:wght@500;600&display=swap" rel="stylesheet" media="print" onload="this.media='all'">
<style>
/* Enamel and blued steel: the white dial and heat-blued hands of a longcase
   clock. Red is kept for trouble. Colours are 6-digit hex: the canvases read
   them from here and mix them. */
:root{color-scheme:light;
  --bg:#f1f1ef; --panel:#ffffff; --sunk:#f6f6f4; --ink:#141829; --dim:#50566b; --line:#dcdcd8;
  --steel:#2742ad; --on:#ffffff; --wash:#e8ecfa; --hero:#1a2a70; --hero2:#26388c;
  --bad:#b8241b; --badfill:#a8231b; --warn:#8a5200;
  --dial:#fdfdfb; --mark:#171b2c; --hand:#24399b; --bezel:#c9cde0;
  --num:'Fira Sans Condensed','Arial Narrow',system-ui,sans-serif;
  --txt:'Fira Sans',system-ui,-apple-system,'Segoe UI',Roboto,sans-serif}
:root[data-look=dark]{color-scheme:dark;
  --bg:#0e1120; --panel:#171b2f; --sunk:#10142a; --ink:#eef0f8; --dim:#a9afc8; --line:#2b3150;
  --steel:#9db1ff; --on:#0e1433; --wash:#222a50; --hero:#1b2867; --hero2:#293a86;
  --bad:#ff8a7e; --badfill:#8e211b; --warn:#f2b766; --dial:#f1f2f4; --bezel:#56639f}
:root[data-look=brass]{color-scheme:dark;
  --bg:#191310; --panel:#241c16; --sunk:#1c1511; --ink:#f4ebdd; --dim:#c0ae9a; --line:#433528;
  --steel:#dcb84a; --on:#2a2008; --wash:#3a2e1c; --hero:#43290f; --hero2:#573817;
  --bad:#f0907c; --badfill:#7f2a1a; --warn:#eab35a; --dial:#f6efdf; --mark:#2a2014; --hand:#1f2c63; --bezel:#c9a227}
*{box-sizing:border-box;min-width:0}
[hidden]{display:none!important}
html{-webkit-text-size-adjust:100%;scrollbar-gutter:stable}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 var(--txt);-webkit-font-smoothing:antialiased}
h1,h2,h3,p,dl,dd{margin:0;padding:0}
svg.i{width:20px;height:20px;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round;flex:none}
button,select,input{font:inherit;color:inherit}
button,select,label,summary,a{touch-action:manipulation}
:focus-visible{outline:3px solid var(--steel);outline-offset:2px;border-radius:6px}
canvas{display:block;width:100%}

/* shell: rail on wide screens, icon rail on tablets, bottom bar on phones */
.app{display:grid;grid-template-columns:216px minmax(0,1fr)}
.rail{position:sticky;top:0;height:100vh;padding:22px 12px 18px;display:flex;flex-direction:column;gap:4px;background:var(--panel);border-right:1px solid var(--line)}
.logo{display:flex;align-items:center;gap:10px;padding:0 12px 20px;font:600 21px/1 var(--num)}
.logo svg{width:28px;height:28px}
.rail a{display:flex;align-items:center;gap:12px;min-height:46px;padding:0 12px;border-radius:9px;color:var(--dim);text-decoration:none;font-weight:500;transition:background .18s,color .18s}
.rail a:hover{background:var(--sunk);color:var(--ink)}
.rail a[aria-current]{background:var(--wash);color:var(--steel)}
.rail .last{margin-top:14px;position:relative}.rail .last::before{content:"";position:absolute;top:-9px;left:8px;right:8px;border-top:1px solid var(--line)}
.main{padding:0 28px 60px;max-width:1240px;width:100%}
.bar{display:flex;align-items:center;gap:14px;min-height:76px}
.bar h1{font:600 28px/1.1 var(--num);margin-right:auto}
.now{color:var(--dim);font-variant-numeric:tabular-nums}
.chip{display:inline-flex;align-items:center;gap:7px;min-height:32px;padding:0 12px 0 9px;border-radius:16px;background:var(--panel);border:1px solid var(--line);font-size:14px;font-weight:500;color:var(--steel);white-space:nowrap}
.chip svg.i{width:17px;height:17px}.chip.bad{color:var(--bad);border-color:currentColor}
.dot{width:10px;height:10px;border-radius:50%;background:currentColor;margin:0 3px;animation:pulse 1.1s infinite}
@keyframes pulse{50%{opacity:.3}}
.ib{display:inline-grid;place-items:center;width:44px;height:44px;padding:0;border-radius:9px;border:1px solid var(--line);background:var(--panel);cursor:pointer;color:var(--ink);transition:background .18s,color .18s;text-decoration:none;flex:none}
.ib:hover{background:var(--wash);color:var(--steel)}.ib[aria-pressed=true]{background:var(--steel);color:var(--on);border-color:var(--steel)}
.ib.del:hover{color:var(--bad)}.ib:disabled{opacity:.45;cursor:default}
#gear{display:none}

/* blocks */
.view{display:grid;gap:20px}
.two{display:grid;grid-template-columns:minmax(0,1.45fr) minmax(0,1fr);gap:20px;align-items:start}
.two.eq{align-items:stretch}.col{display:grid;gap:20px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:20px 22px}
.hd{display:flex;align-items:center;flex-wrap:wrap;gap:6px 14px;margin-bottom:14px}
.hd h2{font:600 20px/1.2 var(--num);margin-right:auto}
.hd span,.note{color:var(--dim);font-size:14px}
.note:empty{display:none}
.hp{display:none;font-size:15px;line-height:1.5;background:var(--wash);border-radius:9px;padding:10px 14px;margin:0 0 14px}
.help .hp{display:block}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:8px;min-height:44px;padding:0 16px;border-radius:9px;border:1px solid var(--line);background:var(--panel);font-weight:500;cursor:pointer;text-decoration:none;color:var(--ink);white-space:nowrap;transition:background .18s,color .18s,border-color .18s}
.btn:hover{background:var(--wash);color:var(--steel);border-color:var(--steel)}.btn:active{transform:translateY(1px)}
.btn:disabled,.btn.off{opacity:.5;pointer-events:none}
.btn.go{background:var(--steel);border-color:var(--steel);color:var(--on)}.btn.go:hover{filter:brightness(1.1)}
.btn.no{color:var(--bad)}.btn.no:hover{border-color:var(--bad);background:none}
.acts{display:flex;flex-wrap:wrap;gap:10px 14px;margin-top:16px;align-items:center}
.link{display:inline-block;padding:10px 0;margin:-10px 0;color:var(--steel);font-weight:500;text-underline-offset:3px;font-size:15px;overflow-wrap:anywhere}
select{min-height:44px;border-radius:9px;border:1px solid var(--line);background:var(--sunk);padding:0 10px;cursor:pointer;max-width:100%}

/* overview: dial and verdict */
.hero{display:grid;grid-template-columns:clamp(230px,33vw,348px) minmax(0,1fr);gap:clamp(20px,4vw,56px);align-items:center;padding:clamp(20px,3vw,36px);border-radius:18px;background:radial-gradient(circle at 0 0,var(--hero2),transparent 60%),var(--hero);color:#fff}
.hero.stop{background:var(--badfill)}
.hero h2{font:600 clamp(34px,4.6vw,54px)/1.04 var(--num);text-wrap:balance}
.hero p{margin-top:12px;font-size:17px;max-width:46ch;color:#ffffffde}
.figs{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:16px;margin-top:26px;padding-top:18px;border-top:1px solid #ffffff40}
.figs div{display:flex;flex-direction:column;justify-content:space-between}
.figs dt{font-size:14px;color:#ffffffd0}.figs dd{font:600 27px/1.25 var(--num);font-variant-numeric:tabular-nums}
.figs small{font:500 15px var(--txt);color:#ffffffd0}.figs:empty{display:none}
#dial{display:block;width:100%;height:auto}
#dial text{font-family:Georgia,'Times New Roman',serif;font-weight:700;fill:var(--mark);text-anchor:middle}
.hands g{transition:transform .13s cubic-bezier(.3,1.9,.6,1)}
.hands.off{opacity:.15}

/* chimes in the last 24 hours */
.day{display:grid;grid-template-columns:repeat(24,minmax(0,1fr));gap:clamp(2px,.5vw,6px);height:120px;align-items:end}
.day button{appearance:none;-webkit-appearance:none;border:0;padding:0;background:none;height:100%;display:flex;flex-direction:column;justify-content:flex-end;cursor:pointer}
.day i{display:block;background:var(--steel);border-radius:3px 3px 0 0}
.day button:hover i{filter:brightness(1.3)}.day button.on i{outline:2px solid var(--ink)}
.day button:disabled{cursor:default}.day button:disabled i{height:3px;background:var(--line);filter:none}
.hrs{display:grid;grid-template-columns:repeat(24,minmax(0,1fr));gap:clamp(2px,.5vw,6px);min-height:27px;white-space:nowrap;border-top:1px solid var(--line);padding-top:6px;color:var(--dim);font-size:13px;font-variant-numeric:tabular-nums}

/* one chime */
.ev{display:grid;grid-template-columns:44px 88px minmax(0,1fr) auto;gap:14px;align-items:center;padding:9px 0;border-top:1px solid var(--line)}
.ev:first-child{border-top:0}
.ev b{font:600 20px/1.2 var(--num);font-variant-numeric:tabular-nums;display:block}
.ev small,.ev .m{color:var(--dim);font-size:14px;font-variant-numeric:tabular-nums}
.ev .m b{font:500 16px/1.4 var(--txt);color:var(--ink)}
.ev .a{display:flex;gap:8px}
.ev.on{background:var(--wash);margin-inline:-10px;padding-inline:10px;border-radius:9px}.ev.gone{opacity:.4}
.dayh{font-weight:600;font-size:15px;padding:18px 0 6px}.dayh:first-child{padding-top:0}
.live{color:var(--bad);display:grid;place-items:center;width:44px;height:44px}

/* health */
.health{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:20px}
.health a{display:flex;gap:14px;align-items:center;color:inherit;text-decoration:none}
.health a:hover{border-color:var(--steel)}
.health svg.i{width:26px;height:26px;color:var(--steel)}.health .bad svg.i,.health .bad b{color:var(--bad)}
.health b{display:block;font-weight:600}.health span span{color:var(--dim);font-size:14px;display:block;line-height:1.4}

/* readings and settings share one row pattern */
.row{display:flex;align-items:center;justify-content:space-between;gap:8px 18px;min-height:52px;padding:8px 0;border-top:1px solid var(--line)}
.hd+.row,.hp+.row,.row.top{border-top:0}
.row>span:first-child small{display:block;color:var(--dim);font-size:14px;line-height:1.4}
.row>b{font-weight:500;font-variant-numeric:tabular-nums;text-align:right}
.row .acts{margin:0;flex:none;gap:10px}
.row>select,.row>.btn{flex:none}.row>select{max-width:56%}
.big{display:grid;grid-template-columns:repeat(4,minmax(0,1fr))}
.big div{padding:4px 18px;border-left:1px solid var(--line)}.big div:first-child{padding-left:0;border:0}
.big dt{color:var(--dim);font-size:15px}.big dd{font:600 38px/1.15 var(--num);font-variant-numeric:tabular-nums}
.big dd small{font:500 15px var(--txt);color:var(--dim)}.big p{font-size:14px;color:var(--dim)}
.bal{display:flex;height:40px;border-radius:8px;overflow:hidden;font-size:14px;font-weight:500}
.bal span{display:grid;place-items:center;white-space:nowrap;overflow:hidden}.bal span:first-child{background:var(--steel);color:var(--on)}.bal span:last-child{background:var(--wash);color:var(--steel)}
.key{display:flex;flex-wrap:wrap;gap:4px 18px;color:var(--dim);font-size:14px;margin-top:10px}
.key i{display:inline-block;width:10px;height:10px;border-radius:50%;border:2px solid var(--steel);margin-right:7px}.key i.f{background:var(--steel)}
.plot{background:var(--sunk);border-radius:10px;overflow:hidden}
.sl{padding:12px 0;border-top:1px solid var(--line)}.sl label{display:flex;justify-content:space-between;font-weight:500}
.sl output{font:600 20px var(--num);font-variant-numeric:tabular-nums;color:var(--steel)}
.sl small{display:block;color:var(--dim);font-size:14px}
input[type=range]{width:100%;height:32px;margin:0;accent-color:var(--steel);cursor:pointer}
input[type=password]{min-height:44px;border-radius:9px;border:1px solid var(--line);background:var(--sunk);padding:0 12px;width:190px;max-width:100%}
.sw{appearance:none;-webkit-appearance:none;width:50px;height:30px;margin:7px 0;border-radius:15px;background:var(--dim);position:relative;cursor:pointer;transition:background .2s;flex:none}
.sw::after{content:"";position:absolute;top:3px;left:3px;width:24px;height:24px;border-radius:50%;background:var(--panel);transition:transform .2s}
.sw:checked{background:var(--steel)}.sw:checked::after{transform:translateX(20px)}
.save{display:flex;align-items:center;flex-wrap:wrap;gap:10px;margin:8px 0;padding:10px 14px;border-radius:10px;background:var(--wash);font-weight:500}.save span{margin-right:auto}
.st{display:flex;gap:10px;align-items:flex-start;font-weight:500;margin:12px 0 4px}.st svg.i{color:var(--steel);margin-top:2px}.st.bad,.st.bad svg.i{color:var(--bad)}.st.warn svg.i{color:var(--warn)}

/* sound meter */
.meter{position:relative;height:36px;border-radius:9px;background:var(--sunk);border:1px solid var(--line);margin:34px 0 6px}
.meter i{position:absolute;top:0;bottom:0;left:0;width:0;background:var(--steel);border-radius:8px 0 0 8px;transition:width .3s}
.meter u{position:absolute;top:-6px;bottom:-6px;width:2px;background:var(--ink);text-decoration:none}
.meter u span{position:absolute;bottom:100%;left:0;transform:translateX(-50%);white-space:nowrap;font-size:14px;font-weight:500}
.meter u.lo span{transform:none}.meter u.t{background:var(--bad)}.meter u.t span{color:var(--bad)}
.sc{display:grid;grid-template-columns:repeat(3,1fr);color:var(--dim);font-size:13px}.sc span:last-child{display:flex;justify-content:space-between}

/* records */
.scroll{overflow:auto;max-height:420px}table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
th,td{text-align:left;padding:9px 14px 9px 0;border-top:1px solid var(--line);white-space:nowrap}th{position:sticky;top:0;background:var(--panel);border:0;color:var(--dim);font-weight:500;font-size:14px}
details{border-top:1px solid var(--line)}summary{min-height:48px;display:flex;align-items:center;gap:10px;cursor:pointer;font-weight:500;list-style:none}
summary::-webkit-details-marker{display:none}
summary span{margin-left:auto;color:var(--dim);font-weight:400;font-size:14px}
summary::after{content:"";width:8px;height:8px;margin:0 6px 4px 4px;border:solid var(--dim);border-width:0 2px 2px 0;transform:rotate(45deg);transition:transform .18s}
summary.n::after{margin-left:auto}details[open]>summary::after{transform:rotate(225deg);margin-bottom:-4px}
details>.in{padding-left:20px}.in details,.in .row{min-height:48px}

/* player, toast, dialog */
.dock{position:sticky;bottom:16px;display:flex;align-items:center;gap:14px;margin-top:20px;padding:12px 14px;border-radius:14px;background:var(--ink);color:var(--bg);box-shadow:0 8px 28px #0005;z-index:5}
.dock>div{flex:1}.dt{display:flex;justify-content:space-between;gap:10px;white-space:nowrap;font-variant-numeric:tabular-nums}.dock b{font-weight:500;overflow:hidden;text-overflow:ellipsis}.dock p{font-size:14px}.dock p:empty{display:none}
.dock input{height:22px;accent-color:var(--bg)}
.dock .btn,.dock .ib{background:none;color:inherit;border-color:var(--dim)}.dock .ib:hover,.dock .btn:hover{background:var(--bg);color:var(--ink)}
.toast{position:fixed;left:50%;bottom:28px;transform:translateX(-50%);display:flex;gap:9px;align-items:center;background:var(--ink);color:var(--bg);padding:11px 18px;border-radius:10px;font-weight:500;opacity:0;pointer-events:none;transition:opacity .2s;z-index:20;width:max-content;max-width:calc(100vw - 32px)}
.toast.on{opacity:1}
dialog{border:0;border-radius:16px;padding:24px;max-width:min(440px,calc(100vw - 32px));background:var(--panel);color:var(--ink)}
dialog::backdrop{background:#0009}dialog h2{font:600 24px/1.2 var(--num);margin-bottom:8px}

@media(max-width:1060px){
  .app{grid-template-columns:86px minmax(0,1fr)}.rail{padding:16px 7px}.logo{justify-content:center;padding:0 0 12px}.logo span{display:none}
  .rail a{flex-direction:column;justify-content:center;gap:3px;min-height:60px;padding:0;font-size:13px}
  .main{padding:0 20px 48px}
  .two{grid-template-columns:minmax(0,1fr)}
  .big{grid-template-columns:repeat(2,minmax(0,1fr));gap:18px 0}.big div:nth-child(odd){padding-left:0;border:0}
}
@media(max-width:640px){
  .app{display:block}.main{padding:0 16px 104px}
  .rail{position:fixed;top:auto;bottom:0;left:0;right:0;height:auto;flex-direction:row;gap:0;padding:4px 6px calc(4px + env(safe-area-inset-bottom,0px));border:0;border-top:1px solid var(--line);z-index:10}
  .logo,.rail .last{display:none}.rail a{flex:1;min-height:54px}
  #gear{display:inline-grid}.now,.wide{display:none}.bar{min-height:66px;gap:8px}.bar h1{font-size:25px}
  .hero{grid-template-columns:minmax(0,1fr);justify-items:center;padding:20px 18px 22px;gap:16px}.hero .dial{width:min(68vw,250px)}.hero>div:last-child{width:100%}.hero h2{font-size:36px}
  .figs{gap:10px;margin-top:18px}.figs dd{font-size:23px}.figs small{font-size:13px}
  .card{padding:16px}.view,.col,.two{gap:14px}
  .health{grid-template-columns:minmax(0,1fr);gap:10px}
  .ev{grid-template-columns:44px minmax(0,1fr) auto;gap:4px 12px}.ev>.m{grid-column:2/-1;grid-row:2}.ev .a{grid-row:1;grid-column:3}
  .big dd{font-size:32px}.big div{padding:0 14px}
  .dock{bottom:76px;flex-wrap:wrap}.dock .btn{order:3;width:100%}.toast{bottom:84px}
}
@media(prefers-reduced-motion:reduce){*,*::before,*::after{transition:none!important;animation:none!important}}
</style></head>
<body>
<svg width="0" height="0" style="position:absolute" aria-hidden="true"><defs>
<symbol id="home" viewBox="0 0 24 24"><path d="M3 11l9-7 9 7M5.5 9.5V20h13V9.5M10 20v-6h4v6"/></symbol>
<symbol id="bell" viewBox="0 0 24 24"><path d="M6 9a6 6 0 0112 0c0 6 2.5 7.5 2.5 7.5h-17S6 15 6 9M10 20.5a2.2 2.2 0 004 0"/></symbol>
<symbol id="pend" viewBox="0 0 24 24"><path d="M5 3h14M12 3l4 12"/><circle cx="17" cy="18" r="3"/><path d="M7 20a14 14 0 003 1"/></symbol>
<symbol id="wave" viewBox="0 0 24 24"><path d="M3 12h2M8 7v10M12 3v18M16 8v8M19 12h2"/></symbol>
<symbol id="card" viewBox="0 0 24 24"><path d="M6 3h8l5 5v13H6zM10 3v4M14 3.5V8"/></symbol>
<symbol id="cog" viewBox="0 0 24 24"><path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2.2"/><circle cx="9" cy="17" r="2.2"/></symbol>
<symbol id="play" viewBox="0 0 24 24"><path d="M8 5l11 7-11 7z" fill="currentColor"/></symbol>
<symbol id="pause" viewBox="0 0 24 24"><path d="M8 5v14M16 5v14"/></symbol>
<symbol id="stop" viewBox="0 0 24 24"><path d="M7 7h10v10H7z" fill="currentColor"/></symbol>
<symbol id="x" viewBox="0 0 24 24"><path d="M6 6l12 12M18 6L6 18"/></symbol>
<symbol id="down" viewBox="0 0 24 24"><path d="M12 4v11M7 11l5 5 5-5M5 20h14"/></symbol>
<symbol id="bin" viewBox="0 0 24 24"><path d="M4 7h16M9 7V4h6v3M6.5 7l1 13h9l1-13"/></symbol>
<symbol id="ok" viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><path d="M8 12.5l2.8 2.7L16 9.5"/></symbol>
<symbol id="alert" viewBox="0 0 24 24"><path d="M12 4l9 16H3zM12 10v4M12 17v.1"/></symbol>
<symbol id="ask" viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><path d="M9.5 9.5a2.5 2.5 0 114 2c-1 .8-1.5 1.2-1.5 2.3M12 17v.1"/></symbol>
<symbol id="mic" viewBox="0 0 24 24"><rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5.5 11.5a6.5 6.5 0 0013 0M12 18v3"/></symbol>
<symbol id="net" viewBox="0 0 24 24"><path d="M3 9.5a13 13 0 0118 0M6.5 13a8 8 0 0111 0M10 16.5a3 3 0 014 0M12 20v.1"/></symbol>
</defs></svg>

<div class="app">
<nav class="rail" aria-label="Main">
  <div class="logo"><svg viewBox="0 0 32 32" aria-hidden="true"><circle cx="16" cy="16" r="14" fill="var(--steel)"/><path d="M16 8v8l5 4" stroke="var(--on)" stroke-width="2.8" fill="none" stroke-linecap="round"/></svg><span>Clockerator</span></div>
  <a href="#overview"><svg class="i"><use href="#home"/></svg>Overview</a>
  <a href="#chimes"><svg class="i"><use href="#bell"/></svg>Chimes</a>
  <a href="#timing"><svg class="i"><use href="#pend"/></svg>Timing</a>
  <a href="#sound"><svg class="i"><use href="#wave"/></svg>Sound</a>
  <a href="#records"><svg class="i"><use href="#card"/></svg>Records</a>
  <a href="#device" class="last"><svg class="i"><use href="#cog"/></svg>Device</a>
</nav>
<div class="main">
  <header class="bar"><h1 id="title">Overview</h1><span class="now" id="now"></span><span class="chip" id="chip" role="status">Connecting&hellip;</span>
    <button class="ib" id="help" aria-pressed="false" aria-label="Explain this page" title="Explain this page"><svg class="i"><use href="#ask"/></svg></button>
    <a class="ib" id="gear" href="#device" aria-label="Device settings" title="Device settings"><svg class="i"><use href="#cog"/></svg></a></header>
  <main>

  <section class="view" data-v="overview">
    <div class="hero" id="hero"><div class="dial"><svg id="dial" viewBox="0 0 400 400" role="img" aria-label="Clock dial showing the device time"></svg></div>
      <div><h2 id="heroH">Clockerator</h2><p id="heroP">Connecting to the device&hellip;</p><dl class="figs" id="figs"></dl></div></div>
    <div class="card"><div class="hd"><h2>Chimes in the last 24 hours</h2><span id="daySum"></span></div>
      <p class="hp">Each bar is one hour, from 5 minutes before it, so a clock that runs a little fast still counts for the right hour. Its height is the number of strikes heard. Select a bar to listen to the recording. An empty hour means nothing was heard, or the device was off.</p>
      <div class="day" id="day"></div><div class="hrs" id="hrs" aria-hidden="true"></div></div>
    <div class="two eq">
      <div class="card"><div class="hd"><h2>Listening now</h2><span id="lvNow"></span><button class="ib" id="hold" aria-pressed="false" aria-label="Pause the live plot" title="Pause"><svg class="i"><use href="#pause"/></svg></button></div>
        <p class="hp">How far the sound rises above the room&rsquo;s background, in real time. Small regular marks are the clock&rsquo;s ticks. Anything that rises above the red line can count as a strike.</p>
        <div class="plot"><canvas class="scope" data-h="220" role="img" aria-label="Live sound level above the background, with the chime threshold"></canvas></div>
        <div class="acts"><a class="link" href="#chimes">Adjust what counts as a chime</a></div>
        <details style="margin-top:12px"><summary class="n">Plot options</summary><div>
          <label class="row" for="xwin"><span>Time shown<small id="winNote">25 ms steps</small></span><select id="xwin"><option value="400">10 seconds</option><option value="1200" selected>30 seconds</option><option value="2400">1 minute</option><option value="4800">2 minutes</option><option value="12000">5 minutes</option><option value="-900">15 minutes</option><option value="-1800">30 minutes</option><option value="-3600">1 hour</option></select></label>
          <label class="row" for="ymode"><span>Scale<small>Decibels show quiet and loud at once</small></span><select id="ymode"><option value="log" selected>Decibels</option><option value="lin">Pascals</option></select></label>
          <label class="row" for="yscale"><span>Top of the plot</span><select id="yscale"><option value="auto" selected>Automatic</option><option value="0.1">74 dB (0.1 Pa)</option><option value="0.3">84 dB (0.3 Pa)</option><option value="1">94 dB (1 Pa)</option><option value="3">104 dB (3 Pa)</option><option value="10">114 dB (10 Pa)</option><option value="30">124 dB (30 Pa)</option></select></label></div></details></div>
      <div class="card"><div class="hd"><h2>Latest chimes</h2><a class="link" href="#chimes">All chimes</a></div><div id="latest"></div></div>
    </div>
    <div class="health" id="health"></div>
  </section>

  <section class="view" data-v="chimes" hidden><div class="two">
    <div class="card"><div class="hd"><h2>Recorded chimes</h2><button class="btn" id="recTest"><svg class="i"><use href="#mic"/></svg><span id="recTestT" style="color:inherit;font-size:inherit">Record 10 s test</span></button></div>
      <p class="hp">Strikes that follow each other are grouped into one chime and saved as a sound clip, starting a quarter second before the first strike. Delete one if something else set it off, such as a door: its lines in the logs and its recording go too. While a recording is open, &ldquo;Learn this pitch&rdquo; takes the chime&rsquo;s pitch from it. The test clip is the quickest way to check where the microphone sits.</p>
      <p class="note" id="recMsg" style="margin-bottom:12px"></p><p class="note" id="evInfo" aria-live="polite" style="margin-bottom:12px"></p>
      <div id="list"></div><div class="acts"><button class="btn" id="more">Show older</button></div></div>
    <div class="col">
      <div class="card"><div class="hd"><h2>What counts as a chime</h2></div>
        <p class="hp">Drag the threshold while watching the plot. It should sit below your quietest strike and well above ticks and voices. Lower it to catch softer strikes.</p>
        <div class="plot"><canvas class="scope" data-h="170" role="img" aria-label="Live sound level above the background, with the chime threshold"></canvas></div>
        <div class="st" id="thrSay"></div>
        <div class="sl"><label for="thr">Threshold <output id="thrV"></output></label><input type="range" id="thr" min="50" max="120" step="0.5"><small id="thrPa"></small></div>
        <div class="sl"><label for="ref">Pause between strikes <output id="refV"></output></label><input type="range" id="ref" min="200" max="4000" step="100"><small>One strike can&rsquo;t count twice within this time. Set it just under the time between strikes.</small></div>
        <div class="sl"><label for="rise">Sudden rise <output id="riseV"></output></label><input type="range" id="rise" min="0" max="20" step="1"><small>A strike must jump this far above the last 0.1 s, so one that is still ringing doesn&rsquo;t count again. Lower it if soft strikes are missed; 0 turns it off.</small></div>
        <div class="save" id="save" hidden><span>Not saved yet</span><button class="btn" id="undo">Undo</button><button class="btn go" id="apply">Save</button></div>
        <label class="row" for="tone"><span>Only this clock&rsquo;s pitch<small id="learnSt">Learn the pitch first</small></span><input type="checkbox" role="switch" class="sw" id="tone"></label>
        <p class="hp">With this on, a sound only counts if it matches the learned pitch, which rules out most other noises. Learn it from the next strike here, or from a recording: play one, then press &ldquo;Learn this pitch&rdquo;.</p>
        <div class="acts"><button class="btn" id="learn">Learn from the next strike</button></div></div>
      <div class="card"><div class="hd"><h2>Recording</h2></div>
        <label class="row" for="recEn"><span>Record every chime<small>About 20 KB for each second of sound</small></span><input type="checkbox" role="switch" class="sw" id="recEn"></label>
        <label class="row" for="evGap"><span>End a chime after<small>Silence longer than the pause between strikes</small></span><select id="evGap"><option value="3">3 s</option><option value="4">4 s</option><option value="6">6 s</option><option value="8">8 s</option><option value="10">10 s</option><option value="15">15 s</option><option value="20">20 s</option></select></label>
        <label class="row" for="recMax"><span>Longest clip<small>A longer chime continues in a new file</small></span><select id="recMax"><option value="30">30 s</option><option value="60">60 s</option><option value="90">90 s</option><option value="120">120 s</option><option value="180">180 s</option><option value="300">300 s</option></select></label></div>
    </div></div></section>

  <section class="view" data-v="timing" hidden>
    <div class="card"><div class="hd"><h2 id="tkH">Checking&hellip;</h2><span id="tkSince"></span></div>
      <p class="hp">The microphone times every tick to about a tenth of a millisecond. The rate is how many seconds a day the clock gains (+) or loses (&minus;). Use the 10-minute figure while adjusting the pendulum. The day figure includes the change from day to night and is the one to judge by.</p>
      <dl class="big" id="big"></dl></div>
    <div class="two">
      <div class="card"><div class="hd"><h2>Every beat, last two minutes</h2></div>
        <p class="hp">Each mark is one beat, early or late against a perfect clock. A line that falls means the clock is gaining, one that rises means it is losing, and flat means it keeps time. The gap between the two rows is the beat difference; a spread-out cloud means an uneven movement. Marks along the bottom are beats that weren&rsquo;t heard.</p>
        <div class="plot"><canvas id="beats" data-h="250" role="img" aria-label="Timing of each beat against a perfect clock over two minutes"></canvas></div>
        <div class="key"><span><i class="f"></i>tick</span><span><i></i>tock</span><span id="slope"></span></div></div>
      <div class="col">
        <div class="card" id="beatC"><div class="hd"><h2>Is it in beat?</h2></div>
          <p class="hp">The two gaps should be equal; up to about 1&nbsp;% of the beat is fine. A clock far out of beat limps and may stop. Bend or slide the crutch (the arm that drives the pendulum), or level the case, a little at a time while watching this.</p>
          <div class="bal" id="bal"></div><div class="st" id="beatSay"></div></div>
        <div class="card"><div class="hd"><h2 id="advH">To regulate it</h2></div><p id="adv"></p></div>
      </div></div>
    <div class="two">
      <div class="card"><div class="hd"><h2>Details</h2><button class="btn" data-x="ticks"><svg class="i"><use href="#down"/></svg>Clock rate (Excel)</button></div>
        <div class="row"><span>Beat length</span><b id="tkBeat">&mdash;</b></div>
        <div class="row"><span>Steadiness<small>Typical scatter of one beat</small></span><b id="tkSpread">&mdash;</b></div>
        <div class="row"><span>Tick loudness<small>Above the room&rsquo;s background. Under about 6 dB ticks get lost in noise.</small></span><b id="tkLvl">&mdash;</b></div>
        <div class="row"><span>Beats not heard<small>In the last minute</small></span><b id="tkMiss">&mdash;</b></div>
        <div class="row"><span>Device&rsquo;s own clock<small id="tkCalS">Checked against internet time and corrected</small></span><b id="tkCal">&mdash;</b></div></div>
      <div class="card"><div class="hd"><h2>Tick settings</h2></div>
        <p class="hp">Ticks are only looked for near the beat set here, so set it to your clock&rsquo;s: the time from tick to tock. Sounds out of step with the clock are ignored even at a low sensitivity setting. Changing anything here starts the measurement again.</p>
        <label class="row" for="tkOn"><span>Follow the ticks<small>Off frees a little memory</small></span><input type="checkbox" role="switch" class="sw" id="tkOn"></label>
        <label class="row" for="tkBeatSel"><span>Beat<small>1 s suits a 1 m pendulum</small></span><select id="tkBeatSel"><option value="0.5">0.5 s</option><option value="0.75">0.75 s</option><option value="1">1 s</option><option value="1.25">1.25 s</option><option value="1.5">1.5 s</option><option value="2">2 s</option></select></label>
        <label class="row" for="tkDbSel"><span>Sensitivity<small>Lower hears quieter ticks</small></span><select id="tkDbSel"><option value="4">4 dB</option><option value="5">5 dB</option><option value="6">6 dB</option><option value="8">8 dB</option><option value="10">10 dB</option><option value="12">12 dB</option></select></label></div>
    </div></section>

  <section class="view" data-v="sound" hidden><div class="two">
    <div class="card"><div class="hd"><h2>What it hears</h2><button class="btn go" id="specGo">Listen</button></div>
      <p class="hp">Top: loudness by pitch right now, low notes on the left. Below: the same over time, low notes at the bottom, stronger colour is louder. A chime shows as bright lines that fade; dashed lines mark the learned pitch. It runs while this page is open and stops by itself after 10 minutes, to spare the device.</p>
      <div class="plot"><canvas id="spec" data-h="200" role="img" aria-label="Sound level by frequency"></canvas></div>
      <div class="plot" style="margin-top:10px"><canvas id="wf" data-h="200" role="img" aria-label="Frequency over time, stronger colour is louder"></canvas></div>
      <div class="key"><span id="specPk"></span></div></div>
    <div class="card"><div class="hd"><h2>Microphone</h2></div>
      <p class="hp">The bar is the sound right now. The marks show the room&rsquo;s background and the level where a chime triggers. A quiet room reads about 35 to 45 dB. There is no gain to set: the microphone is calibrated.</p>
      <div class="meter"><i id="mF"></i><u id="mR"><span>Room</span></u><u class="t" id="mT"><span>Chime</span></u></div>
      <div class="sc"><span>30 dB</span><span>60</span><span><span>90</span><span>120 dB</span></span></div>
      <div class="st" id="mSay"></div><p class="note" id="mAdvice" style="margin-bottom:10px"></p>
      <div class="row"><span>Level now</span><b id="mLvl">&mdash;</b></div><div class="row"><span>Background</span><b id="mAmb">&mdash;</b></div>
      <div class="row"><span>A chime triggers at</span><b id="mTrg">&mdash;</b></div>
      <div class="row"><span>Last strikes</span><b id="mPk">&mdash;</b></div>
      <details><summary class="n">Technical details</summary><div>
        <p class="hp">Small losses now and then are harmless; a strike lasts seconds. About 50&nbsp;% or near 0&nbsp;% repeated frames are both normal. The microphone talks in one half of each frame; Auto finds it, so change the channel only if the level looks wrong.</p>
        <div class="row"><span>Frames a second</span><b id="mSps">&mdash;</b></div><div class="row"><span>Longest gap</span><b id="mGap">&mdash;</b></div><div class="row"><span>Audio lost</span><b id="mLost">&mdash;</b></div>
        <div class="row"><span>Audio rate</span><b id="mAud">&mdash;</b></div><div class="row"><span>Repeated frames</span><b id="mRep">&mdash;</b></div>
        <label class="row" for="micCh"><span>Channel<small id="mCh"></small></span><select id="micCh"><option value="0">Auto</option><option value="1">Low half</option><option value="2">High half</option></select></label></div></details></div>
  </div></section>

  <section class="view" data-v="records" hidden><div class="two">
    <div class="col">
      <div class="card"><div class="hd"><h2>Download</h2></div>
        <p class="hp">Each download covers everything on the card, except the sound levels, which are one file a day. Excel files have real dates and numbers. Large logs take a while.</p>
        <div class="row top"><span>Strike log<small>With loudness and pitch</small></span><span class="acts"><button class="btn" data-x="chimes" aria-label="Strike log, Excel"><svg class="i"><use href="#down"/></svg>Excel</button><a class="btn" href="/api/log" download="chimes.csv" aria-label="Strike log, CSV"><svg class="i"><use href="#down"/></svg>CSV</a></span></div>
        <div class="row"><span>Chimes<small>One line for each chime</small></span><button class="btn" data-x="events" aria-label="Chimes, Excel"><svg class="i"><use href="#down"/></svg>Excel</button></div>
        <div class="row"><span>Clock rate<small>One line a minute while it ticks</small></span><button class="btn" data-x="ticks" aria-label="Clock rate, Excel"><svg class="i"><use href="#down"/></svg>Excel</button></div>
        <div class="row"><span>Today&rsquo;s sound levels<small>Loudest and average</small></span><a class="btn off" id="todayLvl" aria-label="Today's sound levels, CSV"><svg class="i"><use href="#down"/></svg>CSV</a></div></div>
      <div class="card"><div class="hd"><h2>Strike log</h2><span id="logInfo"></span><button class="btn" id="logLoad">Show</button></div>
        <p class="hp">The newest strikes on the card. &ldquo;From the hour&rdquo; is how many seconds before (&minus;) or after (+) the full hour a strike came.</p>
        <div class="scroll"><table id="logTable"></table></div></div>
    </div>
    <div class="col">
      <div class="card"><div class="hd"><h2>SD card</h2><button class="btn" id="sdBench">Speed test</button></div>
        <p class="hp">Everything is saved every 30 seconds as CSV files that open in Excel straight off the card, one file a month for strikes, chimes and ticks and one a day for sound levels. Recordings are WAV files, one folder a day. The speed test writes and reads 256 KB; recording needs about 20 KB/s.</p>
        <div class="st" id="sdSay" style="margin-top:0"></div>
        <div class="acts" id="sdRetryBox" hidden style="margin-bottom:12px"><button class="btn" id="sdRetry">Check now</button></div>
        <p class="note" id="sdInfo" aria-live="polite" style="margin-bottom:8px"></p>
        <div class="row"><span>Size</span><b id="sdCard">&mdash;</b></div>
        <div class="row"><span>Last saved</span><b id="sdLast">&mdash;</b></div>
        <div class="row"><span>Waiting to be saved</span><b id="sdPend">&mdash;</b></div>
        <div class="row"><span>Saved since start-up</span><b id="sdSaved">&mdash;</b></div>
        <div class="row"><span>Write errors</span><b id="sdErr">&mdash;</b></div>
        <label class="row" for="lvlSec"><span>Sound level log<small>Loudest and average. Every second is about 2.6 MB a day.</small></span><select id="lvlSec"><option value="0">Off</option><option value="1">Every second</option><option value="5">Every 5 s</option><option value="10">Every 10 s</option><option value="60">Every minute</option></select></label></div>
      <div class="card"><div class="hd"><h2>Files</h2><button class="btn" id="filesGo">Show</button></div><div id="files"></div></div>
    </div></div></section>

  <section class="view" data-v="device" hidden><div class="two">
    <div class="col"><div class="card"><div class="hd"><h2>Time and colours</h2></div>
      <label class="row" for="tzSel"><span>Time zone<small>For the logs and file names. Daylight saving is handled.</small></span><select id="tzSel">
        <option value="PST8PDT,M3.2.0,M11.1.0">US Pacific</option><option value="MST7MDT,M3.2.0,M11.1.0">US Mountain</option><option value="MST7">US Arizona</option><option value="CST6CDT,M3.2.0,M11.1.0">US Central</option><option value="EST5EDT,M3.2.0,M11.1.0">US Eastern</option><option value="AKST9AKDT,M3.2.0,M11.1.0">Alaska</option><option value="HST10">Hawaii</option><option value="GMT0BST,M3.5.0/1,M10.5.0">UK / Ireland</option><option value="CET-1CEST,M3.5.0,M10.5.0/3">Central Europe</option><option value="EET-2EEST,M3.5.0/3,M10.5.0/4">Eastern Europe</option><option value="AEST-10AEDT,M10.1.0,M4.1.0/3">Australia Eastern</option><option value="NZST-12NZDT,M9.5.0,M4.1.0/3">New Zealand</option><option value="UTC0">UTC</option></select></label>
      <div class="row"><span>Device time<small>Should match the real time</small></span><b id="tzNow">&mdash;</b></div>
      <label class="row" for="look"><span>Colours<small>For this browser only</small></span><select id="look"><option value="">Automatic</option><option value="light">Enamel (light)</option><option value="dark">Night (dark)</option><option value="brass">Brass &amp; walnut</option></select></label></div>
    <div class="card"><div class="hd"><h2>Firmware</h2><span id="fw"></span></div>
      <p class="hp">Installing takes a compiled .bin file (in the Arduino IDE: Sketch, Export Compiled Binary). With a password set, that page asks you to sign in as admin with it, and Arduino IDE network uploads ask for it too. Without one, anyone on your network can install firmware. Forgot it? Erase the whole flash over USB; that also forgets the WiFi.</p>
      <form class="row" id="upForm" style="flex-wrap:wrap"><span>Update password<small id="upSt">&nbsp;</small></span><span class="acts" style="flex:0 1 auto">
        <input type="text" name="username" value="admin" autocomplete="username" hidden>
        <input type="password" id="upOld" placeholder="Current password" autocomplete="current-password" aria-label="Current update password" hidden>
        <input type="password" id="upNew" placeholder="New password" autocomplete="new-password" aria-label="New update password">
        <button class="btn">Set</button></span></form>
      <p class="note" id="upInfo" aria-live="polite"></p>
      <div class="acts"><a class="btn go" href="/update" target="_blank">Install an update</a></div></div></div>
    <div class="col"><div class="card"><div class="hd"><h2>Status</h2></div>
      <div class="row"><span>Address</span><b id="dvAddr"></b></div><div class="row"><span>WiFi signal</span><b id="dvNet">&mdash;</b></div>
      <div class="row"><span>Running for</span><b id="dvUp">&mdash;</b></div><div class="row"><span>Strikes since start-up</span><b id="dvN">&mdash;</b></div><div class="row"><span>Free memory</span><b id="dvMem">&mdash;</b></div></div>
    <div class="card"><div class="hd"><h2>Start over</h2></div>
      <div class="row"><span>Delete all data<small>Every log and recording on the card. Settings, WiFi and the learned pitch stay.</small></span><button class="btn no" id="wipe">Delete</button></div>
      <p class="note" id="devInfo" aria-live="polite" style="margin-bottom:8px"></p>
      <div class="row"><span>Forget the WiFi<small>The device restarts in setup mode.</small></span><button class="btn no" id="reset">Forget</button></div></div></div>
  </div></section>

  <div class="dock" id="dock" hidden><button class="ib" id="dPlay" aria-label="Pause"><svg class="i"><use href="#pause"/></svg></button>
    <div><div class="dt"><b id="dT"></b><span id="dTm"></span></div><input type="range" id="dSeek" min="0" max="1" step="0.001" value="0" aria-label="Position in the recording"><p id="dSt" aria-live="polite"></p></div>
    <button class="btn" id="dLearn">Learn this pitch</button><button class="ib" id="dClose" aria-label="Close the player" title="Close"><svg class="i"><use href="#x"/></svg></button></div>
  </main></div></div>
<audio id="player" preload="none"></audio>
<div class="toast" id="toast" role="status"></div>
<dialog id="dlg" aria-labelledby="dlgH"><h2 id="dlgH"></h2><p id="dlgP"></p><div class="acts"><button class="btn" id="dlgN">Keep</button><button class="btn no" id="dlgY"></button></div></dialog>

<script>
const $=id=>document.getElementById(id), all=s=>[...document.querySelectorAll(s)];
const ic=n=>'<svg class="i" aria-hidden="true"><use href="#'+n+'"/></svg>';
const esc=s=>String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;');
// Write HTML only when it changed, so focus, hover and screen readers aren't
// disturbed several times a second.
function put(id,h){const e=$(id);if(e._h!==h){e._h=h;e.innerHTML=h;}}
function txt(id,t){const e=$(id);if(e.textContent!==t)e.textContent=t;}
const pad2=n=>String(n).padStart(2,'0'), plural=(n,w)=>n+' '+w+(n===1?'':'s');
let view='overview';
const inView=(...v)=>v.includes(view);

// Canvas colours come from the CSS variables, so the plots always match.
let C={};
function lookChanged(){
  const s=getComputedStyle(document.documentElement);
  for(const n of ['steel','bad','line','dim','sunk','ink','bg'])C[n]=s.getPropertyValue('--'+n).trim();
  HEAT=null;wfClear=true;
  if(typeof drawBeats==='function'&&tk){drawBeats();if(!specOn)specIdle();}
}
let HEAT=null, wfClear=true, specOn=false, tk=null;

// ---- small helpers ----
// Sound pressure (Pa) <-> dB SPL (re 20 uPa).
const dB=p=>p>2e-5?20*Math.log10(p/2e-5):0, paOf=d=>2e-5*Math.pow(10,d/20);
// Nearest musical note of a frequency, e.g. 523 Hz -> "C5".
const NOTES=['C','C\u266F','D','D\u266F','E','F','F\u266F','G','G\u266F','A','A\u266F','B'];
function noteOf(f){
  if(!(f>20))return '';
  const m=Math.round(69+12*Math.log2(f/440));
  return NOTES[m%12]+(Math.floor(m/12)-1);
}
const hzNote=f=>Math.round(f)+' Hz ('+noteOf(f)+')';
function fmtBytes(b){
  if(b<1024)return b+' B';
  if(b<1048576)return (b/1024).toFixed(1)+' KB';
  return (b/1048576).toFixed(1)+' MB';
}
const sgn=(v,d)=>(v<0?'\u2212':'+')+Math.abs(v).toFixed(d);
function fmtDur(s){
  if(s<90)return Math.round(s)+' s';
  if(s<5400)return Math.round(s/60)+' min';
  if(s<172800){const h=Math.floor(s/3600),m=Math.round(s%3600/60);return h+' h'+(m&&h<10?' '+m+' min':'');}
  const d=Math.floor(s/86400),h=Math.floor(s%86400/3600);return d+' days'+(h?' '+h+' h':'');
}
const hm=d=>pad2(d.getHours())+':'+pad2(d.getMinutes()), hms=d=>hm(d)+':'+pad2(d.getSeconds());
const dayStr=d=>d.toLocaleDateString(undefined,{weekday:'short',day:'numeric',month:'short'});
function when(epoch){const d=new Date(epoch*1000);return d.toDateString()===devNow().toDateString()?hm(d):dayStr(d)+', '+hm(d);}
function toast(t,i,hold){
  const e=$('toast');e.innerHTML=ic(i||'ok');e.append(t);e.classList.add('on');
  clearTimeout(toast.h);if(!hold)toast.h=setTimeout(()=>e.classList.remove('on'),i==='alert'?5000:2600);
}
function ask(h,p,y,f){
  $('dlgH').textContent=h;$('dlgP').textContent=p;$('dlgY').textContent=y;
  $('dlgY').onclick=()=>{$('dlg').close();f();};$('dlg').showModal();
}
$('dlgN').onclick=()=>$('dlg').close();
// fetch with a time limit: a device that has gone away otherwise leaves the
// request hanging for minutes and the page showing stale "all fine" values.
function fetchT(u,ms){
  const c=new AbortController(),t=setTimeout(()=>c.abort(),ms||4000);
  return fetch(u,{signal:c.signal}).finally(()=>clearTimeout(t));
}
const getJ=(u,ms)=>fetchT(u,ms).then(r=>r.json());
function postCfg(body,quiet){
  return fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body})
    .then(r=>r.json()).then(j=>{if(!j.ok)throw 0;if(!quiet)toast('Saved');return j;})
    .catch(e=>{toast('Could not save that','alert');throw e;});
}
const quiet=()=>{};            // a failed save has already been reported
// Select a value, adding it as an option if it was set some other way.
function setSel(id,v,unit){
  const s=$(id);v=String(v);
  if(![...s.options].some(o=>o.value===v)){const o=document.createElement('option');o.value=v;o.textContent=v+(unit||'');s.appendChild(o);}
  s.value=v;
}

// ---- scope trace: circular buffer of recent excess levels (Pa) ----
// Bins never received are NaN and drawn as a blank gap.
const N=12000, BIN_MS=25, buf=new Float32Array(N).fill(NaN);  // ring holds up to 5 min
const coarse=new Uint8Array(N);   // 1 = patched from the device's 1-second history
const HIST_BINS=40;               // scope bins per history entry (firmware HIST_BINS)
let winBins=1200;                 // visible span (user set)
// Windows longer than the 5-minute live ring switch to HISTORY MODE: the
// device keeps one peak per second for an hour, so a long view is populated
// immediately instead of waiting (and it survives a page refresh).
let histMode=0;            // 0 = live 25ms stream, else window length in sec
let histData=null;         // Float32Array of 1-second peaks (oldest first)
function fetchHistory(){
  if(!histMode) return;
  fetch('/api/history').then(r=>r.text()).then(t=>{
    const nl=t.indexOf('\n'); if(nl<0) return;
    const hdr=t.slice(0,nl).split(','), scale=+hdr[0]||10000;
    const body=t.slice(nl+1).trim();
    if(!body){histData=new Float32Array(0);return;}
    const parts=body.split(',');
    const a=new Float32Array(parts.length);
    for(let i=0;i<parts.length;i++)a[i]=(+parts[i])/scale;
    histData=a;
  }).catch(()=>{});
}
setInterval(()=>{if(histMode&&scopeOn()&&!document.hidden)fetchHistory();},10000);
let newestSeq=-1, newestT=0;   // absolute index + arrival time of newest bin
let threshold=0.1;             // the detector's live value (Pa), from /api/state
let thrPreview=null;           // slider position not yet saved
let yMode='auto';              // 'auto' or fixed top-of-scale
let scaleType='log';           // 'lin' | 'log': log shows quiet and loud at once
let yMax=0.2, held=false;
const LOG_DECADES=3;           // log view spans yMax down to yMax/1000 (60 dB)
const scopeOn=()=>inView('overview','chimes');

// Size a canvas to its box at native device resolution; context in CSS pixels.
function fit(c){
  const r=window.devicePixelRatio||1,w=c.clientWidth,h=+c.dataset.h;
  const W=Math.round(w*r),H=Math.round(h*r);
  if(c.width!==W||c.height!==H){c.width=W;c.height=H;c.style.height=h+'px';c._new=true;}
  const x=c._x||(c._x=c.getContext('2d'));
  x.setTransform(r,0,0,r,0,0);x.font='13px "Fira Sans",system-ui,sans-serif';
  return [x,w,h];
}
// Text with a halo in the plot's background colour, readable over a trace.
function label(x,t,X,Y){
  x.lineWidth=4;x.lineJoin='round';x.strokeStyle=C.sunk;x.strokeText(t,X,Y);x.fillText(t,X,Y);
}
function drawScope(c){
  const [x,w,h]=fit(c); if(!w) return;
  const log=scaleType==='log', base=h-4;
  let target;
  if(yMode==='auto'){
    let m=0;
    if(histMode&&histData&&histData.length){
      const span=Math.min(histMode,histData.length), st=histData.length-span;
      for(let i=0;i<span;i++) if(histData[st+i]>m)m=histData[st+i];
    }else for(let b=Math.max(0,newestSeq-winBins+1);b<=newestSeq;b++){const v=buf[b%N]; if(v>m)m=v;}
    // Keep the threshold line(s) in view, so it is clear when nothing crosses.
    target=Math.max(0.005,Math.max(threshold,thrPreview||0)*(log?2.5:1.25),Math.min(30,m*1.25));
  }else target=+yMode;
  yMax+=(target-yMax)*0.08;
  const lo=yMax/Math.pow(10,LOG_DECADES);
  const Y=v=>log?base-Math.log10(Math.max(v,lo)/lo)/LOG_DECADES*base:base-Math.min(v/yMax,1)*base;

  x.clearRect(0,0,w,h);
  x.strokeStyle=C.line;x.lineWidth=1;
  const ty=Y(threshold), marks=[];
  if(log){for(let d=Math.ceil(dB(lo)/20)*20;d<dB(yMax);d+=20)marks.push([Y(paOf(d)),d+' dB']);}
  else for(let k=1;k<4;k++)marks.push([Y(yMax*k/4),(yMax*k/4).toFixed(yMax<1?3:1)+' Pa']);
  for(const [y] of marks){x.beginPath();x.moveTo(0,y);x.lineTo(w,y);x.stroke();}

  // line and soft fill of one run of points
  const line=new Path2D(), faint=new Path2D(), fill=new Path2D();
  const run=(p,pts)=>{                       // pts: [x,y,x,y...]
    if(pts.length<4)return;
    p.moveTo(pts[0],pts[1]);fill.moveTo(pts[0],h);fill.lineTo(pts[0],pts[1]);
    for(let i=2;i<pts.length;i+=2){p.lineTo(pts[i],pts[i+1]);fill.lineTo(pts[i],pts[i+1]);}
    fill.lineTo(pts[pts.length-2],h);
  };
  if(histMode){                              // the device's 1-second peaks
    if(histData&&histData.length){
      const span=Math.min(histMode,histData.length), st=histData.length-span, pts=[];
      for(let i=0;i<span;i++)pts.push(i/(span-1||1)*w,Y(histData[st+i]));
      run(line,pts);
    }
  }else if(newestSeq>=0){
    // Bins arrive in bursts each poll; sliding by wall-clock time between
    // arrivals turns the burst-jumps into continuous motion.
    const pos=newestSeq+Math.min((performance.now()-newestT)/BIN_MS,48), px=w/winBins;
    let pts=[], kind=0;
    for(let b=Math.max(0,newestSeq-winBins+1);b<=newestSeq;b++){
      const X=w-(pos-b)*px, v=buf[b%N]; if(X<-2)continue;
      if(v!==v||coarse[b%N]!==kind){run(kind?faint:line,pts);pts=[];kind=coarse[b%N];if(v!==v)continue;}
      pts.push(X,Y(v));
    }
    run(kind?faint:line,pts);
  }
  x.fillStyle=C.steel;x.globalAlpha=.16;x.fill(fill);
  x.strokeStyle=C.steel;x.lineWidth=1.5;x.lineJoin='round';
  x.globalAlpha=.45;x.stroke(faint);x.globalAlpha=1;x.stroke(line);

  x.fillStyle=C.dim;
  for(const [y,t] of marks) if(Math.abs(y-ty)>14&&y>14)label(x,t,8,y-4);
  if(histMode&&!histData)label(x,'Loading the last hour\u2026',8,h/2);
  const thrLine=(p,t,dash)=>{
    const y=Y(p); if(y<0||y>base)return;
    x.strokeStyle=C.bad;x.lineWidth=1;x.setLineDash(dash);x.beginPath();x.moveTo(0,y);x.lineTo(w,y);x.stroke();x.setLineDash([]);
    const tw=x.measureText(t).width, by=y<24?y+17:y-6;
    x.fillStyle=C.sunk;x.fillRect(w-tw-14,by-14,tw+12,18);x.fillStyle=C.bad;x.fillText(t,w-tw-8,by);
  };
  // The solid claim is the threshold the DEVICE is using; a dragged slider is
  // only a preview until it is saved.
  if(thrPreview!==null&&Math.abs(thrPreview-threshold)>1e-5){
    x.globalAlpha=.5;thrLine(threshold,'',[7,5]);x.globalAlpha=1;
    thrLine(thrPreview,dB(thrPreview).toFixed(0)+' dB, not saved yet',[2,4]);
  }else thrLine(threshold,'Chime above '+dB(threshold).toFixed(0)+' dB',[7,5]);
}
const slowMotion=matchMedia('(prefers-reduced-motion:reduce)');
let lastFrame=0;
function frame(t){
  requestAnimationFrame(frame);
  if(held||!scopeOn()||(slowMotion.matches&&t-lastFrame<500))return;
  lastFrame=t;
  for(const c of SCOPES) if(c.offsetParent)drawScope(c);
}
const SCOPES=all('.scope');
$('yscale').onchange=function(){yMode=this.value;};
$('ymode').onchange=function(){scaleType=this.value;};
$('xwin').onchange=function(){
  const v=+this.value;
  if(v<0){histMode=-v;histData=null;fetchHistory();}     // history mode: value is -seconds
  else{histMode=0;winBins=v;}
  txt('winNote',v<0?'Loudest of each second, kept by the device':'25 ms steps');
};
$('hold').onclick=function(){
  held=!held;this.setAttribute('aria-pressed',held);this.innerHTML=ic(held?'play':'pause');
  this.title=held?'Resume':'Pause';this.setAttribute('aria-label',held?'Resume the live plot':'Pause the live plot');
};

// ---- live state ----
let st=null;                       // the last /api/state
let lastChimeCount=-1, recentPeaks=[], lastEvents=-1, lastEvStrikes=-1;
// Store bins [scopeFrom, scopeFrom+scope.length); returns how many newer bins
// the device still holds for us. Bins that aged out of the device's ring
// before we asked become NaN gaps rather than keeping stale values, and are
// queued for backfill from the device's 1-second history.
let gapLo=-1, gapHi=-1;        // span of bins awaiting backfill
let devSeq=0, bootGen=0;       // device's bin count; bumps when it reboots
function ingestScope(s){
  const arr=s.scope||[], from=s.scopeFrom, seq=s.scopeSeq;
  if(newestSeq>=0&&seq-1<newestSeq){                               // device rebooted
    buf.fill(NaN);coarse.fill(0);newestSeq=-1;gapLo=gapHi=-1;bootGen++;
  }
  devSeq=seq;
  if(newestSeq>=0&&from>newestSeq+1){
    const lo=newestSeq+1;
    for(let b=lo,end=Math.min(from,lo+N);b<end;b++){buf[b%N]=NaN;coarse[b%N]=0;}
    gapLo=gapLo<0?lo:Math.min(gapLo,lo); gapHi=Math.max(gapHi,from);
    backfill();
  }
  for(let i=0;i<arr.length;i++){buf[(from+i)%N]=arr[i];coarse[(from+i)%N]=0;}
  const last=from+arr.length-1;
  if(last>newestSeq){newestSeq=last;newestT=performance.now();}
  return seq-1-newestSeq;
}
// A throttled background tab may poll only once a minute, far longer than
// the device's 6.4s scope ring. Fill those gaps from /api/history, whose
// entries are exactly HIST_BINS scope bins each: every chime still shows at
// its true peak, at 1-second resolution (drawn fainter).
let backfilling=false;
async function backfill(){
  if(backfilling||gapLo<0) return;
  backfilling=true;
  const lo=Math.max(gapLo,newestSeq-N+1), hi=gapHi, gen=bootGen;
  gapLo=gapHi=-1;
  let ok=true;
  if(hi>lo){
    try{
      const want=Math.ceil((devSeq-lo)/HIST_BINS)+5;
      const t=await (await fetch('/api/history?n='+want)).text();
      const nl=t.indexOf('\n'), hd=t.slice(0,nl).split(',');
      const scale=+hd[0]||10000, firstBin=+hd[3], per=+hd[4];
      const body=t.slice(nl+1).trim(), v=body?body.split(','):[];
      if(gen===bootGen&&per>0)
        for(let b=Math.max(lo,newestSeq-N+1);b<hi;b++){
          if(buf[b%N]===buf[b%N]) continue;          // real 25ms data present
          const i=Math.floor((b-firstBin)/per);
          if(i>=0&&i<v.length){buf[b%N]=+v[i]/scale;coarse[b%N]=1;}
        }
    }catch(e){
      ok=false;
      if(gen===bootGen){gapLo=gapLo<0?lo:Math.min(gapLo,lo);gapHi=Math.max(gapHi,hi);}
    }
  }
  backfilling=false;
  if(gapLo>=0) setTimeout(backfill,ok?0:2000);   // gaps noted meanwhile, or retry
}
// Device time: whole seconds from each poll; the largest offset seen is the
// closest to the true one, so the second hand steps evenly.
let devOff=null;
const devNow=()=>new Date(Date.now()+(devOff||0));
let pollBusy=false, pollTimer=0, pollFails=0;
async function poll(){
  if(pollBusy) return;
  pollBusy=true; clearTimeout(pollTimer);
  let behind=0;
  try{
    const s=await getJ('/api/state?since='+(newestSeq+1));
    const back=pollFails>=3;pollFails=0;st=s;
    if(back)paintTicks();
    behind=ingestScope(s);
    threshold=s.threshold;
    if(s.timeValid){
      const o=s.epoch*1000-Date.now();
      if(devOff===null||o>devOff||devOff-o>2500)devOff=o;
    }
    // Track true strike peaks so detection can be judged on real loudness.
    if(s.chimes!==lastChimeCount){
      const more=s.chimes>lastChimeCount;   // fewer: an event was deleted
      lastChimeCount=s.chimes;
      if(more&&s.lastPeak>0){
        recentPeaks.push(dB(s.lastPeak)); if(recentPeaks.length>6)recentPeaks.shift();
        txt('mPk',recentPeaks.map(v=>v.toFixed(0)).join(', ')+' dB');
      }
    }
    if(s.level>0)put('lvNow',dB(s.level).toFixed(0)+' dB now<span class="wide">, room '+dB(s.ambient).toFixed(0)+' dB</span>');
    if(s.events!==lastEvents||s.evStrikes!==lastEvStrikes){
      lastEvents=s.events;lastEvStrikes=s.evStrikes;run('ev');
    }
    txt('fw','version '+s.fw);
    txt('dvNet',s.rssi?'\u2212'+Math.abs(s.rssi)+' dBm, '+netWord(s.rssi):'\u2014');
    txt('dvUp',s.up!=null?fmtDur(s.up):'\u2014');
    txt('dvN',String(s.chimes));
    txt('dvMem',s.heap?(s.heap/1024).toFixed(1)+' KB':'\u2014');
    paintHealth();
  }catch(e){if(++pollFails===3){paintTicks();paintHealth();}}   // say so, don't leave old figures up
  paintChip();
  pollBusy=false;
  // The device holds 6.4 s of plot, so views without one can ask less often.
  pollTimer=setTimeout(poll,behind>0?0:scopeOn()?200:1000);
}
const netWord=r=>r>-60?'good':r>-72?'fair':'weak';
function paintChip(){
  const s=st||{}, off=pollFails>=3, saving=s.sd&&s.timeValid, n=s.evStrikes||0;
  let bad=true,h;
  if(!st&&!off)return;
  if(off)h=ic('alert')+'No connection';
  else if(wiping)h='<i class="dot"></i>Deleting data';
  else if(s.rec)h='<i class="dot"></i>Recording'+(n?', '+plural(n,'strike'):'');
  else if(saving){bad=false;h=ic('ok')+'Saving';}
  else h=ic('alert')+(s.sd?'Waiting for the time':'Not saving');
  $('chip').className='chip'+(bad?' bad':'');put('chip',h);
}

// ---- background jobs: each view asks the device only for what it shows ----
const JOBS={};
function job(k,f,ms){JOBS[k]={f,ms,busy:false,t:0,again:false};}
function run(k){
  const j=JOBS[k]; if(!j||j.busy) return;
  j.busy=true;j.again=false;clearTimeout(j.t);
  Promise.resolve().then(j.f).catch(()=>{}).then(()=>{j.busy=false;j.t=setTimeout(()=>run(k),j.again?0:j.ms());});
}
// A hidden tab's next poll may be throttled up to a minute away; fetch as
// soon as the page is looked at again.
document.addEventListener('visibilitychange',()=>{if(!document.hidden){poll();Object.keys(JOBS).forEach(run);}});

// ---- settings: load ----
const thr=$('thr'), ref=$('ref'), rise=$('rise');
let savedDet=null;                 // slider values as last loaded or saved
fetch('/api/config').then(r=>r.json()).then(c=>{
  threshold=+c.threshold;
  thr.value=dB(threshold).toFixed(1);ref.value=c.refractoryMs;rise.value=Math.round(c.riseDb);
  savedDet=[thr.value,ref.value,rise.value];detChanged();
  $('recEn').checked=!!+c.recEnabled;setSel('evGap',c.eventGapSec,' s');setSel('recMax',c.recMaxSec,' s');
  $('micCh').value=String(c.micChannel||0);
  setSel('lvlSec',c.levelSec,' s');
  setSel('tzSel',c.tz);
  showUp(c.updPass);
  $('tkOn').checked=!!c.tickOn;setSel('tkBeatSel',+c.tickBeat,' s');setSel('tkDbSel',+c.tickDb,' dB');
}).catch(()=>toast('Could not load the settings. Reload the page.','alert'));

// ---- what counts as a chime ----
// The slider works in dB (sound levels are logarithmic); the device stores Pa.
function thrVerdict(){
  const v=+thr.value;
  const q=recentPeaks.length>2?recentPeaks:evList().filter(e=>e.db>0).slice(0,10).map(e=>e.db);
  let k='',t;
  if(!q.length){k=v<62?'warn':'';t=k?'Low. Voices or a door could set it off.':'No recent chimes to compare with yet.';}
  else{
    const lo=Math.min(...q),d=lo-v,w=recentPeaks.length>2?'strike':'chime';
    if(d<1){k='bad';t='Too high. Your quietest recent '+w+' reached '+lo.toFixed(0)+' dB.';}
    else if(d<3){k='warn';t='Close: only '+d.toFixed(0)+' dB below your quietest recent '+w+'.';}
    else if(v<62){k='warn';t='Low. Voices or a door could set it off.';}
    else t='Good. '+d.toFixed(0)+' dB below your quietest recent '+w+'.';
  }
  $('thrSay').className='st '+k;put('thrSay',ic(k?'alert':'ok')+'<span>'+t+'</span>');
}
function detChanged(){
  const p=paOf(+thr.value);
  txt('thrV',(+thr.value).toFixed(1)+' dB');txt('thrPa',p.toFixed(3)+' Pa above the background');
  txt('refV',(ref.value/1000).toFixed(1)+' s');txt('riseV',+rise.value?rise.value+' dB':'off');
  const dirty=savedDet&&[thr.value,ref.value,rise.value].some((v,i)=>v!==savedDet[i]);
  $('save').hidden=!dirty;
  thrPreview=savedDet&&thr.value!==savedDet[0]?p:null;
  thrVerdict();
}
thr.oninput=ref.oninput=rise.oninput=detChanged;
$('undo').onclick=()=>{[thr.value,ref.value,rise.value]=savedDet;detChanged();};
$('apply').onclick=()=>{
  const now=[thr.value,ref.value,rise.value], p=now[0]===savedDet[0]?threshold:paOf(+now[0]);
  postCfg('threshold='+p.toFixed(4)+'&refractoryMs='+now[1]+'&riseDb='+now[2]).then(()=>{
    threshold=p;savedDet=now;detChanged();
  }).catch(quiet);
};

// ---- learned pitch and tone filter ----
let learned=[0,0];                 // tone filter pitches, marked on the spectrum
const learnBtn=$('learn'), tone=$('tone');
const hzTxt=(a,b)=>hzNote(a)+(b>0?' and '+Math.round(b)+' Hz':'');
function showLearned(){txt('learnSt',learned[0]>0?'Learned: '+hzTxt(learned[0],learned[1])+'. Ignores other sounds.':'Learn the pitch first');}
learnBtn.onclick=()=>{
  learnBtn.disabled=true;
  fetch('/api/learn/start',{method:'POST'}).then(r=>r.json()).then(j=>{
    if(!j.ok){toast('Could not start: '+(j.err||'error'),'alert');learnBtn.disabled=false;return;}
    learnBtn.textContent='Waiting for a strike (60 s)\u2026';
    const iv=setInterval(async()=>{
      try{
        const s=await getJ('/api/learn/status');
        if(s.armed)return;
        clearInterval(iv);learnBtn.disabled=false;learnBtn.textContent='Learn from the next strike';
        if(s.valid){learned=[s.f1,s.f2];showLearned();toast('Learned '+hzTxt(s.f1,s.f2));}
        else toast('No strike heard. Try again.','alert');
      }catch(e){}
    },1000);
  }).catch(()=>{toast('Could not start','alert');learnBtn.disabled=false;});
};
fetch('/api/learn/status').then(r=>r.json()).then(s=>{
  tone.checked=!!s.enabled;learned=[s.saved1||0,s.saved2||0];showLearned();
}).catch(()=>{});
tone.onchange=()=>postCfg('toneEnabled='+(tone.checked?1:0)).then(()=>{
  if(tone.checked&&!learned[0])toast('On, but no pitch is learned yet','alert');
}).catch(quiet);

// ---- simple settings ----
function recCfg(){
  postCfg('recEnabled='+($('recEn').checked?1:0)+'&eventGapSec='+$('evGap').value+'&recMaxSec='+$('recMax').value)
    .then(()=>run('ev')).catch(quiet);
}
$('recEn').onchange=$('evGap').onchange=$('recMax').onchange=recCfg;
$('micCh').onchange=function(){postCfg('micChannel='+this.value).catch(quiet);};
$('lvlSec').onchange=function(){postCfg('levelSec='+this.value).then(()=>run('sd')).catch(quiet);};
$('tzSel').onchange=function(){postCfg('tz='+encodeURIComponent(this.value)).then(devTime).catch(quiet);};
// The device's own idea of local time, so a wrong zone shows.
function devTime(){fetch('/api/config').then(r=>r.json()).then(c=>txt('tzNow',c.localTime||'waiting for internet time')).catch(()=>{});}
$('look').onchange=function(){try{this.value?localStorage.setItem('look',this.value):localStorage.removeItem('look');}catch(e){}setLook();};

// ---- firmware-update password ----
let upSet=false;
function showUp(set){
  upSet=!!set;$('upOld').hidden=!upSet;
  $('upNew').placeholder=upSet?'New (blank removes it)':'New password';
  txt('upSt',upSet?'Set':'Not set');
}
$('upForm').onsubmit=e=>{
  e.preventDefault();
  if(!$('upNew').value&&!upSet){txt('upInfo','Type a password first (4 to 32 characters).');return;}
  if(!$('upNew').value)ask('Remove the update password?','Anyone on your network could then install firmware.','Remove',upSave);
  else upSave();
};
async function upSave(){
  const o=$('upOld').value,n=$('upNew').value;
  txt('upInfo','Saving\u2026');
  try{
    // X-Clockerator: the device only takes this from its own page.
    const j=await (await fetch('/api/updpass',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded','X-Clockerator':'1'},
      body:'old='+encodeURIComponent(o)+'&new='+encodeURIComponent(n)})).json();
    if(!j.ok){txt('upInfo','Not saved: '+j.err+'.');return;}
    $('upOld').value='';$('upNew').value='';showUp(j.set);
    txt('upInfo',j.set?'Saved. The update page now asks you to sign in as admin with it.'+
        (j.ide?'':' Arduino IDE network uploads switch to it after the next restart; until then they need the old one.')
      :'Removed.'+(j.ide?'':' Arduino IDE network uploads still need the old one until the next restart.'));
  }catch(x){txt('upInfo','Could not reach the device.');}
}

// ---- dial and clock ----
{
  const NUM=['XII','I','II','III','IIII','V','VI','VII','VIII','IX','X','XI'];
  let s='<circle cx="200" cy="200" r="197" fill="var(--bezel)"/><circle cx="200" cy="200" r="187" fill="var(--dial)"/><g stroke="var(--mark)">';
  for(let i=0;i<60;i++)s+='<path d="M200 17V'+(i%5?24:29)+'" stroke-width="'+(i%5?1.4:4)+'" transform="rotate('+i*6+' 200 200)"/>';
  s+='</g><g fill="none" stroke="var(--mark)"><circle cx="200" cy="200" r="164"/><circle cx="200" cy="200" r="118"/><circle cx="200" cy="137" r="37"/><g opacity=".5"><circle cx="146" cy="212" r="11"/><circle cx="254" cy="212" r="11"/></g></g>';
  NUM.forEach((n,i)=>s+='<text x="200" y="72" font-size="33" transform="rotate('+i*30+' 200 200)">'+n+'</text>');
  for(let i=0;i<12;i++)s+='<path d="M200 100v'+(i%3?5:9)+'" stroke="var(--mark)" stroke-width="1.4" transform="rotate('+i*30+' 200 137)"/>';
  s+='<g fill="var(--mark)"><circle cx="146" cy="212" r="7"/><circle cx="254" cy="212" r="7"/></g><g class="hands off" id="hands" fill="var(--hand)">'+
    '<g id="hS" style="transform-origin:200px 137px"><path d="M199 148L199.5 103h1L201 148z" stroke="var(--hand)"/><circle cx="200" cy="137" r="3.5"/></g>'+
    '<g id="hH" style="transform-origin:200px 200px"><path d="M196 206l1.5-62c-13-8-10-24 2.5-40 12.5 16 15.5 32 2.5 40l1.5 62z"/></g>'+
    '<g id="hM" style="transform-origin:200px 200px"><path d="M197 212l1-92c-6-5-6-13 2-24 8 11 8 19 2 24l1 92zM199 100l1-62 1 62z" stroke="var(--hand)"/></g></g>'+
    '<circle cx="200" cy="200" r="7.5" fill="var(--bezel)" stroke="var(--mark)"/>';
  $('dial').innerHTML=s;
}
let turns=0,lastS=-1;              // whole turns, so the second hand never runs back
function hands(d){
  const s=d.getSeconds();if(s<lastS)turns++;lastS=s;
  const m=d.getMinutes()+s/60,h=d.getHours()%12+m/60;
  $('hS').style.transform='rotate('+(turns*360+s*6)+'deg)';
  $('hM').style.transform='rotate('+m*6+'deg)';$('hH').style.transform='rotate('+h*30+'deg)';
}
function clockTick(){
  const ok=st&&st.timeValid,off=pollFails>=3,d=devNow(),t=tk&&tk.d,stopped=t&&t.on&&t.st===4&&t.since;
  txt('now',off?'Device offline':ok?dayStr(d)+', '+hms(d):st?'Waiting for internet time':'');
  $('hands').classList.toggle('off',!stopped&&(!ok||off));
  if(stopped)hands(new Date(t.since*1000));else if(ok&&!off)hands(d);
  $('dial').setAttribute('aria-label',stopped?'Clock dial showing when the clock stopped':'Clock dial showing the device time');
  setTimeout(clockTick,1005-devNow().getTime()%1000);
}

// ---- the clock's ticks (rate, beat, stops) ----
const TK_N=120;                    // beats on the timing plot (firmware TK_PLOT_N)
tk={seg:-1,seq:0,pts:[],d:null};
// "Gaining 3 seconds a day"
function rateWords(r){
  const a=Math.abs(r); if(a<0.5)return 'Keeping time';
  const n=Math.round(a);
  return (r>0?'Gaining ':'Losing ')+(a<90?plural(n,'second'):(a/60).toFixed(1)+' minutes')+' a day';
}
const outPc=d=>Math.abs(d.diff)/(d.beat*10);       // tick-tock difference, % of the beat
const ms1=v=>Math.abs(v)<10?Math.abs(v).toFixed(1):Math.round(Math.abs(v)).toFixed(0);
const perDay=v=>sgn(v,Math.abs(v)<10?1:0);
function hearing(d){
  return d.cps!=null?'It hears '+d.cps.toFixed(1)+' sounds a second'+(d.loud!=null?', the loudest '+Math.round(d.loud)+' dB above the room':'')+'.':'';
}
// Numbers and fixed words only below, so building HTML from them is safe.
const cells=(a,p)=>a.map(([k,v,u,n])=>'<div><dt>'+k+'</dt><dd>'+v+(u&&v!=='\u2014'?' <small>'+u+'</small>':'')+'</dd>'+(p?'<p>'+(n||'&nbsp;')+'</p>':'')+'</div>').join('');
function paintTicks(){
  if(pollFails>=3){
    $('hero').classList.add('stop');txt('heroH','No connection');put('figs','');
    txt('heroP','The device isn\u2019t answering. Check that it has power and WiFi. This page connects again by itself.');
    return;
  }
  const d=tk.d; if(!d) return;
  const live=d.st===2||d.st===3, stopped=d.on&&d.st===4, r=d.r24!=null?d.r24:d.rate, last=evList()[0];
  const lastC=last&&last.t?when(last.t):'\u2014';
  let h,p,f;
  if(!d.on){h='Listening for chimes';p='Following the ticks is off, so there is no rate. Turn it on under Timing.';}
  else if(stopped){
    h='Stopped at '+(d.since?hm(new Date(d.since*1000)):'an unknown time');
    p=(d.since?'No ticks for '+fmtDur(Math.max(0,devNow()/1000-d.since))+'. ':'')+'The weights may need winding, or something is touching the pendulum.';
  }
  else if(d.st===3){
    h=r!=null?rateWords(r):'Ticking';
    const b=d.one?'Only one of tick and tock is heard':d.diff==null?'':outPc(d)<=1?'In beat':outPc(d)<=3?'Slightly out of beat':'Out of beat';
    p=(b?b+', ticking':'Ticking')+' since '+(d.since?when(d.since):'just now')+'.'+(r==null?' The rate shows 3 minutes after the ticks are found.':'');
  }
  else if(d.st===2){h='Found a steady tick';p='Checking that it holds.';}
  else{h='Listening for ticks';p=hearing(d);}
  f=d.st===3&&d.on?[['Last '+(d.rateMin||10)+' minutes',d.rate!=null?perDay(d.rate):'\u2014','s/day'],
      [d.gain<0?'Lost in total':'Gained in total',d.gain!=null?sgn(d.gain,1):'\u2014','s'],['Beat even within',d.diff!=null&&!d.one?ms1(d.diff):'\u2014','ms']]
    :[['Last chime',lastC],['Strikes since start-up',st?st.chimes:'\u2014'],['Room now',st&&st.ambient>0?dB(st.ambient).toFixed(0):'\u2014','dB']];
  $('hero').classList.toggle('stop',!!stopped);
  txt('heroH',h);txt('heroP',p);put('figs',cells(f));

  // Timing view
  txt('tkH',!d.on?'Off':stopped?h:d.st===3?'Ticking':h);
  txt('tkSince',!d.on?'turn it on below':stopped?'last tick '+(d.since?when(d.since):''):d.st===3?'since '+(d.since?when(d.since):'just now'):d.st===1?hearing(d):'');
  put('big',cells([
    ['Last '+(d.rateMin||10)+' minutes',d.rate!=null?perDay(d.rate):'\u2014',d.rate!=null?'s/day':'',d.rate!=null?(Math.abs(d.rate)<.05?'on time':d.rate>0?'gaining':'losing'):live?'shows after 3 min':''],
    ['Over the day',d.r24!=null?perDay(d.r24):'\u2014',d.r24!=null?'s/day':'',d.r24!=null?'last '+fmtDur(d.r24H*3600):live?'shows after 30 min':''],
    ['Beat difference',live&&d.one?'?':d.diff!=null?ms1(d.diff):'\u2014',d.diff!=null&&!d.one?'ms':'',live&&d.one?'only one heard':d.diff!=null?(outPc(d)<=1?'in beat':outPc(d)<=3?'slightly out':'out of beat'):''],
    [d.gain<0?'Lost':'Gained',d.gain!=null?sgn(d.gain,Math.abs(d.gain)<10?2:1):'\u2014',d.gain!=null?'s':'',d.gain!=null?'in '+fmtDur(d.lockS):'']],1));
  const two=live&&!d.one&&d.tick!=null;
  $('beatC').hidden=!live;
  if(two){
    const w=d.tick/(d.tick+d.tock)*100,pc=outPc(d),k=pc<=1?'':pc<=3?'warn':'bad',lim=ms1(d.beat*10);
    put('bal','<span style="width:'+w.toFixed(2)+'%">tick to tock '+d.tick.toFixed(0)+' ms</span><span style="width:'+(100-w).toFixed(2)+'%">tock to tick '+d.tock.toFixed(0)+' ms</span>');
    $('beatSay').className='st '+k;
    put('beatSay',ic(k?'alert':'ok')+'<span>'+(k==='bad'?'No.':k?'Not quite.':'Yes.')+' The gaps differ by '+ms1(d.diff)+' ms; up to '+lim+' ms is fine.</span>');
  }else if(live){
    put('bal','');$('beatSay').className='st warn';
    put('beatSay',ic('alert')+'<span>'+(d.one?'Only one of tick and tock is heard, so it can\u2019t be told. Move the microphone a little.':'Measuring\u2026')+'</span>');
  }
  $('bal').hidden=!two;
  let ah='To regulate it',a;
  if(!d.on)a='Turn on \u201cFollow the ticks\u201d to measure the rate.',ah='Ticks are off';
  else if(stopped)ah='Getting it going again',a='Check that the weights are wound and nothing touches the pendulum, then give the pendulum a gentle push. The ticks are found again within about half a minute.';
  else if(!live)ah='If no ticks are found',a='Check that Beat below matches your clock, choose a lower Sensitivity, or move the microphone closer to the movement.';
  else if(r==null)a='Wait until the rate shows, about 3 minutes after the ticks are found.';
  else if(Math.abs(r)<0.5)a='It keeps time. Nothing to do.';
  else a='It '+(r>0?'gains, so lower':'loses, so raise')+' the pendulum bob '+(Math.abs(r)<10?'very slightly':'a little')+'. Wait 10 minutes for the plot to settle, then read the rate again.';
  txt('advH',ah);txt('adv',a);
  txt('tkBeat',d.beat!=null?d.beat.toFixed(5)+' s':'\u2014');
  txt('tkSpread',d.spread!=null?d.spread.toFixed(1)+' ms':'\u2014');
  txt('tkLvl',d.lvl!=null?Math.round(d.lvl)+' dB':'\u2014');
  txt('tkMiss',live?String(d.miss):'\u2014');
  txt('tkCal',d.calSrc?sgn(d.cal*0.0864,1)+' s/day':'Checking');       // ppm -> seconds a day
  txt('tkCalS',d.calSrc?'Corrected. '+(d.calSrc===2?'Kept from before, checked':'Checked')+' against internet time over '+fmtDur(d.calH*3600)
                       :'Against internet time; takes about 2 hours');
  txt('slope',live&&d.rate!=null&&Math.abs(d.rate)>=.5?(d.rate>0?'Falling: it is gaining.':'Rising: it is losing.'):'');
}
function drawBeats(){
  const c=$('beats'); if(!c.offsetParent) return;
  const [x,w,h]=fit(c), d=tk.d, bot=h-20, top=10;
  x.clearRect(0,0,w,h);
  const pts=tk.pts.filter(p=>p.ms!==null);
  if(pts.length<2||!d||d.st===4){
    x.fillStyle=C.dim;x.textAlign='center';
    x.fillText(d&&!d.on?'Ticks are off':d&&d.st===4?'No ticks to show':'Each beat shows here once ticks are found',w/2,h/2);x.textAlign='start';return;
  }
  // fills from the left until two minutes of beats are in, then scrolls
  const n0=Math.max(tk.pts[tk.pts.length-1].n-TK_N+1,tk.pts[0].n);
  let lo=Infinity,hi=-Infinity;
  for(const p of pts){if(p.ms<lo)lo=p.ms;if(p.ms>hi)hi=p.ms;}
  const mid=(lo+hi)/2,half=Math.max(0.5,(hi-lo)/2*1.15);
  const Y=v=>(top+bot)/2-(v-mid)/half*(bot-top)/2, pw=w-88, X=n=>(n-n0+0.5)/TK_N*pw;   // pw: the labels have the rest
  // gridlines at a round step, labelled relative to the middle
  const raw=half/2.5,mag=Math.pow(10,Math.floor(Math.log10(raw))),step=[1,2,2.5,5,10].map(k=>k*mag).find(v=>v>=raw),K=Math.floor(half/step);
  const lab=[];
  for(let k=-K;k<=K;k++){
    const y=Y(mid+k*step);x.strokeStyle=C.line;x.lineWidth=k?1:2;x.beginPath();x.moveTo(0,y);x.lineTo(pw,y);x.stroke();
    lab.push([k?+(Math.abs(k)*step).toPrecision(3)+' ms '+(k>0?'late':'early'):'0 ms',y+4]);
  }
  const r=Math.max(1.6,Math.min(3.2,pw/TK_N/2.2));
  for(const p of tk.pts){
    if(p.n<n0)continue;
    if(p.ms===null){x.fillStyle=C.dim;x.fillRect(X(p.n)-.5,bot+8,1.5,7);continue;}
    x.beginPath();x.arc(X(p.n),Y(p.ms),r,0,6.283);x.strokeStyle=x.fillStyle=C.steel;x.lineWidth=1.4;
    if(d.one||p.p===d.tp)x.fill();else x.stroke();
  }
  x.fillStyle=C.dim;for(const [t,y] of lab)x.fillText(t,pw+8,y);
}
job('tick',async()=>{
  if(document.hidden||!inView('overview','timing'))return;
  const d=await getJ('/api/ticks?seg='+tk.seg+'&since='+tk.seq);
  if(d.seg!==tk.seg){tk.seg=d.seg;tk.pts=[];}
  const ps=d.pts||[];
  ps.forEach((p,i)=>tk.pts.push({n:d.from+i,p:p?p[0]:0,ms:p?p[1]:null}));
  if(tk.pts.length>TK_N)tk.pts.splice(0,tk.pts.length-TK_N);
  tk.seq=d.from+ps.length;tk.d=d;
  JOBS.tick.again=tk.seq<d.seq;
  paintTicks();drawBeats();
},()=>view==='timing'?1000:2500);
const tkSave=b=>postCfg(b).then(()=>{tk.seg=-1;tk.pts=[];run('tick');}).catch(quiet);
$('tkOn').onchange=function(){tkSave('tickOn='+(this.checked?1:0));};
$('tkBeatSel').onchange=function(){tkSave('tickBeat='+this.value);};
$('tkDbSel').onchange=function(){tkSave('tickDb='+this.value);};

// ---- microphone ----
let mic=null, audioRate=10000;
job('mic',async()=>{
  if(document.hidden)return;
  const m=mic=await getJ('/api/mic');
  audioRate=m.audioRate||audioRate;
  paintHealth();
  if(view!=='sound')return;
  const pct=d=>Math.max(0,Math.min(100,(d-30)/90*100)), trg=dB(paOf(m.ambientDb)+threshold);   // 30..120 dB
  $('mF').style.width=pct(m.levelDb)+'%';
  $('mR').style.left=pct(m.ambientDb)+'%';$('mR').className=pct(m.ambientDb)<9?'lo':'';
  $('mT').style.left=pct(trg)+'%';
  const ok=m.status==='listening';
  $('mSay').className='st'+(ok||m.status==='starting'?'':' bad');
  put('mSay',ic(ok?'ok':'alert')+'<span>'+(ok?'Working well':esc(m.status.charAt(0).toUpperCase()+m.status.slice(1)))+'</span>');
  txt('mAdvice',m.advice);
  txt('mLvl',m.levelDb.toFixed(1)+' dB');txt('mAmb',m.ambientDb.toFixed(1)+' dB');txt('mTrg',trg.toFixed(1)+' dB');
  txt('mSps',m.sps+' of '+Math.round(m.rate));txt('mGap',m.gapMs.toFixed(1)+' ms');txt('mLost',m.lostMs+' ms');
  txt('mAud',Math.round(m.audioRate)+' Hz');txt('mRep',m.repeatPct<0?'needs sound':m.repeatPct+' %');
  const other=m.channel===2?m.loDb:m.hiDb;
  txt('mCh','Using the '+(m.channel===2?'high':'low')+' half; the other is '+(other<0?'constant':other.toFixed(0)+' dB'));
},()=>view==='sound'?500:10000);

// ---- SD card ----
let sd=null, wiping=false;         // wiping: "Delete all data" running on the card
const ago=s=>s<60?s+' s ago':s<5400?Math.floor(s/60)+' min ago':Math.floor(s/3600)+' h ago';
const sdSize=d=>d.cardMB>=1024?(d.cardMB/1024).toFixed(1)+' GB':d.cardMB+' MB';
job('sd',async()=>{
  if(document.hidden&&!wiping)return;
  const d=sd=await getJ('/api/sd');
  if(d.wipe){
    wiping=true;$('wipe').disabled=true;
    txt('devInfo','Deleting\u2026 '+plural(d.wipeFiles,'file')+' so far. Chimes are still detected meanwhile.');
  }else if(wiping){
    wiping=false;$('wipe').disabled=false;
    txt('devInfo','All data deleted: '+plural(d.wipeFiles,'file')+(d.wipeFailed?', '+d.wipeFailed+' could not be deleted':'')+'.');
  }
  paintHealth();paintChip();
  const m=d.msg.charAt(0).toUpperCase()+d.msg.slice(1);
  $('sdSay').className='st'+(d.ready?'':' bad');
  put('sdSay',ic(d.ready?'ok':'alert')+'<span>'+esc(d.wipe?'Deleting all data\u2026':d.ready?(d.msg==='recording'?'Saving to the card.':m):
    m+'. '+(d.retryIn?'Next check in '+(d.retryIn<60?d.retryIn+' s':Math.ceil(d.retryIn/60)+' min')+'.':'Checking\u2026'))+'</span>');
  $('sdRetryBox').hidden=!!d.ready;$('sdBench').hidden=!d.ready;
  txt('sdCard',d.ready?sdSize(d)+(d.fat===64?', exFAT':', FAT'+d.fat):'\u2014');
  txt('sdLast',d.lastWrite?ago(Math.max(0,d.now-d.lastWrite)):'\u2014');
  txt('sdPend',plural(d.pending,'strike')+', '+plural(d.levelsPending,'level row'));
  txt('sdSaved',plural(d.chimesSaved,'strike')+(d.chimesLost?' ('+d.chimesLost+' lost)':'')+', '+plural(d.eventsSaved,'chime')+', '+
    plural(d.levelRows,'level row')+(d.levelsDropped?' ('+d.levelsDropped+' dropped)':''));
  txt('sdErr',String(d.errors));
  const a=$('todayLvl'),has=d.ready&&d.today&&d.levelSec;
  a.classList.toggle('off',!has);
  if(has)a.href=getUrl('/levels/'+d.today.slice(0,7)+'/'+d.today+'.csv');else a.removeAttribute('href');
  if(d.ready&&!histDone)loadRecent();
},()=>wiping?1000:view==='records'?5000:15000);
$('sdRetry').onclick=async function(){
  this.disabled=true;this.textContent='Checking\u2026';txt('sdInfo','');
  try{
    const d=await (await fetch('/api/sd/retry',{method:'POST'})).json();
    run('sd');
    txt('sdInfo',d.ready?'Card found.':'No card found. Check that it is pushed in fully and formatted FAT32 or exFAT.');
  }catch(e){txt('sdInfo','Could not reach the device.');}
  this.disabled=false;this.textContent='Check now';
};
$('sdBench').onclick=async function(){
  this.disabled=true;txt('sdInfo','Testing: writes and reads 256 KB, a few seconds\u2026');
  try{
    const d=await (await fetch('/api/sd/bench',{method:'POST'})).json();
    if(!d.ok)txt('sdInfo','The speed test failed: '+d.msg);
    else txt('sdInfo',(d.writeKBs>=3*d.needKBs&&d.maxStallMs<300?'Plenty fast for recording.':d.writeKBs>=d.needKBs?'Fast enough for recording, but only just.':'Too slow for recording.')+
      ' Writes '+d.writeKBs+' KB/s, reads '+d.readKBs+' KB/s, slowest single write '+d.maxStallMs+' ms. Recording needs '+d.needKBs+' KB/s.');
  }catch(e){txt('sdInfo','The speed test failed.');}
  this.disabled=false;
};
function paintHealth(){
  const box=(bad,i,v,h,t)=>'<a class="card'+(bad?' bad':'')+'" href="#'+v+'">'+ic(bad?'alert':i)+'<span><b>'+h+'</b><span>'+t+'</span></span></a>';
  let h='';
  if(pollFails>=3){put('health',box(1,'','device','No connection','The device isn\u2019t answering.'));return;}
  if(sd)h+=sd.ready?box(0,'card','records','SD card is fine',sdSize(sd)+(sd.lastWrite?', saved '+ago(Math.max(0,sd.now-sd.lastWrite)):''))
                   :box(1,'','records','SD card problem','Nothing is being saved. '+esc(sd.msg.charAt(0).toUpperCase()+sd.msg.slice(1))+'.');
  if(mic){const ok=mic.status==='listening'||mic.status==='starting';
    h+=box(!ok,'mic','sound',ok?'Microphone is fine':'Microphone: '+esc(mic.status),ok?'Room at '+mic.ambientDb.toFixed(0)+' dB':'See what to check');}
  if(st)h+=st.timeValid?box(0,'net','device','WiFi and time are fine',st.rssi?'Signal '+netWord(st.rssi)+', internet time set':'Internet time set')
                      :box(1,'','device','Waiting for internet time','Nothing is saved until the time is known.');
  put('health',h);
}

// ---- files on the card ----
const getUrl=p=>'/api/sd/get?f='+encodeURIComponent(p);
const fileRow=(path,name,size)=>'<div class="row"><a class="link" href="'+esc(getUrl(path))+'">'+esc(name)+'</a><b class="note">'+fmtBytes(size)+'</b></div>';
const group=(t,n,inner,attr)=>'<details'+(attr||'')+'><summary>'+t+'<span>'+n+'</span></summary><div class="in">'+(inner||'<p class="note">Loading\u2026</p>')+'</div></details>';
const NONE='<p class="note" style="padding-bottom:12px">None yet</p>';
$('filesGo').onclick=async function(){
  this.disabled=true;$('files').innerHTML='<p class="note">Loading\u2026</p>';
  try{
    const d=await (await fetch('/api/sd/files')).json(); if(!d.ok)throw 0;
    const g=(t,dir,l)=>group(t,plural(l.length,'file'),l.length?l.slice().reverse().map(f=>fileRow(dir+f[0],f[0],f[1])).join(''):NONE);
    $('files').innerHTML=g('Strikes','/chimes/',d.chimes)+g('Chimes','/events/',d.events)+g('Clock ticks','/ticks/',d.ticks||[])+
      group('Sound levels',plural(d.levels.length,'month'),d.levels.length?d.levels.slice().reverse().map(m=>group(esc(m),'','',' data-m="'+esc(m)+'"')).join(''):NONE)+
      group('Recordings','one folder a day','',' data-days="1"')+
      group('System log',d.system?'1 file':'none',d.system?fileRow('/system.csv','system.csv',d.system):NONE);
    this.textContent='Refresh';
  }catch(e){$('files').innerHTML='<p class="note">'+(sd&&!sd.ready?'There is no SD card.':'Could not list the files.')+'</p>';}
  this.disabled=false;
};
// Folders are read when they are opened. (toggle doesn't bubble: capture it)
$('files').addEventListener('toggle',async e=>{
  const t=e.target,q=t.dataset; if(!t.open||q.done||!(q.m||q.days||q.d))return;
  q.done=1;const box=t.querySelector('.in');
  try{
    if(q.m){
      const d=await (await fetch('/api/sd/files?m='+q.m)).json();
      box.innerHTML=d.ok&&d.files.length?d.files.slice().reverse().map(f=>fileRow('/levels/'+q.m+'/'+f[0],f[0],f[1])).join(''):NONE;
    }else if(q.days){
      const d=await (await fetch('/api/rec/list')).json(),l=(d.items||[]).sort().reverse();
      box.innerHTML=l.length?l.map(x=>group(esc(x),'','',' data-d="'+esc(x)+'"')).join(''):NONE;
    }else{
      const d=await (await fetch('/api/rec/list?d='+q.d)).json(),l=(d.items||[]).sort((a,b)=>a[0]<b[0]?1:-1);
      box.innerHTML=l.length?l.map(f=>{
        const p='/recordings/'+q.d+'/'+f[0],s=Math.max(0,(f[1]-512)/2/audioRate);
        return '<div class="row"><button class="ib" data-rec="'+esc(p)+'" aria-label="Play '+esc(f[0])+'">'+ic('play')+'</button><a class="link" style="margin-right:auto" href="'+esc(getUrl(p))+'&dl=1">'+esc(f[0])+'</a><b class="note">'+s.toFixed(0)+' s, '+fmtBytes(f[1])+'</b></div>';
      }).join(''):NONE;
    }
  }catch(x){delete q.done;box.innerHTML='<p class="note">Could not read this folder. Close and open it to try again.</p>';}
},true);

// ===== XLSX export (no dependencies) =====
// The device serves plain CSV; the browser turns it into a properly typed
// workbook. Dates/times become real Excel date/time values (ms preserved),
// numbers become numbers - so sorting, charting and formatting all work.
const _CRCT=(()=>{const t=new Uint32Array(256);for(let n=0;n<256;n++){let c=n;
 for(let k=0;k<8;k++)c=c&1?0xEDB88320^(c>>>1):c>>>1;t[n]=c>>>0;}return t;})();
function _crc32(u){let c=0xFFFFFFFF;for(let i=0;i<u.length;i++)c=_CRCT[(c^u[i])&255]^(c>>>8);return (c^0xFFFFFFFF)>>>0;}
const _enc=s=>new TextEncoder().encode(s);
const _xe=s=>String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;');
function _dser(y,m,d){return Date.UTC(y,m-1,d)/86400000+25569;}
function _zip(fs){const ch=[],cd=[];let off=0;
 for(const f of fs){const nm=_enc(f.name),da=_enc(f.data),cr=_crc32(da);
  const l=new DataView(new ArrayBuffer(30));l.setUint32(0,0x04034b50,true);l.setUint16(4,20,true);
  l.setUint32(14,cr,true);l.setUint32(18,da.length,true);l.setUint32(22,da.length,true);
  l.setUint16(26,nm.length,true);ch.push(new Uint8Array(l.buffer),nm,da);
  const c=new DataView(new ArrayBuffer(46));c.setUint32(0,0x02014b50,true);c.setUint16(4,20,true);
  c.setUint16(6,20,true);c.setUint32(16,cr,true);c.setUint32(20,da.length,true);
  c.setUint32(24,da.length,true);c.setUint16(28,nm.length,true);c.setUint32(42,off,true);
  cd.push(new Uint8Array(c.buffer),nm);off+=30+nm.length+da.length;}
 let cl=0;for(const c of cd)cl+=c.length;
 const e=new DataView(new ArrayBuffer(22));e.setUint32(0,0x06054b50,true);
 e.setUint16(8,fs.length,true);e.setUint16(10,fs.length,true);e.setUint32(12,cl,true);e.setUint32(16,off,true);
 const all=[...ch,...cd,new Uint8Array(e.buffer)];let tot=0;for(const a of all)tot+=a.length;
 const o=new Uint8Array(tot);let p=0;for(const a of all){o.set(a,p);p+=a.length;}return o;}
function _xlsx(cols,rows,name){
 const CN=n=>{let s='';n++;while(n>0){const m=(n-1)%26;s=String.fromCharCode(65+m)+s;n=(n-m-1)/26;}return s;};
 const SS={date:2,time:3,num:4,num4:5,int:6,num1:7,text:0};
 let sd='<row r="1">';
 cols.forEach((c,i)=>{sd+=`<c r="${CN(i)}1" s="1" t="inlineStr"><is><t>${_xe(c.h)}</t></is></c>`;});
 sd+='</row>';
 rows.forEach((r,ri)=>{sd+=`<row r="${ri+2}">`;
  cols.forEach((c,i)=>{const v=r[i];if(v===null||v===undefined||v==='')return;
   const rf=`${CN(i)}${ri+2}`,s=SS[c.t]!==undefined?SS[c.t]:0;
   sd+= c.t==='text' ? `<c r="${rf}" s="${s}" t="inlineStr"><is><t>${_xe(v)}</t></is></c>`
                     : `<c r="${rf}" s="${s}"><v>${v}</v></c>`;});
  sd+='</row>';});
 const cx=cols.map((c,i)=>`<col min="${i+1}" max="${i+1}" width="${c.w||14}" customWidth="1"/>`).join('');
 const sheet=`<?xml version="1.0" encoding="UTF-8" standalone="yes"?><worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><dimension ref="A1"/><sheetViews><sheetView workbookViewId="0" tabSelected="1"><pane ySplit="1" topLeftCell="A2" activePane="bottomLeft" state="frozen"/></sheetView></sheetViews><sheetFormatPr defaultRowHeight="15"/><cols>${cx}</cols><sheetData>${sd}</sheetData><autoFilter ref="A1:${CN(cols.length-1)}${rows.length+1}"/></worksheet>`;
 const styles=`<?xml version="1.0" encoding="UTF-8" standalone="yes"?><styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><numFmts count="5"><numFmt numFmtId="164" formatCode="yyyy\-mm\-dd"/><numFmt numFmtId="165" formatCode="hh:mm:ss.000"/><numFmt numFmtId="166" formatCode="0.000"/><numFmt numFmtId="167" formatCode="0.0000"/><numFmt numFmtId="168" formatCode="0.0"/></numFmts><fonts count="2"><font><sz val="11"/><name val="Calibri"/></font><font><b/><sz val="11"/><name val="Calibri"/></font></fonts><fills count="3"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill><fill><patternFill patternType="solid"><fgColor rgb="FFE8ECFA"/><bgColor indexed="64"/></patternFill></fill></fills><borders count="1"><border><left/><right/><top/><bottom/><diagonal/></border></borders><cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs><cellXfs count="8"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/><xf numFmtId="0" fontId="1" fillId="2" borderId="0" xfId="0" applyFont="1" applyFill="1"/><xf numFmtId="164" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/><xf numFmtId="165" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/><xf numFmtId="166" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/><xf numFmtId="167" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/><xf numFmtId="1" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/><xf numFmtId="168" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/></cellXfs><cellStyles count="1"><cellStyle name="Normal" xfId="0" builtinId="0"/></cellStyles></styleSheet>`;
 return _zip([
  {name:'[Content_Types].xml',data:'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/><Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/><Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/></Types>'},
  {name:'_rels/.rels',data:'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/></Relationships>'},
  {name:'xl/workbook.xml',data:`<?xml version="1.0" encoding="UTF-8" standalone="yes"?><workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets><sheet name="${_xe(name)}" sheetId="1" r:id="rId1"/></sheets></workbook>`},
  {name:'xl/_rels/workbook.xml.rels',data:'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/><Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/></Relationships>'},
  {name:'xl/styles.xml',data:styles},
  {name:'xl/worksheets/sheet1.xml',data:sheet}]);}

// Column schemas keyed by CSV header name -> Excel type
const XSPEC={
 date:{h:'Date',t:'date',w:12}, time:{h:'Time',t:'time',w:14},
 epoch_ms:{h:'Epoch (ms)',t:'text',w:16},
 sec_from_hour:{h:'Sec from hour',t:'num',w:15},
 peak_pa:{h:'Peak (Pa)',t:'num4',w:11},
 peak_db:{h:'Peak (dB SPL)',t:'num1',w:14},
 pitch_hz:{h:'Pitch (Hz)',t:'num1',w:11}, strike:{h:'Strike #',t:'int',w:9},
 strikes:{h:'Strikes',t:'int',w:9}, duration_s:{h:'Duration (s)',t:'num1',w:12},
 max_db:{h:'Loudest (dB SPL)',t:'num1',w:16}, recording:{h:'Recording',t:'text',w:40},
 beats:{h:'Beats',t:'int',w:8}, missed:{h:'Missed',t:'int',w:8},
 rate_s_day:{h:'Rate (s/day, 10 min)',t:'num',w:19}, beat_s:{h:'Beat (s)',t:'num4',w:10},
 diff_ms:{h:'Tick−tock (ms)',t:'num',w:14}, spread_ms:{h:'Spread (ms)',t:'num',w:12},
 tick_db:{h:'Tick (dB over background)',t:'num1',w:23}, gain_s:{h:'Gained since found (s)',t:'num',w:21}};

function csvToXlsx(csv,sheetName,fname){
 const lines=csv.trim().split('\n');
 if(lines.length<2){toast('The log is empty, so there is nothing to export','alert');return false;}
 const head=lines[0].split(',');
 const cols=head.map(h=>XSPEC[h]||{h:h,t:'text',w:14});
 const rows=lines.slice(1).filter(l=>l.length>2).map(l=>{
  const c=l.split(',');
  return head.map((h,i)=>{
   const raw=(c[i]===undefined?'':c[i]).trim(), ty=cols[i].t;
   if(ty==='date'){const m=raw.match(/^(\d{4})-(\d{2})-(\d{2})$/);
     return m?_dser(+m[1],+m[2],+m[3]):raw;}
   if(ty==='time'){const m=raw.match(/^(\d{2}):(\d{2}):(\d{2})(?:\.(\d{1,3}))?$/);
     if(!m)return raw;
     const ms=m[4]?parseInt((m[4]+'00').slice(0,3),10):0;
     return ((+m[1])*3600+(+m[2])*60+(+m[3])+ms/1000)/86400;}
   if(ty==='num'||ty==='num4'||ty==='num1'||ty==='int'){
     const v=parseFloat(raw); return isNaN(v)?'':v;}
   return raw;});});
 const blob=new Blob([_xlsx(cols,rows,sheetName)],
   {type:'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet'});
 const a=document.createElement('a');
 a.href=URL.createObjectURL(blob); a.download=fname;
 document.body.appendChild(a); a.click();
 setTimeout(()=>{URL.revokeObjectURL(a.href);a.remove();},2000);
 return true;
}
function dlXlsx(kind){
 const K={chimes:['/api/log','Strikes','chimes.xlsx'],events:['/api/events/log','Chimes','chime-events.xlsx'],
          ticks:['/api/ticks/log','Clock rate','clock-rate.xlsx']}[kind];
 toast('Reading the log\u2026','down',true);
 fetch(K[0]).then(r=>r.ok?r.text():Promise.reject()).then(t=>{
   if(csvToXlsx(t,K[1],K[2]))toast('Workbook downloaded');
 }).catch(()=>toast('Export failed. Is the SD card in?','alert'));
}

// ---- strike log viewer ----
$('logLoad').onclick=async function(){
  this.disabled=true;txt('logInfo','loading\u2026');
  try{
    // tail: only the end of each file, so months of strikes don't have to load
    const L=(await (await fetch('/api/log?months=2&tail=16000')).text()).trim().split('\n'),H=L[0].split(',');
    if(H[0]!=='date'||L.length<2){
      txt('logInfo','');$('logTable').innerHTML='';
      const d=await getJ('/api/logstat').catch(()=>({why:''}));
      txt('logInfo','empty'+(d.why?': '+d.why:''));
    }else{
      const ix=k=>H.indexOf(k),rows=L.slice(1).filter(l=>l.length>2).slice(-250).reverse().map(l=>l.split(','));
      const sh=v=>v===''||v==null||isNaN(+v)?'':sgn(+v,1)+' s';
      $('logTable').innerHTML='<thead><tr><th>Date</th><th>Time</th><th>Strike</th><th>From the hour</th><th>Loudness</th><th>Pitch</th></tr></thead><tbody>'+
        rows.map(c=>'<tr>'+[c[ix('date')],c[ix('time')],c[ix('strike')],sh(c[ix('sec_from_hour')]),
          +c[ix('peak_db')]?(+c[ix('peak_db')]).toFixed(1)+' dB':'',+c[ix('pitch_hz')]>0?hzNote(+c[ix('pitch_hz')]):'']
          .map(v=>'<td>'+esc(v==null?'':v)+'</td>').join('')+'</tr>').join('')+'</tbody>';
      txt('logInfo','newest '+rows.length);
    }
    this.textContent='Refresh';
  }catch(e){txt('logInfo','could not load it');}
  this.disabled=false;
};

// ---- chimes (events) ----
const evMap=new Map();             // epoch ms -> event (since boot + from the card)
const evGone=new Set();            // epoch ms of events deleted from this page
let evOpen=null, evShown=12, histDone=false, histAll=false, delWait=false;
const evKey=e=>e.t*1000+(e.ms||0);
const evList=()=>[...evMap.values()].sort((a,b)=>evKey(b)-evKey(a));
function evRow(e,full){
  const now=e===evOpen, d=new Date(evKey(e)), k=evKey(e), on=e.rec&&e.rec===curRec;
  const info=[e.db>0?e.db.toFixed(0)+' dB':'',e.hz>0?hzNote(e.hz):'',full&&e.n>1?e.dur.toFixed(1)+' s':''].filter(Boolean).join(', ');
  const btn=now?'<span class="live"><i class="dot"></i></span>'
    :e.rec?'<button class="ib" data-rec="'+esc(e.rec)+'" aria-label="'+(on&&!player.paused?'Pause':'Play')+' the '+(e.t?hm(d):'')+' chime">'+ic(on&&!player.paused?'pause':'play')+'</button>'
          :'<button class="ib" disabled aria-label="Not recorded" title="Not recorded">'+ic('play')+'</button>';
  const tm=e.t?'<b>'+hm(d)+(full?'<small>:'+pad2(d.getSeconds())+'</small>':'')+'</b>':'<b>\u2014</b>';
  const day=now?'now':!e.t?'no time':d.toDateString()===devNow().toDateString()?'today':d.toLocaleDateString(undefined,{day:'numeric',month:'short'});
  let a='';
  if(full&&!now){
    if(e.rec)a+='<a class="ib" href="'+esc(getUrl(e.rec))+'&dl=1" aria-label="Download this recording" title="Download">'+ic('down')+'</a>';
    // Events from before the time was known can't be found on the card.
    if(e.t)a+='<button class="ib del" data-del="'+k+'" aria-label="Delete this chime" title="Delete">'+ic('bin')+'</button>';
  }
  return '<div class="ev'+(on?' on':'')+(e.gone?' gone':'')+'">'+btn+'<span>'+tm+(full&&!now&&e.t?'':'<small>'+day+'</small>')+'</span>'+
    '<span class="m"><b>'+plural(e.n,'strike')+'</b>'+info+'</span><span class="a">'+a+'</span></div>';
}
function renderEvents(){
  const l=evList(), open=evOpen?[evOpen]:[];
  put('latest',open.concat(l).slice(0,4).map(e=>evRow(e)).join('')||'<p class="note">None yet. They appear here as the clock strikes.</p>');
  let day=null,h=open.map(e=>evRow(e,1)).join('');
  const today=devNow().toDateString(), yest=new Date(devNow()-864e5).toDateString();
  for(const e of l.slice(0,evShown)){
    const s=e.t?new Date(evKey(e)).toDateString():'';
    if(s!==day){h+=(day===null?'':'</div>')+'<h3 class="dayh">'+(!s?'Before the time was known':s===today?'Today':s===yest?'Yesterday':dayStr(new Date(evKey(e))))+'</h3><div>';day=s;}
    h+=evRow(e,1);
  }
  put('list',day===null&&!h?'<p class="note">No chimes yet. They appear here as the clock strikes.</p>':h+(day===null?'':'</div>'));
  $('more').hidden=histAll&&evShown>=l.length;

  // the last 24 hours, one bar an hour. 5 minutes early still counts for the
  // coming hour, so a clock that runs fast doesn't put two chimes in one bar.
  const slot=ms=>Math.floor((ms-new Date(ms).getTimezoneOffset()*6e4+3e5)/36e5), end=slot(devNow().getTime());
  const by=Array.from({length:24},()=>[]);
  let nc=0,ns=0;
  for(const e of l){if(!e.t)continue;const i=23-(end-slot(evKey(e)));if(i<0||i>23)continue;by[i].push(e);nc++;ns+=e.n;}
  const top=Math.max(12,...by.map(b=>b.reduce((a,e)=>a+e.n,0))), hr=i=>((end-23+i)%24+24)%24;
  put('day',by.map((b,i)=>{
    const hh=pad2(hr(i))+':00'; if(!b.length)return '<button disabled aria-label="'+hh+', none heard"><i></i></button>';
    const n=b.reduce((a,e)=>a+e.n,0), best=b.reduce((a,e)=>e.n>a.n||(!a.rec&&e.rec)?e:a);
    const t=hh+', '+(b.length>1?b.length+' chimes, ':'')+plural(n,'strike');
    return '<button data-rec="'+esc(best.rec||'')+'"'+(best.rec&&best.rec===curRec?' class="on"':'')+' title="'+t+'" aria-label="Play '+t+'"><i style="height:'+(n/top*100).toFixed(1)+'%"></i></button>';
  }).join(''));
  put('hrs',by.map((_,i)=>'<span>'+(hr(i)%6||i>21?'':pad2(hr(i))+':00')+'</span>').join(''));
  txt('daySum',nc?plural(nc,'chime')+', '+plural(ns,'strike'):'none heard');
  thrVerdict();
}
function addHistory(t){
  const L=t.trim().split('\n'),H=L[0].split(','),ix=k=>H.indexOf(k);
  if(ix('epoch_ms')<0)return;
  for(const l of L.slice(1)){
    const c=l.split(','),k=+c[ix('epoch_ms')];
    if(!k||evGone.has(k)||evMap.has(k))continue;
    evMap.set(k,{t:Math.floor(k/1000),ms:k%1000,n:+c[ix('strikes')]||0,dur:+c[ix('duration_s')]||0,
      db:+c[ix('max_db')]||0,hz:+c[ix('pitch_hz')]||0,rec:(c[ix('recording')]||'').trim()});
  }
}
// The device remembers the last 16 chimes since it started; the rest of the
// last day comes from the end of the event log on the card.
function loadRecent(){
  histDone=true;
  fetch('/api/events/log?months=2&tail=12000').then(r=>r.ok?r.text():Promise.reject())
    .then(t=>{addHistory(t);renderEvents();paintTicks();}).catch(()=>{histDone=false;});
}
$('more').onclick=async function(){
  evShown+=24;
  if(!histAll&&evMap.size<evShown){
    this.disabled=true;txt('evInfo','Loading this month and last\u2026');
    try{
      const r=await fetch('/api/events/log?months=2'); if(!r.ok)throw 0;
      addHistory(await r.text());histAll=true;txt('evInfo','');
    }catch(e){txt('evInfo','Could not load older chimes. Is the SD card in?');}
    this.disabled=false;
  }
  renderEvents();
};
job('ev',async()=>{
  if(document.hidden&&!delWait)return;
  const d=await getJ('/api/events',8000);
  evOpen=d.open;
  for(const e of d.list) if(!evGone.has(evKey(e))) evMap.set(evKey(e),e);
  renderEvents();
  if(delWait&&!d.del){delWait=false;txt('evInfo',d.delMsg||'Deleted.');}
  const r=await getJ('/api/rec');
  recActive=!!r.active;
  txt('recMsg',recActive?'Recording '+r.path.split('/').pop()+', '+r.seconds.toFixed(0)+' s':
    (r.enabled?r.msg.charAt(0).toUpperCase()+r.msg.slice(1):'Recording is off')+(r.clips?'. '+plural(r.clips,'clip')+' since start-up':'')+
    (r.lostMs?'. '+r.lostMs+' ms of audio skipped (is the card too slow?)':'')+'.');
  if(pendingTest&&!recActive){play(pendingTest);testDone();}
},()=>recActive||evOpen||delWait?1500:view==='chimes'?5000:10000);
let recActive=false, pendingTest='';

function delEvent(k,btn){
  const e=evMap.get(k); if(!e) return;
  ask('Delete the '+hm(new Date(k))+' chime?',dayStr(new Date(k))+', '+plural(e.n,'strike')+'. Its lines in the logs'+(e.rec?' and its recording':'')+
    ' are deleted from the SD card, and the strike count goes down. This can\u2019t be undone.','Delete',async()=>{
    const fail=m=>{e.gone=false;txt('evInfo',m);renderEvents();};
    e.gone=true;txt('evInfo','Deleting\u2026');renderEvents();
    try{
      const j=await (await fetch('/api/events/delete?t='+e.t+'&ms='+(e.ms||0),{method:'POST'})).json();
      if(!j.ok){fail('Not deleted: '+j.msg+'.');return;}
      evMap.delete(k);evGone.add(k);         // a poll already on its way mustn't bring it back
      if(e.rec&&e.rec===curRec)closePlayer();
      renderEvents();
      if(j.card){delWait=true;txt('evInfo','Deleting from the SD card\u2026');setTimeout(()=>run('ev'),700);}
      else txt('evInfo','Removed from the list. There is no SD card, so nothing on a card was changed.');
    }catch(x){fail('Could not reach the device.');}
  });
}
const testBtn=$('recTest');
function testDone(msg){pendingTest='';testBtn.disabled=false;txt('recTestT','Record 10 s test');txt('evInfo',msg||'');}
testBtn.onclick=()=>{
  testBtn.disabled=true;
  fetch('/api/rec/test',{method:'POST'}).then(r=>r.json()).then(j=>{
    if(!j.ok){testDone('Could not record: '+j.err+'.');return;}
    pendingTest=j.path;txt('recTestT','Recording\u2026');txt('evInfo','It plays here when it is done.');
    setTimeout(()=>{if(pendingTest===j.path)testDone('The test clip did not finish. See the recording status above.');},75000);
    recActive=true;run('ev');
  }).catch(()=>testDone('Could not record.'));
};

// ---- player ----
const player=$('player');
let curRec='', seeking=false;
const mmss=s=>Math.floor(s/60)+':'+pad2(Math.floor(s%60));
function play(p){
  if(!p){toast('This chime was not recorded','alert');return;}
  if(p===curRec){player.paused?player.play().catch(playFail):player.pause();return;}
  curRec=p;player.src=getUrl(p);player.play().catch(playFail);
  txt('dSt','');$('dSeek').value=0;$('dock').hidden=false;
  playerTitle();renderEvents();
}
function playFail(e){if(e&&e.name==='AbortError')return;toast('Could not play this recording','alert');}
function playerTitle(){
  const m=curRec.match(/(\d{4})-(\d\d)-(\d\d)\/(\d\d)-(\d\d)-(\d\d)(_test)?/), dur=player.duration;
  txt('dT',m?(m[7]?'Test, ':'')+new Date(+m[1],m[2]-1,+m[3]).toLocaleDateString(undefined,{day:'numeric',month:'short'})+', '+m[4]+':'+m[5]:curRec.split('/').pop());
  txt('dTm',dur>0&&isFinite(dur)?mmss(player.currentTime)+' / '+mmss(dur):'');
}
function closePlayer(){player.pause();player.removeAttribute('src');curRec='';$('dock').hidden=true;}
$('dClose').onclick=()=>{closePlayer();renderEvents();};
$('dPlay').onclick=()=>play(curRec);
player.onplay=player.onpause=player.onended=()=>{
  if(!curRec)return;
  put('dPlay',ic(player.paused?'play':'pause'));$('dPlay').setAttribute('aria-label',player.paused?'Play':'Pause');renderEvents();
};
player.ontimeupdate=()=>{if(curRec&&!seeking&&player.duration>0)$('dSeek').value=player.currentTime/player.duration;playerTitle();};
$('dSeek').oninput=function(){seeking=true;};
$('dSeek').onchange=function(){seeking=false;if(player.duration>0)player.currentTime=this.value*player.duration;};
$('dLearn').onclick=async function(){
  if(!curRec)return;
  this.disabled=true;txt('dSt','Finding the first strike\u2026');
  try{
    const j=await (await fetch('/api/learn/clip?f='+encodeURIComponent(curRec),{method:'POST'})).json();
    if(!j.ok)txt('dSt','Could not learn it: '+j.msg+'.');
    else{
      learned=[j.f1,j.f2];showLearned();
      txt('dSt','Learned '+hzTxt(j.f1,j.f2)+' from the strike at '+j.at.toFixed(2)+' s.'+
        (tone.checked?' It is in use now.':' Turn on \u201cOnly this clock\u2019s pitch\u201d under Chimes to use it.'));
    }
  }catch(e){txt('dSt','Could not reach the device.');}
  this.disabled=false;
};

// ---- spectrum + spectrogram ----
const F_LO=50, DB_HI=100, SPEC_BARS=96;
let specTimer=0, specStop=0, specGen=0;
const hexRgb=h=>[1,3,5].map(i=>parseInt(h.substr(i,2),16));
function heat(v){                   // 0..1: plot background -> steel -> ink
  if(!HEAT){const a=hexRgb(C.sunk),b=hexRgb(C.steel);HEAT=[a,a.map((k,i)=>k+(b[i]-k)*.45),b,hexRgb(C.ink)];}
  v=Math.max(0,Math.min(1,v))*3;
  const i=Math.min(2,Math.floor(v)),t=v-i,a=HEAT[i],b=HEAT[i+1];
  return [a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t];
}
function drawSpec(d){
  const [x,w,h]=fit($('spec')); if(!w) return;
  const hi=d.sr/2, binHz=d.sr/d.n, fx=f=>Math.log(f/F_LO)/Math.log(hi/F_LO)*w, base=h-22, bw=w/SPEC_BARS;
  x.clearRect(0,0,w,h);
  x.strokeStyle=C.line;x.lineWidth=1;const Y=v=>base-Math.max(0,Math.min(1,v/DB_HI))*(base-8);
  for(let v=20;v<DB_HI;v+=20){x.beginPath();x.moveTo(0,Y(v));x.lineTo(w,Y(v));x.stroke();}
  x.fillStyle=C.steel;
  for(let i=0;i<SPEC_BARS;i++){          // each bar: the loudest bin it covers
    const a=Math.max(1,Math.floor(F_LO*Math.pow(hi/F_LO,i/SPEC_BARS)/binHz)), b=Math.min(d.db.length-1,Math.ceil(F_LO*Math.pow(hi/F_LO,(i+1)/SPEC_BARS)/binHz));
    let m=0;for(let k=a;k<=b;k++)if(d.db[k]>m)m=d.db[k];
    x.fillRect(i*bw+.5,Y(m),Math.max(1,bw-1.5),base-Y(m));
  }
  x.strokeStyle=C.bad;x.setLineDash([5,4]);
  for(const f of learned) if(f>F_LO&&f<hi){x.beginPath();x.moveTo(fx(f),0);x.lineTo(fx(f),base);x.stroke();}
  x.setLineDash([]);
  x.fillStyle=C.bad;let lx=-99;for(const f of learned) if(f>F_LO&&f<hi){const X=Math.min(fx(f)+5,w-26);if(X-lx>30){label(x,noteOf(f),X,14);lx=X;}}
  x.fillStyle=C.dim;
  for(const v of [40,80])label(x,v+' dB',6,Y(v)-4);
  x.textAlign='center';for(const f of [100,200,500,1000,2000]) if(f<hi)x.fillText(f>=1000?f/1000+' kHz':f+' Hz',fx(f),h-6);x.textAlign='start';
  // Spectrogram: scroll left, paint the new column at the right edge.
  const c=$('wf');fit(c);const g=c._x,W=c.width,H=c.height,cw=Math.max(2,Math.round(W/160));
  g.setTransform(1,0,0,1,0,0);
  if(wfClear||c._new){g.fillStyle=C.sunk;g.fillRect(0,0,W,H);wfClear=c._new=false;}
  g.drawImage(c,-cw,0);
  const img=g.createImageData(cw,H);
  for(let y=0;y<H;y++){
    const f=F_LO*Math.pow(hi/F_LO,(H-1-y)/(H-1)), k=Math.min(d.db.length-1,Math.max(1,Math.round(f/binHz))), q=heat((d.db[k]-12)/70);
    for(let i=0;i<cw;i++){const o=(y*cw+i)*4;img.data[o]=q[0];img.data[o+1]=q[1];img.data[o+2]=q[2];img.data[o+3]=255;}
  }
  g.putImageData(img,W-cw,0);
}
function specIdle(){                // placeholder until the first spectrum
  for(const [id,t] of [['spec','Press Listen to see what the microphone hears'],['wf','']]){
    const [x,w,h]=fit($(id));x.clearRect(0,0,w,h);x.fillStyle=C.dim;x.textAlign='center';x.fillText(t,w/2,h/2);x.textAlign='start';
  }
  wfClear=true;
}
// `gen` ties a polling loop to one press of Listen: Stop + Listen while a
// request is in flight must not leave two loops running.
async function specPoll(gen){
  if(!specOn||gen!==specGen)return;
  if(Date.now()>specStop){specToggle(false);return;}
  if(!document.hidden){
    try{
      const d=await getJ('/api/spectrum');
      if(d.ok&&gen===specGen){
        drawSpec(d);
        txt('specPk',d.peakHz>0?'Strongest: '+hzNote(d.peakHz)+', '+d.peakDb.toFixed(0)+' dB':'No clear note right now');
      }
    }catch(e){}
  }
  if(specOn&&gen===specGen)specTimer=setTimeout(()=>specPoll(gen),document.hidden?1000:250);
}
function specToggle(on){
  if(on===specOn&&on)return;
  specOn=on;specGen++;clearTimeout(specTimer);
  $('specGo').innerHTML=ic(on?'stop':'play')+(on?'Stop':'Listen');
  if(on){specStop=Date.now()+600000;specPoll(specGen);}
}
$('specGo').onclick=()=>specToggle(!specOn);

// ---- start over ----
function clearLocalData(){
  evMap.clear();evOpen=null;histDone=histAll=true;closePlayer();renderEvents();
  $('logTable').innerHTML='';txt('logInfo','');$('files').innerHTML='';
}
$('wipe').onclick=()=>ask('Delete all data?','Every strike log, chime, sound-level file, clock-tick log, the system log and all recordings on the SD card are deleted for good, and the strike count starts again. Settings, WiFi and the learned pitch stay. This can\u2019t be undone.','Delete all',async()=>{
  const b=$('wipe');b.disabled=true;txt('devInfo','Deleting\u2026');
  try{
    const j=await (await fetch('/api/data/clear',{method:'POST'})).json();
    if(!j.ok){txt('devInfo','Nothing deleted: '+j.msg+'.');b.disabled=false;return;}
    clearLocalData();
    if(!j.card){txt('devInfo','Strike count and chimes cleared. There is no SD card, so nothing on a card was deleted.');b.disabled=false;return;}
    wiping=true;run('sd');
  }catch(e){txt('devInfo','Could not reach the device.');b.disabled=false;}
});
$('reset').onclick=()=>ask('Forget the WiFi?','The device restarts and opens its own network, Clockerator-Setup. Logs and recordings stay.','Forget',()=>{
  fetch('/api/reset',{method:'POST'}).then(()=>{
    document.body.innerHTML='<div class="card" style="max-width:520px;margin:40px auto"><div class="hd"><h2>Restarting</h2></div><p>Join the <b>Clockerator-Setup</b> WiFi network, then open 192.168.4.1.</p></div>';
  }).catch(()=>toast('Could not reach the device','alert'));
});

// ---- clicks, help and navigation ----
document.addEventListener('click',e=>{
  const b=e.target.closest('[data-rec],[data-del],[data-x]'); if(!b)return;
  if(b.dataset.del)delEvent(+b.dataset.del,b);
  else if(b.dataset.x)dlXlsx(b.dataset.x);
  else play(b.dataset.rec);
});
$('help').onclick=function(){this.setAttribute('aria-pressed',document.body.classList.toggle('help'));};
function go(){
  const v=location.hash.slice(1),s=all('.view'),was=view;
  view=s.some(e=>e.dataset.v===v)?v:'overview';
  s.forEach(e=>e.hidden=e.dataset.v!==view);
  all('.rail a').forEach(a=>a.hash==='#'+view?a.setAttribute('aria-current','page'):a.removeAttribute('aria-current'));
  $('title').textContent=view[0].toUpperCase()+view.slice(1);
  if(view==='sound'){if(!specOn){specIdle();specToggle(true);}}else if(was==='sound'||specOn)specToggle(false);
  if(view==='device')devTime();
  if(view==='timing')drawBeats();
}
addEventListener('hashchange',()=>{go();scrollTo(0,0);poll();run('tick');run('mic');run('sd');});
addEventListener('resize',()=>{drawBeats();});

$('look').value=setLook();
$('dvAddr').textContent=location.host;
detChanged();renderEvents();go();clockTick();poll();
run('ev');run('tick');run('sd');run('mic');
requestAnimationFrame(frame);
</script>
</body></html>
)HTML";

#endif // WEBPAGES_H
