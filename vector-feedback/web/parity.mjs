// Replay the exact camera/control/tick sequence emitted by Jank in assets.jank.
import { readFile } from 'node:fs/promises';
import assert from 'node:assert/strict';
const {instance:{exports:m}}=await WebAssembly.instantiate(await readFile('target/web/model.wasm'),{env:{sin:Math.sin,cos:Math.cos}});
let actual=new Float64Array(m.memory.buffer,m.matrices(),78*9);
m.reset();
for(let n=0;n<32;n++)m.advance(1/60);
m.control(6,.3,-.2);m.control(5,-.1,.4);
for(let n=0;n<29;n++)m.advance(1/60);
actual=Array.from({length:m.depth()},(_,age)=>{
  const i=9*((m.origin()+age)%78);return Array.from(actual.slice(i,i+9));
}).flat();
const expected=JSON.parse(await readFile('target/web/witness.json','utf8')).flat();
assert.equal(actual.length,expected.length);
for(let n=0;n<expected.length;n++)assert.ok(Math.abs(actual[n]-expected[n])<1e-12,`matrix element ${n}: ${actual[n]} != ${expected[n]}`);
console.log('All 432 history matrix values match Jank');
