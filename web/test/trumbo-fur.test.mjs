import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import '../public/trumbo-fur.js';
const {Pace,COATS,STEPS,colours,has}=globalThis.TrumboFur;
// Feeds a steady time between pictures for some seconds; returns the clock.
function run(pace,ms,seconds,from=1000){let now=from;for(;now<from+seconds*1000;now+=ms)pace.tick(now);return now}
test('a device that keeps up keeps every layer and pixel',()=>{
 const pace=new Pace();run(pace,33.3,60);
 assert.equal(pace.step,0);assert.equal(pace.fps,30);assert.equal(pace.lost,false);
});
test('a slow device loses detail step by step, and only a hopeless one gives up',()=>{
 const slow=new Pace();run(slow,60,60);
 assert.equal(slow.step,STEPS.length-1);assert.equal(slow.lost,false);
 const hopeless=new Pace();run(hopeless,400,60);
 assert.equal(hopeless.lost,true);
 hopeless.reset();assert.equal(hopeless.step,0);assert.equal(hopeless.lost,false);
});
test('a single hiccup or a hidden page costs nothing',()=>{
 const pace=new Pace();let now=run(pace,33,5);
 now=run(pace,33,5,now+900);
 pace.pause();run(pace,33,5,now+60000);
 assert.equal(pace.step,0);
});
test('every furry material of the page has a coat, smooth skin has none',()=>{
 const page=readFileSync(new URL('../public/index.html',import.meta.url),'utf8');
 const material=page.match(/<select id="material">(.*?)<\/select>/s)[1];
 for(const [,value,name] of material.matchAll(/value="(\d)">([^<]+)/g))assert.equal(has(Number(value)),name!=='Smooth skin',name);
 for(const coat of Object.values(COATS))for(const [name,value] of Object.entries(coat))assert.ok(Number.isFinite(value),name);
});
test('long fur is the default and wears the fur lab colours',()=>{
 const app=readFileSync(new URL('../public/app.js',import.meta.url),'utf8');
 assert.match(app,/pref\("coat","1"\)/);
 const lab=readFileSync(new URL('../../bench/fur-lab/page/lab.js',import.meta.url),'utf8');
 const long=lab.match(/Long: \{(.*?)\}/)[1];
 for(const [,name,value] of long.matchAll(/(\w+): ([\d.]+)/g))assert.equal(COATS[1][name],Number(value),name);
 const {root,tip}=colours(new Float32Array(30).fill(.5),1);
 assert.ok(Math.abs(root[0]-0x32/255)<.01&&Math.abs(tip[2]-0xC2/255)<.01);
});
test('the desktop simulator wears the same coats',()=>{
 const header=readFileSync(new URL('../../toy/backends/shared/trumbo_coat.hpp',import.meta.url),'utf8');
 for(const [name,id] of [['plush',0],['longFur',1],['velvet',4],['shortFur',6]]){
  const numbers=header.match(new RegExp(`Coat ${name}\\{(.*?)\\}`))[1].split(',').map(parseFloat),c=COATS[id];
  assert.deepEqual(numbers,[c.length,c.density,c.thickness,c.taper,c.clump,c.curl,c.lean,c.layers,c.shine,c.glow,c.soft],name);
 }
});
test('tips are lighter than roots and every colour stays in range',()=>{
 const {root,tip}=colours(Float32Array.from({length:30},(_,i)=>i/29));
 assert.equal(root.length,36);assert.equal(tip.length,36);
 for(let i=0;i<6;++i)assert.ok(tip[i]>root[i]);
 for(const v of [...root,...tip])assert.ok(v>=0&&v<=1);
});
