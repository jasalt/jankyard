import { readFile } from 'node:fs/promises';
import { performance } from 'node:perf_hooks';

const { instance: { exports: m } } = await WebAssembly.instantiate(
  await readFile('target/web/model.wasm'), { env: { cos: Math.cos, sin: Math.sin } });
for (let run=0;run<3;run++) {
  m.reset();
  for (let n=0;n<10000;n++) m.advance(1/60);
  const start=performance.now();
  for (let n=0;n<100000;n++) m.advance(1/60);
  console.log(`Wasm ns/tick: ${((performance.now()-start)*10000).toFixed(0)}`);
}
