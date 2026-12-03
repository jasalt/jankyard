// Pass the two real wasm functions as imports, not JS numeric conversions.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const factory = require(require('node:path').resolve(process.argv[2]));
(async () => {
  const m = await factory();
  const bytes = fs.readFileSync(process.argv[3]);
  const {instance} = await WebAssembly.instantiate(bytes, {jank: {
    jank_integer_create: m._jank_integer_create, jank_to_integer: m._jank_to_integer,
  }});
  const {make, read} = instance.exports;
  const inputs = [-2147483648, -1, 0, 42, 2147483647];
  const managed = inputs.map(x => {
    assert.equal(BigInt.asUintN(64, m._jank_integer_create(BigInt(x))) >> 48n, 0xfff9n);
    return make(x);
  });
  m._make(0); // unreachable heap object: ensure the linear collector did work
  assert.equal(m._collect(), 1);
  global.gc(); // Node --expose-gc; managed structs are still reachable from JS
  assert.deepEqual(managed.map(read), inputs.map(BigInt));
  console.log('5 immediate Jank integers round-tripped across both collectors');
})().catch(err => { console.error(err); process.exitCode = 1; });
