// Usage: node probes/host-root.cjs path/to/root.cjs path/to/handle.wasm
const assert = require('node:assert/strict');
const fs = require('node:fs');
const factory = require(require('node:path').resolve(process.argv[2]));

(async () => {
  const {instance} = await WebAssembly.instantiate(fs.readFileSync(process.argv[3]));
  const {wrap, unwrap} = instance.exports;
  for (const mode of [0, 1, 2]) {
    const m = await factory(); // fresh heap, never reused across cases
    const handle = wrap(m._make(mode));
    m._make(0); // unreachable control; also replaces transient allocation scratch
    const before = m._collect();
    assert.equal(before, mode === 0 ? 2 : 1);
    // The engine handle itself survives in *all* cases. Never dereference a
    // finalized object, or confuse an unrelated integer with a string ref.
    assert.equal(BigInt.asUintN(64, unwrap(handle)) >> 48n, 0xfffan);
    if (mode === 1) assert.equal(m._matches(unwrap(handle)), 1);
    m._release();
    m._make(0);
    assert.equal(m._collect(), 3);
    console.log(['engine handle only', 'explicit oref root', 'address-valued small integer'][mode],
                `finalized ${before}/2 before release, 3/3 after`);
  }
})().catch(err => { console.error(err); process.exitCode = 1; });
