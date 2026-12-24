import {test} from 'node:test';
import assert from 'node:assert/strict';
import '../public/bubo-fur.js';
const B=globalThis.BuboFur;
test('Bubo mesh has valid vertices, bone indices, palettes, solid and fur triangles',()=>{
 const m=B.geometry(),count=m.pos.length/4;
 assert.ok(count>0&&count<65536);
 assert.equal(m.nor.length,m.pos.length);assert.equal(m.tag.length,m.pos.length);
 assert.equal(m.palette().length,36);assert.equal(m.tips().length,36);
 for(const a of [m.solid,m.coat]){assert.equal(a.length%3,0);assert.ok(a.every(i=>i<count));}
 for(let i=0;i<m.tag.length;i+=4){assert.ok(m.tag[i]<m.bones);assert.ok(m.tag[i+1]<12);}
 assert.ok(m.coat.length<m.solid.length);
});
test('all preview/movement combinations produce finite matrices with and without reduced motion',()=>{
 const bones=B.geometry().bones;
 for(let preview=0;preview<12;preview++)for(let movement=0;movement<9;movement++)for(const reduced of [false,true])for(const time of [0,.37,1.1,3.9,5.15]){
  const v=B.pose({preview,movement,reduced,time}),m=new Float32Array(bones*12);
  B.matrices(m,v);assert.ok(m.every(Number.isFinite));assert.ok(v.eye>0);
 }
});
test('all live character bits affect pose at a representative phase',()=>{
 const view={time:1.1},base=B.pose(view,{mode:'idle'});
 for(const bit of ['giggle','yawn','look_around','wiggle','sigh','startle','dizzy','double_blink']){
  assert.notDeepEqual(B.pose(view,{mode:'idle',bit,bitPhase:.31}),base,bit);
 }
});
test('sleep, singing, jumping and peekaboo are distinctive',()=>{
 assert.ok(B.pose({preview:4,time:1}).eye<.4);
 assert.equal(B.pose({time:1},{songBeat:1}).kind,'singing');
 assert.ok(B.pose({movement:4,time:Math.PI/5}).lift>.3);
 assert.ok(B.pose({movement:8,time:1}).peek>0);
 assert.equal(B.pose({movement:4,reduced:true,time:1}).lift,0);
});

test('eyelids change aperture without deforming the iris and stay within mesh buffers',()=>{
 const m=B.geometry();B.eyelids(m,1);const before=m.pos.slice();B.eyelids(m,.03);
 const start=m.lidStart*4,end=(m.lidStart+m.lidCount)*4;
 assert.deepEqual(m.pos.slice(0,start),before.slice(0,start));assert.deepEqual(m.pos.slice(end),before.slice(end));
 assert.notDeepEqual(m.pos.slice(start,end),before.slice(start,end));
 assert.ok(m.nor.every(Number.isFinite));
});
