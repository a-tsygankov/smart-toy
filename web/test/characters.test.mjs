import {test} from 'node:test';
import assert from 'node:assert/strict';
import '../public/characters.js';
const C=globalThis.ToyCharacters;
test('defaults to Trumbo, remembers valid choices and handles invalid storage',()=>{
 const data=new Map(); const storage={getItem:k=>data.get(k),setItem:(k,v)=>data.set(k,v)};
 assert.equal(C.load(storage),'trumbo');
 for(const id of C.ids){assert.equal(C.save(storage,id),id);assert.equal(C.load(storage),id)}
 assert.equal(C.save(storage,'unknown'),'trumbo');
 assert.deepEqual(C.ids,['plush','robot','trumbo','bubo']);
 for(const id of ['fox','owl','axolotl','piko','momo']){storage.setItem('toy.character.v1',id);assert.equal(C.load(storage),'trumbo');assert.equal(storage.getItem('toy.character.v1'),'trumbo');assert.equal(C.save(storage,id),'trumbo');}
 assert.equal(C.load({getItem(){throw Error('blocked')}}),'trumbo');
});
test('the disabled flat characters still draw across states and reduced motion',()=>{
 const ctx=new Proxy({}, {get(target,key){return key==='createRadialGradient'?()=>({addColorStop(){}}):()=>{}},set(){return true}});
 for(const id of ['fox','owl','axolotl'])for(const mode of ['idle','listening','thinking','speaking'])for(const reduced of [false,true])assert.doesNotThrow(()=>C.draw(ctx,240,240,id,5600,{mode},reduced));
});
