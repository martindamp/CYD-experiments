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
canvas{image-rendering:pixelated}#msg{min-height:1.5em;margin:0;color:#ffd97a}small{color:#a9beb1}
</style></head><body>
<h1>Soccer Clock</h1>
<p id="msg" role="status"></p>
<section><h2>Logo</h2>
<div id="stage"><canvas id="big" width="96" height="96"></canvas><canvas id="small" width="40" height="40"></canvas></div>
<label>Remove plain background <input type="checkbox" id="cut" checked></label>
<label class="file">Choose picture<input type="file" id="file" accept="image/*"></label>
<button id="send" hidden>Put it on the clock</button>
<button id="del" class="quiet" hidden>Remove logo</button>
<small>PNG, JPG or SVG. It is stored on the clock only.</small></section>
<form id="form"><section><h2>Kit</h2>
<label>Shirt <input type="color" name="shirt"></label>
<label>Second colour <input type="color" name="second"></label>
<label>Pattern <select name="pattern"><option value="0">Plain<option value="1">Stripes<option value="2">Hoops<option value="3">Sleeves<option value="4">Halves</select></label>
<label>Shorts <input type="color" name="shorts"></label>
<label>Socks <input type="color" name="socks"></label></section>
<section><h2>Club</h2>
<label>Name on the boards <input type="text" name="name" maxlength="31"></label>
<label>Initials <input type="text" name="initials" maxlength="3"></label>
<small>The initials are shown on a shield when there is no logo.</small></section>
<button>Save kit and club</button></form>
<script>
const $=i=>document.getElementById(i),S=40,L=96,H={"X-Clock":"1"};let img=null,bytes=null;
const say=t=>$("msg").textContent=t;
async function call(u,o){const r=await fetch(u,o);if(!r.ok)throw Error(await r.text()||r.status);return r}
function show(b){[["small",S,0],["big",L,S*S*3]].forEach(([id,n,o])=>{
 const x=$(id).getContext("2d"),d=x.createImageData(n,n);
 for(let i=0;i<n*n;i++){const v=b[o+i*3]<<8|b[o+i*3+1];
  d.data[i*4]=(v>>11)*255/31;d.data[i*4+1]=(v>>5&63)*255/63;d.data[i*4+2]=(v&31)*255/31;d.data[i*4+3]=b[o+i*3+2]}
 x.putImageData(d,0,0)})}
function clearLogo(){for(const id of["small","big"]){const c=$(id);c.getContext("2d").clearRect(0,0,c.width,c.height)}}
function load(k){for(const e of $("form").elements)if(e.name&&e.name in k)e.value=k[e.name];$("del").hidden=!k.logo}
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
function preview(){if(!img)return;try{bytes=make();show(bytes);$("send").hidden=false;say("This is how it will look.")}
 catch(e){bytes=null;$("send").hidden=true;say(e.message)}}
$("cut").onchange=preview;
$("file").onchange=()=>{const f=$("file").files[0];if(!f)return;const i=new Image,u=URL.createObjectURL(f);
 i.onload=()=>{img=i;preview();URL.revokeObjectURL(u)};i.onerror=()=>say("This file is not a picture the browser can open.");i.src=u};
$("send").onclick=async()=>{try{say("Sending...");const f=new FormData;f.append("logo",new Blob([bytes]),"logo.bin");
 await call("/logo",{method:"POST",headers:H,body:f});$("send").hidden=true;$("del").hidden=false;say("The logo is on the clock.")}
 catch(e){say("Could not send the logo: "+e.message)}};
$("del").onclick=async()=>{try{await call("/logo",{method:"DELETE",headers:H});clearLogo();$("del").hidden=true;say("Logo removed.")}
 catch(e){say("Could not remove the logo: "+e.message)}};
$("form").onsubmit=async e=>{e.preventDefault();try{const r=await call("/kit",{method:"POST",headers:H,body:new URLSearchParams(new FormData($("form")))});
 load(await r.json());say("Saved.")}catch(e){say("Could not save: "+e.message)}};
(async()=>{try{const k=await(await call("/kit")).json();load(k);
 if(k.logo)show(new Uint8Array(await(await call("/logo")).arrayBuffer()))}catch(e){say("No contact with the clock: "+e.message)}})();
</script></body></html>)HTML";
