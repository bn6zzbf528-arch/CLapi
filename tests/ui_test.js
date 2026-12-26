// CLapi - prueft die Oberflaeche in Chromium mit einem nachgemachten Plugin und schreibt
// die Vergleichswerte tests/score_*.txt neu. Aufruf: node tests/ui_test.js (braucht playwright)
const {chromium}=require('playwright');const fs=require('fs');
(async()=>{
const b=await chromium.launch();const p=await b.newPage({viewport:{width:1180,height:1200}});
const errs=[];p.on('pageerror',e=>errs.push('PE '+e.message));
await p.addInitScript(()=>{window.__msgs=[];window.webkit={messageHandlers:{clapi:{postMessage:m=>window.__msgs.push(m)}}};});
await p.goto('file://'+require('path').resolve(__dirname,'../ui/index.html')+'');await p.waitForTimeout(300);console.log('quiet before load',await p.evaluate(()=>window.__msgs.map(m=>m.type).join()));await p.evaluate(()=>window.clapi.load(null));await p.waitForTimeout(300);
const last=t=>p.evaluate(t=>window.__msgs.filter(m=>m.type===t).slice(-1)[0]||null,t);
console.log('types',await p.evaluate(()=>[...new Set(window.__msgs.map(m=>m.type))]));
const sc=(await last('score')).text;console.log(sc.split('\n').map(l=>l.slice(0,60)).join('\n').slice(0,900));
const at=async(t,v)=>{const bb=await (await p.$('#cvAmp')).boundingBox();const r=await p.evaluate(([t,v])=>{const l=lanes.find(l=>l.kind==='amp');return [l.xOf(t),l.yOf(v)]},[t,v]);return [bb.x+r[0],bb.y+r[1]];};
const sel=()=>p.evaluate(()=>{const o=selObj();return JSON.stringify([S.amp.objs.length,o&&[o.type,o.s,o.e]])});
// 3/4-long volume cycle: edit in the second copy
await p.evaluate(()=>{$('#ampN').value=12;$('#ampUnit').value='1/16';$('#ampN').onchange();});
let [x,y]=await at(12+4.2,.2);await p.mouse.click(x,y);console.log('click in 2nd copy',await sel());
await p.waitForTimeout(400);[x,y]=await at(24+10.05,.9);await p.mouse.dblclick(x,y);console.log('insert in 3rd copy',await sel());
await p.waitForTimeout(400);[x,y]=await at(12+10.5,.1);await p.mouse.click(x,y);await p.waitForTimeout(400);
await p.mouse.move(x,y);await p.mouse.down();const q=await at(12+7.5,.1);await p.mouse.move(q[0],q[1],{steps:5});await p.mouse.up();console.log('dragged in 2nd copy',await sel());
console.log('info',await p.$eval('#realign',e=>e.textContent));
await p.waitForTimeout(200);console.log('state msg',(await last('state')).text.length);
// undo sends again
const n0=await p.evaluate(()=>window.__msgs.filter(m=>m.type==='score').length);await p.click('#undo');await p.waitForTimeout(150);
console.log('undo resent',await p.evaluate(n=>window.__msgs.filter(m=>m.type==='score').length>n,n0));
// host playing: page follows
await p.evaluate(()=>window.clapi.tick(130.5,1,128,7));await p.waitForTimeout(60);
console.log('follow',await p.evaluate(()=>[S.view.start,S.bpm,$('#play').textContent,$('#sent').textContent]));
await p.screenshot({path:require('os').tmpdir()+'/clapi-ui.png'});
await p.evaluate(()=>window.clapi.tick(0,0,128,7));
// fixtures: default project, and a harder one
const fix=async(name,prep)=>{const r=await p.evaluate(prep=>{S=defaultState();S.bpm=120;rebuildAll();S.bpm=120;(0,eval)(prep);changed(false);
  const out=[scoreText()];const pts=[];for(let i=0;i<400;i++){const t=i*0.7319+0.013;pts.push([t,sumAt(t),ampAt(t)].map(v=>v.toFixed(6)).join(' '));}
  return out[0]+'\n#check\n'+pts.join('\n')+'\n';},prep);fs.writeFileSync(__dirname+'/'+name,r);};
await fix('score_default.txt','0');
await fix('score_odd.txt',"S.amp.n=7;S.amp.unit='1/8T';S.layers[1].unit='1/16T';resizeLayer(S.layers[1],5,'1/16T');S.sum.glide=0;S.out.fmt='mpe';S.amp.smD=.25");
await fix('score_drums.txt',"S.out.what='drums'");
{const st=(await last('state'));const before=await p.evaluate(()=>{S=defaultState();S.layers[0].name='Müller "x"';S.amp.n=3;rebuildAll();const a=scoreText(),t=serialize();S=defaultState();rebuildAll();window.clapi.load(t);return a===scoreText()&&S.layers[0].name;});console.log('save/load identical',before);}
console.log(errs.join('\n')||'no errors');await b.close();})();
