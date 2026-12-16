// Independent mathematical reference model; does not execute compiled C/C++.
// Run with node sysmodule/tests/precision_bench.js.
function runPrecisionBench(){
 const clamp=(x,a,b)=>Math.max(a,Math.min(b,x)),T=5*Math.PI/180,D=Math.PI/180,TAU=2*Math.PI;
 let checks=0;const groups={};let group="";
 const check=(v,msg)=>{if(!v)throw Error(group+": "+msg);checks++;groups[group]=(groups[group]||0)+1};
 const close=(a,b,e=1e-9)=>Math.abs(a-b)<=e;
 function filter(f,stamp,dt,w,threshold,x,y,reverseThreshold=threshold*.5){
  if(f.valid&&stamp===f.stamp)return f.out;
  if(f.valid&&(stamp<f.stamp||stamp-f.stamp>50)){f.h=[];f.valid=false;}
  if(!Number.isFinite(dt)||dt<=0||dt>.05){f.h=[];f.valid=false;dt=.005;}
  dt=Math.max(dt,.0005);
  const n=Math.hypot(x,y),a=w<=0||threshold<=0?1:clamp((n-threshold*.5)/(threshold*.5),0,1);
  if(a>=1)f.h=[];
  else {
   if(f.valid&&n>reverseThreshold&&x*f.out[0]+y*f.out[1]<0)f.h=[];
   f.h.unshift([x,y,dt]);f.h=f.h.slice(0,400);
   let sx=0,sy=0,total=0;
   for(const [u,v,d] of f.h){if(total>=w)break;const z=Math.min(d,w-total);sx+=u*z;sy+=v*z;total+=z;}
   if(total>0){x=x*a+(1-a)*sx/total;y=y*a+(1-a)*sy/total;}
  }
  f.stamp=stamp;f.valid=true;return f.out=[x,y];
 }
 function cutoff(x,y,d){const n=Math.hypot(x,y);if(n<=d||n<=1e-9)return [0,0];const k=(n-d)/n;return [x*k,y*k];}
 function map(x,y,ad,buf,shape){const peak=Math.max(Math.abs(x),Math.abs(y));if(ad&&peak<.5)return [0,0];const n=ad&&shape?peak:Math.hypot(x,y);if(n<=1e-6)return [0,0];const floor=ad?Math.min(32600,ad+buf):0;const s=(floor+(32767-floor)*clamp(n/32767,0,1))/n;return [x*s,y*s];}
 function output(f,t,dt,x,y,opts={}){const {window=.020,noise=.015,gain=100000,ad=0,shape=1,buffer=0}=opts;
   const v=filter(f,t,dt,window,T,x*D,y*D,noise);const c=cutoff(...v,noise);return map(c[0]*gain,c[1]*gain,ad,buffer,shape);}
 group="units";for(let i=-1000;i<=1000;i++){const r=i/360;check(close(r*TAU*95000,i*Math.PI/180*95000,1e-6),"absolute gain");}
 group="step";let f={h:[]},v;
 for(let i=1;i<=4;i++)v=filter(f,i*5,.005,.020,T,2.5*D,0);
 v=filter(f,25,.005,.020,T,4.9*D,0);const stepDeg=v[0]/D;check(stepDeg<=4.9&&stepDeg>=2.5,"overshoot");
 const initial=v;for(let i=0;i<100;i++){v=filter(f,25,.005,.020,T,9*D,4*D);check(v===initial,"duplicate");}
 group="stop/reversal";v=filter(f,30,.005,.020,T,-4.9*D,0);check(v[0]<0&&v[1]===0,"reversal");
 let tail=[];for(let i=1;i<=4;i++){v=filter(f,30+i*5,.005,.020,T,0,0);tail.push(v[0]/D);}
 check(close(v[0],0),"20ms stop");
 group="noise and low rate";f={h:[]};for(let i=1;i<=80;i++){v=output(f,i*5,.005,i%2?.1:-.1,.05);check(v[0]===0&&v[1]===0,"rest noise");}
 for(let i=81;i<=100;i++)v=output(f,i*5,.005,1.5,0);
 check(v[0]>0&&v[1]===0,"slow turn");const slowValue=v[0];
 group="compensation";for(let shape=0;shape<2;shape++){check(map(0,0,10000,200,shape).every(x=>x===0),"zero");for(let a=0;a<360;a++){const rad=a*D;for(const r of [.1,1,100,3000,32767,100000]){const x=Math.cos(rad)*r,y=Math.sin(rad)*r,[u,w]=map(x,y,10000,0,shape);check(Math.max(Math.abs(u),Math.abs(w))<=32767+1e-8,"bounds");check(Math.abs(u*y-w*x)<1e-5+r*1e-8,"direction");const [nu,nv]=map(-x,-y,10000,0,shape);check(close(nu,-u)&&close(nv,-w),"symmetry");}}}
 group="irregular cadence/convex bounds";let rng=123456789;function rand(){rng=(Math.imul(rng,1664525)+1013904223)>>>0;return rng/4294967296;}
 f={h:[]};let t=0;for(let i=0;i<12000;i++){const ms=2+Math.floor(rand()*13);t+=ms;const x=(rand()-.5)*.4,y=(rand()-.5)*.4;const [u,w]=filter(f,t,ms/1000,.020,T,x,y);const bound=Math.max(Math.hypot(x,y),...f.h.map(a=>Math.hypot(a[0],a[1])));check(Number.isFinite(u)&&Number.isFinite(w),"finite");check(Math.hypot(u,w)<=bound+1e-10,"convex bound");}
 group="gap/duplicate/cadence";f={h:[]};let g={h:[]};t=0;
 for(let i=1;i<=300;i++){const ms=i%9===0?10:5;t+=ms;const x=2*Math.sin(i/15),y=Math.cos(i/20);
  const a=output(f,t,ms/1000,x,y),b=output(g,t,ms/1000,x,y);for(let j=0;j<5;j++)output(g,t,ms/1000,x,y);
  check(close(a[0],b[0])&&close(a[1],b[1]),"poll rate");}
 v=filter(f,t+100,.005,.020,T,.001,0);check(close(v[0],.001)&&f.h.length===1,"long gap");
 group="ZL/HID model";f={h:[]};v=output(f,5,.005,6,0,{noise:0,gain:100000});let z=output(f,5,.005,6,0,{noise:0,gain:50000});check(close(v[0],2*z[0]),"ZL ratio");
 const native={x:-900,y:800,left:[123,456],buttons:0x55aa};const game={...native,x:0,y:0};check(game.x===0&&game.y===0&&game.left===native.left&&game.buttons===native.buttons,"absolute zero");
 return {checks,groups,stepDeg,stopTailDeg:tail,slowValue,axisExample:map(3000,1,10000,0,1)};
}
console.log(JSON.stringify(runPrecisionBench(),null,2));
