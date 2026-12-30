// SPDX-License-Identifier: GPL-3.0-only
const $=id=>document.getElementById(id);
const initial='&title=MiaCode Web\n&artist=\n&first=0\n&lv_5=\n&inote_5=(120){4}<HS*1.5>1,3h[4:1],C,5-1[4:1],,,E\n';
$('src').value=initial;
const worker=new Worker(new URL('./worker.js',import.meta.url),{type:'module'});
let serial=0, rev=0, doc=null, slot=5, timer, t=0, playing=false, base=0, audio=new Audio(), audioUrl='', localName='maidata.txt';
const pending=new Map();
const msg=t=>$('messages').textContent=t;
function rpc(request){const seq=++serial; return new Promise((ok,no)=>{pending.set(seq,[ok,no]);worker.postMessage({seq,request});});}
worker.onmessage=({data:{seq,reply,error}})=>{const handlers=pending.get(seq);if(handlers){pending.delete(seq);if(error||reply?.error)handlers[1](new Error(error||reply.error));else handlers[0](reply);}};
worker.onerror=e=>{for(const [,no] of pending.values())no(Error(e.message));pending.clear();$('status').textContent='WASM 引擎未能启动';msg(e.message);};
async function parse(){const r=++rev,text=$('src').value;try{
 let res=await rpc({cmd:'parse',text,id:slot});
 if(r!==rev)return;
 if(res.ids.length&&!res.ids.includes(slot)){slot=res.ids[0];res=await rpc({cmd:'parse',text,id:slot});}
 if(r!==rev)return;doc=res;
 // Order by first visible second, so frame cost stays bounded on dense charts.
 doc.visible=doc.notes.map(m=>({m,a:m.s-1.25/Math.max(.1,Math.abs(m.hs||1)),b:Math.max(m.s,m.e)+.12})).sort((u,v)=>u.a-v.a);
 let latest=-Infinity;doc.prefixEnd=doc.visible.map(n=>(latest=Math.max(latest,n.b)));drawTimeline();
 $('diff').replaceChildren(...res.ids.map(id=>new Option(String(id),id,false,id===slot)));$('level').textContent=res.level||'PREVIEW';
 $('stats').textContent=res.notes.length+' 个物件 · '+res.errors+' 错误 · '+res.warnings+' 警告';
 $('status').textContent='WASM 已就绪 · '+(res.title||'未命名');
 msg(!res.ids.length?'未识别到 &inote_N= 难度字段':res.issues.map(i=>'L'+i.line+':'+i.col+'  '+i.message).join('\n')||'当前难度语法通过。');updateLimits();draw();
 }catch(e){if(r===rev){$('status').textContent='解析失败';msg(e.message);}}}
function pause(){if(playing)t=now();playing=false;audio.pause();$('play').textContent='播放';}
function now(){return !playing?t:audioUrl?audio.currentTime:(performance.now()-base)/1000;}
function updateLimits(){let len=Math.max(1,(doc?.seconds||0)+(doc?.first||0)+1);if(audioUrl&&Number.isFinite(audio.duration))len=Math.max(len,audio.duration);$('seek').max=len;}
function seek(v){t=Math.max(0,Math.min(Number($('seek').max),v));if(audioUrl&&Number.isFinite(audio.duration))audio.currentTime=Math.min(t,audio.duration);base=performance.now()-t*1000;draw();}
const overview=$('timeline'),og=overview.getContext('2d');
function drawTimeline(){og.clearRect(0,0,900,70);if(!doc)return;const len=Math.max(1,doc.seconds+doc.first+1);for(const n of doc.notes){const x=(n.s+doc.first)*900/len,y=n.touch?52:7+(n.lane-1)*6;og.fillStyle=n.break?'#ff9b65':n.paths.length?'#78c6ff':n.touch?'#9ae9d2':'#f5a1cb';og.fillRect(x,y,Math.max(2,(n.e-n.s)*900/len),4);}}
overview.onclick=e=>{if(doc)seek((e.clientX-overview.getBoundingClientRect().left)/overview.clientWidth*Math.max(1,doc.seconds+doc.first+1));};
const cv=$('ring'),g=cv.getContext('2d'),TAU=Math.PI*2;
function dot(x,y,r,c,fill=false){g.beginPath();g.arc(x,y,r,0,TAU);g.strokeStyle=c;g.lineWidth=3;g.stroke();if(fill){g.fillStyle=c;g.fill();}}
const polar=(lane,r)=>{const a=-Math.PI/2+TAU*((lane||1)-.5)/8;return [270+Math.cos(a)*r,270+Math.sin(a)*r]};
function draw(){
 const tm=now(), chartTime=tm-(doc?.first||0);g.clearRect(0,0,540,540);dot(270,270,240,'#424855');dot(270,270,140,'#252935');dot(270,270,40,'#222631');
 for(let i=1;i<=8;i++){const [x,y]=polar(i,240);dot(x,y,6,'#768090',true);const [a,b]=polar(i,259);g.fillStyle='#8d97a6';g.font='12px monospace';g.textAlign='center';g.fillText(i,a,b+4);}
 const visible=doc?.visible||[];let lo=0,hi=visible.length;while(lo<hi){const mid=(lo+hi)>>>1;if(doc.prefixEnd[mid]<chartTime)lo=mid+1;else hi=mid;}
 for(let k=lo;k<visible.length&&visible[k].a<=chartTime;k++){const {m}=visible[k];const lead=1.25/Math.max(.1,Math.abs(m.hs||1)),until=m.s-chartTime;if(until>lead||chartTime>Math.max(m.e,m.s)+.12)continue;
 const c=m.break?'#ff9b65':m.each?'#ffde83':m.touch?'#9ae9d2':m.paths.length?'#78c6ff':'#f5a1cb';
 if(m.paths.length){g.strokeStyle=c;g.lineWidth=4;g.globalAlpha=.62;for(const p of m.paths){g.beginPath();p.forEach(([x,y],i)=>i?g.lineTo(270+x,270+y):g.moveTo(270+x,270+y));g.stroke();}g.globalAlpha=1;}
 const rad=Math.max(16,Math.min(240,240*(1-until/lead)));
 const [x,y]=m.touch?[m.x,m.y]:polar(m.lane,rad);if(m.touch||m.hasHead!==false||!m.paths.length)dot(x,y,m.touch?Math.max(5,15*(1-Math.max(0,until)/lead)):10,c);
 if(m.e>m.s&&!m.paths.length&&!m.touch){const [ex,ey]=polar(m.lane,Math.max(16,Math.min(rad,240*(1-(m.e-chartTime)/lead))));g.strokeStyle=c;g.lineWidth=8;g.beginPath();g.moveTo(x,y);g.lineTo(ex,ey);g.stroke();}
 }
 $('seek').value=tm;$('clock').textContent=Math.floor(tm/60)+':'+(tm%60).toFixed(3).padStart(6,'0');
}
function frame(){if(playing){if(now()>=Number($('seek').max)){pause();seek(0);}else draw();}requestAnimationFrame(frame);}
$('src').oninput=()=>{++rev;clearTimeout(timer);timer=setTimeout(parse,200);};
$('diff').onchange=()=>{slot=Number($('diff').value);parse();};$('load').onclick=()=>$('file').click();$('audioPick').onclick=()=>$('af').click();
$('file').onchange=async()=>{const f=$('file').files[0];if(!f)return;pause();if(f.size>4*1024*1024){msg('谱面文件超过 4 MiB');return;}$('src').value=await f.text();localName=f.name;seek(0);await parse();$('file').value='';};
$('af').onchange=()=>{const f=$('af').files[0];if(!f)return;pause();if(audioUrl)URL.revokeObjectURL(audioUrl);audioUrl=URL.createObjectURL(f);audio.src=audioUrl;audio.onloadedmetadata=()=>{updateLimits();seek(t);};audio.onerror=()=>{msg('浏览器不支持该音频格式，请尝试 WAV 或 MP3。');URL.revokeObjectURL(audioUrl);audioUrl='';};$('audioPick').textContent=f.name;$('af').value='';};
audio.onended=()=>{pause();draw();};
$('save').onclick=()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([$('src').value],{type:'text/plain;charset=utf-8'}));a.download=localName;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),3000);};
$('normalize').onclick=async()=>{if(!doc?.ids.includes(slot))return;const text=$('src').value,r=rev;try{const v=await rpc({cmd:'normalize',text,id:slot});if(r===rev&&text===$('src').value){$('src').value=v.text;await parse();}}catch(e){msg(e.message);}};
$('muri').onclick=async()=>{if(!doc?.ids.includes(slot))return;const r=rev;try{const {issues}=await rpc({cmd:'muri',text:$('src').value,id:slot});if(r===rev)msg(issues.map(x=>x.time.toFixed(3)+'s L'+x.line+'  '+x.message).join('\n')||'未检出无理。');}catch(e){msg(e.message);}};
$('seek').oninput=()=>seek(Number($('seek').value));$('play').onclick=async()=>{if(playing){pause();return;}if(!doc)return;if(audioUrl){try{await audio.play();}catch(e){msg(e.message);return;}}base=performance.now()-t*1000;playing=true;$('play').textContent='暂停';};
parse();draw();requestAnimationFrame(frame);
