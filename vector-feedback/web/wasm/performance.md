# Historical Wasm and Jank performance experiments

These measurements and commands refer to the **retired C/Canvas implementation at `cfcd04e`**, not the current AOT Jank browser artifact. Check out that revision to reproduce them.

Measured 2026-12-02 on the available Ryzen 7 PRO 7840U environment, with local Jank 0.1-alpha (`15a4be957`), Node 24.18.0 and Clang 21.1.8. Host Jank measurements are interpreter timings, not AOT. Wasm measurements call `advance(1/60)` from Node for 100,000 warmed ticks, three times, with the default 48-history depth. These are numerical kernel timings, **not end-to-end browser FPS**.

Reproduce the final measurements from `jankyard/vector-feedback`:

```sh
JANK=/path/to/jank CLANG=/path/to/clang web/build
"$JANK" --module-path src run web/wasm/benchmark.jank
node web/wasm/benchmark.mjs
node web/parity.mjs
node web/test.mjs /path/to/chromium
```

## Jank history representation

The original model used a vector of nine-element vectors. Every tick built a new vector history, performed generic vector multiplication and took/truncated sequences. The candidate uses one 78x9 double array, explicit scalar 3x3 multiplication, and a fixed-capacity circular history. No per-tick matrix or history-vector allocation is needed.

| Host Jank variant | ns/tick |
| --- | ---: |
| Original vector history | 738,000–904,000 |
| Fixed-capacity packed ring | 120,000–125,000 |

This is approximately **6–7x less model time** (83–87% reduction). It does not imply a 6–7x total application speedup: Qt drawing, Jank/C++ calls, browser Canvas and presentation have separate costs.

The Jank implementation is now `feedback.model/advance!`. Its mutability contract is documented in [../boundary.md](../boundary.md). `history` creates a value view for drawing/testing; a future native optimization could consume packed slices directly to avoid that conversion, but this was not included in the measured host kernel.

## Wasm experiments

The original Wasm mirror stored history in chronological order and walked backward each tick, writing `H * old[age-1]` into `history[age]`. The circular version rotates the origin and transforms each surviving matrix **in its existing slot**, then writes a fresh identity at the new origin. The logical matrix order remains unchanged.

| Wasm variant | ns/tick | Assessment |
| --- | ---: | --- |
| Original shifting history, `-O2` | 183,500–192,100 | Reference |
| Circular storage using current tail as capacity, `-O2` | 241,400–255,100 | Slower; rejected |
| Same layout, conditional instead of per-age modulo | 241,900–245,800 | Still slower; modulo was not the main cost |
| Original shifting history, `-O3` | 181,700–201,800 | Small/noisy difference |
| Fixed-capacity circular history, `-O3` | 172,400–184,800 | Chosen; roughly tied or modestly faster depending on run |
| Original shifting history, `-O3 -msimd128` | 208,700–216,800 | Clearly slower; rejected |

**Do not describe the ring as a guaranteed Wasm speedup.** Its measured range overlaps the simpler shift. It removes history movement and shares the fixed-capacity design with Jank without a material regression in these runs. `-O3` is retained; SIMD is not required, keeping the page compatible with browsers lacking Wasm SIMD.

Why the early ring lost performance: the small C kernel includes loop/index overhead and temporary matrix loads; removing a 48x9 copy does not automatically dominate them. Per-age modulo also costs work. The final version uses the constant 78-slot physical capacity and a single conditional wrap for each visited matrix, rather than a division/modulo for each age.

## Correctness findings during the experiment

These were not just benchmark changes:

1. Reusing a slot as identity without clearing all nine values left stale non-diagonal terms after wraparound. The identity slot is now fully written.
2. Propagating a newly transformed previous slot happens to agree while the camera stays fixed, but incorrectly repeats the new camera when it changes. The correct ring applies the camera to each old matrix in its rotated slot.
3. Using the current logical tail as physical capacity corrupts indexing after a mid-ring shrink. Physical capacity is now always 78; `tail` only limits logical count.
4. A mutable packed state must not be treated as an immutable snapshot. `history` provides a value snapshot and `initial` creates independent storage.

The independent Jank recurrence regression covers a 55-tick phase, a camera change and 70 further ticks, beyond multiple wraparounds. The browser parity witness covers 61 ticks with a mid-run camera change; all 432 values match within `1e-12`. Model tests also cover a mid-ring 48-to-38 resize. Native and offscreen captures still pass.

## Browser rendering and next candidates

The headless Chromium smoke test again reported **60.0 FPS** and produced a real nonempty canvas; pause, tail and reset passed. This is one local headless sample, not proof of mobile/high-DPR or hardware-browser performance. The HUD measures requestAnimationFrame/render frequency, while the simulation keeps a 60 Hz fixed step.

The Wasm simulation at roughly 0.18 ms/tick is not the obvious browser bottleneck. **Do not move all projection into Wasm merely to use more Wasm.** It would add exported buffers and API complexity while Canvas calls remain in JavaScript. Measure these stages separately first.

Candidates, in order of expected usefulness:

1. **Profile Canvas stroke time at the target DPR.** Full-screen high-DPR line coverage can dominate the tiny model kernel. Adapt backing resolution or quality independently of simulation depth if necessary.
2. **Try vertex generation in Wasm only after profiling.** A single packed output of clipped screen-space segments would avoid duplicate JS matrix/segment arithmetic. Retain one Wasm call to generate and one shared typed-array read per frame; do not add a call per segment. Compare total draw time, including the larger buffer.
3. **For a GPU path, upload generated line vertices to WebGL.** This can remove per-frame Canvas path work and is closer to the Jolt GPU architecture, but requires new joins, antialiasing and near-horizon clipping tests. It is not equivalent to Jolt's 48 distance fields per fragment and needs separate visual validation.
4. **Cache tint/decay tables where valid.** `pow(decay, age)` is fixed per age and can be generated once in Jank or at browser initialization. Do not quantize continuously varying time/tint until measuring shows trigonometry matters and checking the image.
5. **Generate lookup/static data in Jank.** This is the preferred way to move work toward Jank without pretending its runtime already supports Wasm. Any runtime formula change still requires a parity witness.

A build-time restricted numeric compiler from Jank to Wasm would reduce manual mirroring, but is not implemented. The current honest boundary and reasons for non-Jank components are in [../boundary.md](../boundary.md).
