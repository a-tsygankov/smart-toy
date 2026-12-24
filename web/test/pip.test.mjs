import {test} from 'node:test';
import assert from 'node:assert/strict';
import '../public/characters.js';
import '../public/pip.js';
const Pip=globalThis.PipRobot, C=globalThis.ToyCharacters;
const face=(p)=>['low','slant','star','size','smile','open','heart','tilt','wink','tear'].map(k=>p[k].toFixed(2)).join();
test('every mood has a face of its own, also while the toy speaks',()=>{
 for(const mode of ['idle','speaking']){
  const faces=['neutral','happy','excited','surprised','sad','curious','caring'].map(mood=>face(Pip.pose({time:1},{mode,mood,moodLevel:1,mouthOpen:.5})));
  assert.equal(new Set(faces).size,7,mode);
 }
 assert.ok(Pip.pose({time:1},{mode:'speaking',mood:'sad',mouthOpen:.5}).smile<0);
});
test('the mouth follows the voice, and moves by itself when the voice tells no loudness',()=>{
 const open=(mouthOpen,time=1)=>Pip.pose({time},{mode:'speaking',mouthOpen}).open;
 assert.equal(open(.2),.2);assert.equal(open(.9),.9);
 const own=[0,.1,.2,.3].map(t=>open(0,t));assert.ok(Math.max(...own)-Math.min(...own)>.1);
 assert.equal(Pip.pose({time:1},{mode:'idle',mouthOpen:.9}).open,0);
});
test('ears glow with the child\'s voice',()=>{
 const ears=hearLevel=>Pip.pose({time:1},{mode:'listening',hearLevel}).ears;
 assert.ok(ears(1)>ears(0)+.3);
});
test('all bits, movements and previews move finite parts; reduced motion holds still',()=>{
 const base=Pip.pose({time:1.1},{mode:'idle'});
 for(const bit of ['giggle','yawn','look_around','wiggle','sigh','startle','dizzy','double_blink'])
  assert.notDeepEqual(Pip.pose({time:1.1},{mode:'idle',bit,bitPhase:.31}),base,bit);
 for(let preview=0;preview<12;preview++)for(let movement=0;movement<9;movement++){
  for(const time of [0,.7,3.3])assert.ok(Object.values(Pip.pose({preview,movement,time})).every(Number.isFinite));
  const still=time=>Pip.pose({preview,movement,time,reduced:true});
  assert.deepEqual(still(1),still(2.3));
 }
});
test('draws in every state',()=>{
 globalThis.Path2D??=class{moveTo(){}lineTo(){}closePath(){}quadraticCurveTo(){}};
 const ctx=new Proxy({}, {get:(_,key)=>/Gradient/.test(key)?()=>({addColorStop(at,c){assert.ok(!/NaN/.test(c),c)}}):(...a)=>{for(const v of a)if(typeof v==='number')assert.ok(Number.isFinite(v),String(key))},set:()=>true});
 for(let preview=0;preview<12;preview++)for(let movement=0;movement<9;movement++){const pip=new Pip();for(let k=0;k<4;k++)pip.draw(ctx,640,{preview,movement,time:k*.4},k*400,{});}
});
test('moment tells what the toy does apart from how it feels',()=>{
 const m=C.moment({time:1},{mode:'speaking',mood:'happy',moodLevel:.5});
 assert.deepEqual([m.activity,m.mood,m.level],['speaking','happy',.5]);
 assert.equal(C.moment({time:1},{mode:'idle',songBeat:2}).activity,'singing');
 assert.equal(C.moment({time:1,preview:8},{mode:'speaking'}).activity,'idle');
});
