// Compare actual AOT arities with the native feedback.model after a camera change.
import {readFile} from 'node:fs/promises';
import assert from 'node:assert/strict';
import createPlane from '../target/web/plane.cjs';
const m=await createPlane();
m._reset();
const base=Number(m._matrices())/8;
for(let n=0;n<32;n++)m._advance(1/60);
m._control(6,.3,-.2);m._control(5,-.1,.4);m._collect();
for(let n=0;n<29;n++)m._advance(1/60);
const actual=Array.from({length:m._depth()},(_,age)=>{
  const i=base+9*((m._origin()+age)%78);return Array.from(m.HEAPF64.slice(i,i+9));
}).flat();
const expected=JSON.parse(await readFile('target/web/witness.json','utf8')).flat();
assert.equal(actual.length,expected.length);
for(let n=0;n<expected.length;n++)assert.ok(Math.abs(actual[n]-expected[n])<1e-12,`matrix element ${n}: ${actual[n]} != ${expected[n]}`);
console.log(`All ${actual.length} AOT history values match native Jank after collection`);
