// The page served by web.cpp. The browser scales the logo, so the clock only gets raw pixels
// (layout: see kit.h).
#pragma once
#include <Arduino.h>
static const char KIT_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Soccer Clock</title>
<style>
:root{color-scheme:dark}[hidden]{display:none!important}*{box-sizing:border-box}
body{margin:0 auto;max-width:460px;padding:20px 16px 40px;background:#0e1a14;color:#eef4ef;font:16px/1.5 system-ui,sans-serif}
h1{font-size:1.5rem;margin:0 0 12px}h2{font-size:1.05rem;margin:0 0 10px}
section{background:#17261e;border:1px solid #2b4236;border-radius:12px;padding:16px;margin:0 0 14px}
label{display:flex;justify-content:space-between;align-items:center;gap:12px;min-height:46px}
input[type=color]{width:84px;height:36px;padding:2px;background:none;border:1px solid #4a6656;border-radius:8px}
input[type=text],select{width:58%;padding:8px 10px;font:inherit;background:#0e1a14;color:inherit;border:1px solid #4a6656;border-radius:8px}
button,.file{display:block;width:100%;padding:12px;margin-top:10px;font:inherit;font-weight:600;text-align:center;border:0;border-radius:10px;background:#eef4ef;color:#10201a;cursor:pointer}
.file:focus-within,button:focus-visible{outline:3px solid #7fc}
.quiet{background:none;color:#eef4ef;border:1px solid #4a6656}
.file input{position:absolute;opacity:0;width:1px;height:1px}
#stage{display:flex;justify-content:center;gap:24px;align-items:center;background:#3a963a;border-radius:10px;padding:14px;margin-bottom:12px}
#kitstage{display:flex;justify-content:center;background:#3a963a;border-radius:10px;padding:10px;margin-bottom:8px}#man{width:140px;height:200px}
.row{display:flex;align-items:center;gap:10px;min-height:46px}.row label{flex:1;min-height:0}.row input[type=color]{width:60px;flex:none}
.sw{display:flex;gap:6px}.sw button{width:30px;height:30px;margin:0;padding:0;border:1px solid #9db5a6;border-radius:6px}.sw button[aria-pressed=true]{outline:3px solid #ffd97a}
canvas{image-rendering:pixelated}ul{margin:8px 0 0;padding-left:18px;font-size:.9rem}#msg{position:sticky;top:0;z-index:1;min-height:1.5em;margin:0;padding:6px 0;background:#0e1a14;color:#ffd97a}small{color:#a9beb1}
</style></head><body>
<h1>Soccer Clock</h1>
<p id="msg" role="status"></p>
<section><h2>Find your club</h2>
<label>Country <select id="land"></select></label>
<label>League <select id="league"></select></label>
<label>Club <select id="team"></select></label>
<form id="find"><label>Or search <input type="text" id="q" placeholder="Name of the club"></label><button class="quiet">Search</button></form>
<div id="hits"></div><small>Fills in everything below. Check it, then save. Not found? Fill it in yourself.</small></section>
<section><h2>Logo</h2>
<div id="stage"><canvas id="big" width="96" height="96"></canvas><canvas id="small" width="40" height="40"></canvas></div>
<label>Remove plain background <input type="checkbox" id="cut" checked></label>
<label class="file">Choose picture<input type="file" id="file" accept="image/*"></label>
<button id="send" hidden>Put it on the clock</button>
<button id="del" class="quiet" hidden>Remove logo</button>
<small>PNG, JPG or SVG. It is stored on the clock only.</small></section>
<form id="form"><section><h2>Kit</h2>
<div id="kitstage"><canvas id="man" width="28" height="40" role="img" aria-label="Player in the chosen kit"></canvas></div>
<datalist id="logocolours"></datalist>
<div class="row"><label for="shirt">Shirt</label><span class="sw" data-for="shirt" data-name="Shirt"></span><input type="color" id="shirt" name="shirt" list="logocolours"></div>
<div class="row"><label for="second">Second colour</label><span class="sw" data-for="second" data-name="Second colour"></span><input type="color" id="second" name="second" list="logocolours"></div>
<label>Pattern <select name="pattern"><option value="0">Plain<option value="1">Stripes<option value="2">Hoops<option value="3">Sleeves<option value="4">Halves</select></label>
<div class="row"><label for="shorts">Shorts</label><span class="sw" data-for="shorts" data-name="Shorts"></span><input type="color" id="shorts" name="shorts" list="logocolours"></div>
<div class="row"><label for="socks">Socks</label><span class="sw" data-for="socks" data-name="Socks"></span><input type="color" id="socks" name="socks" list="logocolours"></div>
<small id="swnote" hidden>The small squares are the main colours of the logo. Tap one to use it.</small></section>
<section><h2>Club</h2>
<label>Name <input type="text" name="name" maxlength="31"></label>
<label>Initials <input type="text" name="initials" maxlength="3"></label>
<small>The initials are shown on a shield when there is no logo.</small></section>
<section><h2>On the boards</h2>
<label>Results and next match <input type="checkbox" id="s1"></label>
<label>Top of the table <input type="checkbox" id="s2"></label>
<label>News <input type="checkbox" id="s4"></label>
<label>News about <input type="text" id="search" maxlength="47" list="names"></label><datalist id="names"></datalist>
<label>News from <select id="market"></select></label>
<small id="src"></small><ul id="now"></ul></section>
<button>Save</button></form>
<script>
const $=i=>document.getElementById(i),S=40,L=96,H={"X-Clock":"1"};let img=null,bytes=null;
const say=t=>$("msg").textContent=t;
async function call(u,o){const r=await fetch(u,o);if(!r.ok)throw Error(await r.text()||r.status);return r}
// The same drawing as drawPlayer() in match.cpp, player 10 standing still.
function player(){const f=$("form").elements,g=$("man").getContext("2d"),x=14,y=38,p=+f.pattern.value;
 const R=(a,b,w,h,k)=>{g.fillStyle=k;g.fillRect(a,b,w,h)},T=(a,b,c,d,t,k)=>{const n=Math.max(Math.abs(c-a),Math.abs(d-b))||1;
  for(let i=0;i<=n;i++)R(a+Math.trunc((c-a)*i/n)-(t>>1),b+Math.trunc((d-b)*i/n)-(t>>1),t,t,k)};
 const sh=f.shirt.value,se=f.second.value,skin="#facdaa",hair="#ebc35a",ink="#0f0f19";g.clearRect(0,0,28,40);
 for(const s of[-1,1]){const l=x+s*3;R(l-1,y-11,3,5,skin);R(l-1,y-7,3,5,f.socks.value);R(s>0?l-1:l-3,y-2,5,2,"#141419")}
 R(x-5,y-14,11,5,f.shorts.value);R(x,y-10,1,1,ink);R(x-6,y-25,13,12,sh);
 if(p==1)for(const i of[-4,0,4])R(x+i-1,y-25,2,12,se);if(p==2)for(const i of[0,1,2])R(x-6,y-23+i*4,13,2,se);
 if(p==4)R(x,y-25,7,12,se);if(p==0)R(x-6,y-14,13,1,se);R(x-2,y-25,5,1,se);if(p&&p!=3)R(x-4,y-23,9,7,sh);
 const L=h=>{const v=parseInt(h.slice(1),16);return((v>>16)*77+(v>>8&255)*150+(v&255)*29)>>8};
 const no=Math.abs(L(sh)-L(se))>70?se:L(sh)>120?"#141419":"#ffffff";
 [0x2C97,0x7B6F].forEach((d,k)=>{for(let i=0;i<15;i++)if(d>>14-i&1)R(x-3+k*4+i%3,y-22+(i/3|0),1,1,no)});
 R(x-4,y-32,9,7,skin);R(x-5,y-35,11,4,hair);R(x-5,y-32,1,3,hair);R(x+5,y-32,1,3,hair);R(x-2,y-30,2,2,ink);R(x+2,y-30,2,2,ink);
 for(const s of[-1,1]){const hx=x+s*10,hy=y-14,ex=(x+s*7+hx)>>1,ey=(y-23+hy)>>1;T(ex,ey,hx,hy,2,skin);T(x+s*7,y-23,ex,ey,3,p==3?se:sh)}
 for(const b of document.querySelectorAll(".sw button"))b.setAttribute("aria-pressed",b.value==f[b.parentNode.dataset.for].value)}
// Main colours of the logo: the most common ones that are clearly different from each other.
function logoColours(b){const m=new Map;let all=0;for(let i=S*S*3;b&&i<b.length;i+=3){if(b[i+2]<200)continue;all++;
  const v=b[i]<<8|b[i+1],c=[(v>>11)*255/31,(v>>5&63)*255/63,(v&31)*255/31],k=c.map(q=>q>>5).join();
  const e=m.get(k)||[0,0,0,0];e[0]++;c.forEach((q,j)=>e[j+1]+=q);m.set(k,e)}
 const out=[];for(const e of[...m.values()].sort((p,q)=>q[0]-p[0])){if(out.length==5||e[0]<all*.015)break;
  let c=e.slice(1).map(q=>Math.round(q/e[0]));if(Math.min(...c)>238)c=[255,255,255];if(Math.max(...c)<18)c=[0,0,0];
  // a rare colour halfway between two others is only a soft edge
  const edge=e[0]<all*.08&&out.some((p,i)=>out.some((q,j)=>{if(j<=i)return false;const d=q.map((v,n)=>v-p[n]),k=d.reduce((s,v,n)=>s+v*(c[n]-p[n]),0)/d.reduce((s,v)=>s+v*v,0);
   return k>0&&k<1&&Math.hypot(...c.map((v,n)=>v-p[n]-k*d[n]))<45}));
  if(!edge&&out.every(o=>Math.abs(o[0]-c[0])+Math.abs(o[1]-c[1])+Math.abs(o[2]-c[2])>100))out.push(c)}
 const hex=out.map(c=>"#"+c.map(q=>q.toString(16).padStart(2,"0")).join(""));
 $("logocolours").replaceChildren(...hex.map(h=>new Option(h)));$("swnote").hidden=!hex.length;
 for(const w of document.querySelectorAll(".sw"))w.replaceChildren(...hex.map(h=>{const b=document.createElement("button");b.type="button";b.value=h;
  b.style.background=h;b.setAttribute("aria-label",w.dataset.name+" "+h);b.onclick=()=>{$("form").elements[w.dataset.for].value=h;player()};return b}));player()}
function show(b){logoColours(b);[["small",S,0],["big",L,S*S*3]].forEach(([id,n,o])=>{
 const x=$(id).getContext("2d"),d=x.createImageData(n,n);
 for(let i=0;i<n*n;i++){const v=b[o+i*3]<<8|b[o+i*3+1];
  d.data[i*4]=(v>>11)*255/31;d.data[i*4+1]=(v>>5&63)*255/63;d.data[i*4+2]=(v&31)*255/31;d.data[i*4+3]=b[o+i*3+2]}
 x.putImageData(d,0,0)})}
function clearLogo(){logoColours(null);for(const id of["small","big"]){const c=$(id);c.getContext("2d").clearRect(0,0,c.width,c.height)}}
const M={"da-DK":"Denmark","en-GB":"United Kingdom","en-US":"United States","de-DE":"Germany","sv-SE":"Sweden","nb-NO":"Norway","es-ES":"Spain","it-IT":"Italy","fr-FR":"France","nl-NL":"Netherlands","pt-PT":"Portugal","pt-BR":"Brazil","pl-PL":"Poland","tr-TR":"Turkey","fi-FI":"Finland"};
let club={team:0,league:0},linked=null,lastName="";
const DB="https://www.thesportsdb.com/api/v1/json/123/",nm=()=>$("form").elements.name.value.trim();
function options(v){if(v&&!M[v])M[v]=v;$("market").replaceChildren(...Object.entries(M).map(([k,n])=>new Option(n,k)));$("market").value=v}
function loadClub(c){club=c;for(const b of[1,2,4])$("s"+b).checked=!!(c.show&b);$("search").value=c.search;options(c.market);source()}
function source(){$("src").textContent=!+club.team?"No club chosen from the search: only news, no results.":linked?"Results are for: "+linked.strTeam+" ("+linked.strLeague+")":"Results come from TheSportsDB."}
async function teams(q){const r=await fetch(DB+q);if(r.status==429)throw Error("too many searches, wait a minute");if(!r.ok)throw Error(r.status);
 return((await r.json()).teams||[]).filter(t=>t.strSport=="Soccer")}
const names=t=>[t.strTeam,...(t.strTeamAlternate||"").split(",")].map(s=>s.trim().toLowerCase());
const plain=s=>s.toLowerCase().replace(/\u00f8/g,"o").replace(/\u00e6/g,"ae").replace(/\u00df/g,"ss").normalize("NFD").replace(/[\u0300-\u036f]/g,"");
let menu=[];                                 // [country,[[league id,league,[[team id,team]]]]]
// The clubs in the menus (they need no internet) and the whole database, women's teams after the men's.
async function search(n){const q=plain(n),out=[];
 for(const[,ls]of menu)for(const[i,l,ts]of ls)for(const[t,name]of ts)if(plain(name).includes(q))out.push({idTeam:t,strTeam:name,idLeague:i,strLeague:l,local:1});
 let more=[];try{more=await teams("searchteams.php?t="+encodeURIComponent(n))}catch(e){if(!out.length)throw e}
 const rank=t=>(names(t).some(x=>plain(x)==q)?0:200)+(/women|kvinde|femen|ladies/i.test(t.strTeam)?400:0)+t.strTeam.length;
 return[...out,...more.filter(m=>!out.some(o=>o.idTeam==m.idTeam))].sort((a,b)=>rank(a)-rank(b))}
// Colours, badge and other names of a club from the menus.
// The free database refuses calls when it is busy (the browser then only says "Failed to fetch"): wait and try again.
let pauseS=15,turn=0;
async function patient(job,mine){for(let i=0;;i++){try{return await job()}catch(e){if(i==5)throw Error("the club database does not answer, try again in a few minutes");
 for(let s=pauseS;s>0;s--){if(mine!=turn)return null;say("The club database is busy. Trying again in "+s+" s...");await new Promise(w=>setTimeout(w,1000))}}
 if(mine!=turn)return null}}
async function full(t){if(!t.local)return t;const f=(await teams("lookupteam.php?id="+t.idTeam))[0];if(!f)throw Error("the database does not answer");return f}
function fill(id,list,first){$(id).replaceChildren(new Option(first,""),...list.map(([v,n])=>new Option(n,v)));$(id).disabled=!list.length}
const leagues=()=>(menu[$("land").value]||[0,[]])[1],clubs=()=>(leagues().find(l=>l[0]==$("league").value)||[0,0,[]])[2];
function menus(){fill("land",menu.map((m,i)=>[i,m[0]]),"Choose");fill("league",[],"Choose");fill("team",[],"Choose");
 menu.forEach((m,i)=>m[1].forEach(l=>{if(l[2].some(t=>t[0]==club.team)){$("land").value=i;fill("league",leagues(),"Choose");$("league").value=l[0];fill("team",clubs(),"Choose");$("team").value=club.team}}))}
function pick(list,then){$("hits").replaceChildren(...list.slice(0,8).map(x=>{const b=document.createElement("button");b.type="button";b.className="quiet";b.textContent=x.strTeam+" ("+(x.strLeague||"").replace(/^_/,"")+")";b.onclick=()=>then(x);return b}))}
function link(t){linked=t;club={...club,team:t?t.idTeam:0,league:t?t.idLeague:0};lastName=nm();source();menus()}
// The name was typed by hand: the results must follow it. False = the user has to choose first.
async function follow(){const n=nm();if(!n||n==lastName||linked&&names(linked).includes(n.toLowerCase()))return true;
 const list=await search(n),same=list.filter(t=>names(t).includes(n.toLowerCase())),hit=same.length==1?same[0]:list.length==1?list[0]:null;
 const news=t=>{if($("search").value==club.search)club.search=$("search").value=t?newsName(t):n};
 if(hit){const h=await full(hit).catch(()=>hit);news(h);link(h);return true}
 if(!list.length){if(!linked||!confirm("'"+n+"' was not found. Keep showing results for "+linked.strTeam+"?")){news(null);link(null)}lastName=n;return true}
 pick(list,async x=>{const t=await full(x).catch(()=>x);news(t);link(t);$("hits").replaceChildren();$("form").requestSubmit()});say("Which "+n+" is it? Choose below to save.");$("hits").scrollIntoView({block:"center"});return false}
async function boards(tries){try{const b=await(await call("/boards")).json();
 $("now").replaceChildren(...b.items.map(t=>{const l=document.createElement("li");l.textContent=t;return l}));
 if(!b.items.length&&tries>0)setTimeout(boards,3000,tries-1)}catch(e){}}
// The name the papers use: with several words, and like the club's own name if possible.
function newsName(t){const a=(t.strTeamAlternate||"").split(",").map(s=>s.trim()).filter(s=>s.includes(" "));
 const key=t.strTeam.toLowerCase().split(" ").filter(w=>w.length>3),like=a.filter(s=>key.some(w=>s.toLowerCase().includes(w)));
 $("names").replaceChildren(...[t.strTeam,...a].map(s=>new Option(s)));
 return like.sort((x,y)=>x.length-y.length)[0]||a[0]||t.strTeam}
async function choose(x){const mine=++turn,f=$("form").elements;let t;$("hits").replaceChildren();
 // name and results need no internet; colours and logo do
 f.name.value=x.strTeam;f.initials.value=x.strTeam.slice(0,3).toUpperCase();link(x);club.search=$("search").value=newsName(x);
 say("Looking up "+x.strTeam+"...");
 try{t=await patient(()=>full(x),mine)}catch(e){if(mine==turn)say(x.strTeam+" is chosen, but without colours and logo: "+e.message+". You can set them yourself and press Save.");return}
 if(!t||mine!=turn)return;
 const ok=c=>/^#[0-9a-f]{6}$/i.test(c||"");
 f.name.value=t.strTeam;link(t);f.initials.value=(t.strTeamShort||t.strTeam).slice(0,3).toUpperCase();
 if(ok(t.strColour1)){const a=t.strColour1.toLowerCase(),b=ok(t.strColour2)?t.strColour2.toLowerCase():"#ffffff";f.shirt.value=f.socks.value=a;f.second.value=f.shorts.value=b;f.pattern.value=0}player();
 club.search=$("search").value=newsName(t);
 const land=/^(England|Scotland|Wales|Northern Ireland)$/.test(t.strCountry)?"United Kingdom":t.strCountry,l=navigator.language||"",K=Object.keys(M);
 const m=K.find(k=>M[k]==land)||K.find(k=>k==l)||K.find(k=>k.slice(0,2)==l.slice(0,2));if(m)options(m);
 source();$("hits").replaceChildren();say("Getting the logo...");
 const file=(t.strBadge||"").split("/").pop();
 for(let i=0;file&&i<8;i++){if(mine!=turn)return;const r=await fetch("/badge?f="+encodeURIComponent(file)).catch(()=>0);
  if(mine!=turn)return;if(r&&r.ok){try{open(await r.blob(),()=>say(t.strTeam+" is filled in. Check the colours, then press Save."));return}catch(e){}}
  if(r&&r.status!=503)break;await new Promise(w=>setTimeout(w,2500))}
 say(t.strTeam+" is filled in, but there was no logo. Choose a picture yourself, or just press Save.")}
$("land").onchange=()=>{fill("league",leagues(),"Choose");fill("team",[],"Choose")};
$("league").onchange=()=>fill("team",clubs(),"Choose");
$("team").onchange=()=>{const o=$("team");if(o.value)choose({idTeam:o.value,strTeam:o.selectedOptions[0].text,idLeague:$("league").value,strLeague:$("league").selectedOptions[0].text,local:1})};
$("find").onsubmit=async e=>{e.preventDefault();const q=$("q").value.trim();
 if(!q){if($("team").value)$("team").onchange();else say("Choose your club in the menus, or write its name.");return}
 const mine=++turn;$("hits").replaceChildren();say("Searching...");try{
 const t=await patient(()=>search(q),mine);if(!t||mine!=turn)return;
 say(t.length?"Choose your club:":"No club found. Try the menus, or a shorter or the English name.");
 pick(t,choose)}
 catch(e){say("Could not search: "+e.message)}};
function load(k){for(const e of $("form").elements)if(e.name&&e.name in k)e.value=k[e.name];$("del").hidden=!k.logo;player()}
// Make the background see-through: flood from the edges over pixels like the corner.
function cut(d,w,h){const p=d.data,q=[],seen=new Uint8Array(w*h);
 if(p[3]<250)return;const r=p[0],g=p[1],b=p[2];
 const add=(x,y)=>{if(x<0||y<0||x>=w||y>=h)return;const i=y*w+x;if(seen[i])return;const j=i*4;
  if(Math.abs(p[j]-r)+Math.abs(p[j+1]-g)+Math.abs(p[j+2]-b)>60)return;seen[i]=1;q.push(i)};
 for(let x=0;x<w;x++){add(x,0);add(x,h-1)}for(let y=0;y<h;y++){add(0,y);add(w-1,y)}
 while(q.length){const i=q.pop(),x=i%w,y=(i-x)/w;p[i*4+3]=0;add(x+1,y);add(x-1,y);add(x,y+1);add(x,y-1)}}
function make(){const iw=img.naturalWidth||512,ih=img.naturalHeight||512,f=Math.min(1,768/Math.max(iw,ih));
 const w=Math.max(1,Math.round(iw*f)),h=Math.max(1,Math.round(ih*f));
 const c=document.createElement("canvas");c.width=w;c.height=h;
 const x=c.getContext("2d",{willReadFrequently:true});x.drawImage(img,0,0,w,h);
 const d=x.getImageData(0,0,w,h);if($("cut").checked){cut(d,w,h);x.putImageData(d,0,0)}
 let x0=w,y0=h,x1=-1,y1=-1;for(let y=0;y<h;y++)for(let a=0;a<w;a++)if(d.data[(y*w+a)*4+3]>16){
  if(a<x0)x0=a;if(a>x1)x1=a;if(y<y0)y0=y;if(y>y1)y1=y}
 if(x1<0)throw Error("Nothing left of the picture. Turn off 'Remove plain background'.");
 const cw=x1-x0+1,ch=y1-y0+1,out=new Uint8Array((S*S+L*L)*3);let o=0;
 for(const n of[S,L]){let src=c,sx=x0,sy=y0,sw=cw,sh=ch;const k=n/Math.max(cw,ch);
  let tw=Math.max(1,Math.round(cw*k)),th=Math.max(1,Math.round(ch*k));
  while(sw>tw*2&&sh>th*2){const m=document.createElement("canvas");m.width=Math.round(sw/2);m.height=Math.round(sh/2);
   m.getContext("2d").drawImage(src,sx,sy,sw,sh,0,0,m.width,m.height);src=m;sx=sy=0;sw=m.width;sh=m.height}
  const t=document.createElement("canvas");t.width=t.height=n;const y=t.getContext("2d");y.imageSmoothingQuality="high";
  y.drawImage(src,sx,sy,sw,sh,(n-tw)>>1,(n-th)>>1,tw,th);const e=y.getImageData(0,0,n,n).data;
  for(let i=0;i<n*n;i++){const v=e[i*4]>>3<<11|e[i*4+1]>>2<<5|e[i*4+2]>>3;out[o++]=v>>8;out[o++]=v&255;out[o++]=e[i*4+3]}}
 return out}
function preview(t){if(!img)return;try{bytes=make();show(bytes);$("send").hidden=false;say(typeof t=="string"?t:"This is how it will look.")}
 catch(e){bytes=null;$("send").hidden=true;say(e.message)}}
$("cut").onchange=preview;$("form").addEventListener("input",player);$("form").addEventListener("change",player);
function open(f,then){const i=new Image,u=URL.createObjectURL(f);
 i.onload=()=>{img=i;preview();URL.revokeObjectURL(u);if(then&&bytes)then()};i.onerror=()=>say("This file is not a picture the browser can open.");i.src=u}
$("file").onchange=()=>{const f=$("file").files[0];if(f)open(f)};
async function sendLogo(){const f=new FormData;f.append("logo",new Blob([bytes]),"logo.bin");
 await call("/logo",{method:"POST",headers:H,body:f});bytes=null;$("send").hidden=true;$("del").hidden=false}
$("send").onclick=async()=>{try{say("Sending...");await sendLogo();say("The logo is on the clock.")}
 catch(e){say("Could not send the logo: "+e.message)}};
$("del").onclick=async()=>{try{await call("/logo",{method:"DELETE",headers:H});clearLogo();$("del").hidden=true;say("Logo removed.")}
 catch(e){say("Could not remove the logo: "+e.message)}};
$("form").onsubmit=async e=>{e.preventDefault();turn++;say("Saving...");try{if(!await follow())return;const r=await call("/kit",{method:"POST",headers:H,body:new URLSearchParams(new FormData($("form")))});
 load(await r.json());if(bytes)await sendLogo();
 const c={team:club.team,league:club.league,show:[1,2,4].reduce((a,b)=>a+($("s"+b).checked?b:0),0),search:$("search").value.trim(),market:$("market").value};
 loadClub(await(await call("/club",{method:"POST",headers:H,body:new URLSearchParams(c)})).json());
 $("now").replaceChildren();setTimeout(boards,6000,12);say("Saved. The clock fetches the news in a moment.")}catch(e){say("Could not save: "+e.message)}};
(async()=>{try{const k=await(await call("/kit")).json();load(k);
 loadClub(await(await call("/club")).json());boards(3);lastName=nm();
 menu=await(await call("/clubs")).json();menus();
 if(+club.team)teams("lookupteam.php?id="+club.team).then(t=>{linked=t[0]||null;source()}).catch(()=>0);
 if(k.logo)show(new Uint8Array(await(await call("/logo")).arrayBuffer()))}catch(e){say("No contact with the clock: "+e.message)}})();
</script></body></html>)HTML";
