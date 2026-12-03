# Garbage Galaxy — proposed architecture

## Status and constraints

This is a design, not an existing implementation. The first build should reuse
the pinned full-runtime approach from `jank-flappy-wasm`: host AOT Jank to C++,
Emscripten, the patched wasm64 BDWGC, raylib and a browser frame driver.

The upstream `jank/` checkout remains unmodified. The game has no upstream
byte-identity requirement, but its toolchain pins and local patches must be
explicit and reproducible.

## Layers

| Layer | Responsibility |
|---|---|
| Jank model | Persistent game state, seeded PRNG, entity updates, collisions, wave definitions and checksums |
| Jank browser driver | `init!`, one `frame!`, run configuration, reset and deterministic input application |
| C++ host | Jank static initialization, module registration, main-loop calls, collector policy and native telemetry |
| raylib / raygui | Window, drawing, shaders and immediate-mode debug controls |
| JavaScript shell | Canvas/input plumbing, telemetry display, JSON download and page-level mode selection |
| BDWGC | Linear-memory collection with static roots registered by the host |
| Test driver | Real CDP keyboard/mouse/touch input, deterministic autopilot, screenshots and raw-sample assertions |

No raw tagged Jank reference crosses into JavaScript. If JS-accessible object
handles become necessary, use the established rooted slot-table index plus
generation approach.

## Proposed source layout

```text
garbage-galaxy/
├── README.md
├── DESIGN.md
├── ARCHITECTURE.md
├── TASKS.md
├── build
├── main.cpp
├── shell.html
├── runtime-sources.txt
├── gen-core.jank
├── jank-wasm.patch
├── test.mjs
├── src/org/jank_lang/garbage_galaxy/
│   ├── model.jank       # state constructors, PRNG, checksum
│   ├── waves.jank       # enemy and boss scenario definitions
│   ├── simulation.jank  # deterministic step and collision/index rebuild
│   ├── render.jank      # raylib/raygui drawing from model state
│   └── web.jank         # init!, frame!, configuration and run lifecycle
└── target/              # ignored generated AOT, objects and pages
```

This layout is a starting point, not a requirement to create empty files up
front. Split namespaces when their responsibilities exist; keep the vertical
slice small.

## Jank interfaces

The browser driver should expose a small surface similar to:

```clojure
(init! config)
(frame!)                    ; exactly one simulation + render step
(start-run! config seed)
(request-reset! config)
(state-checksum)
```

The simulation should be as pure as practical:

```clojure
(step-model model input) ; => new persistent model
```

Raylib calls belong in input and render boundaries. Simulation must not depend
on wall-clock time; fixed steps plus a recorded seed make runs reproducible.

A rooted Var owns the current model. Static runtime data is registered with
`GC_add_roots`, as in the flappy-bird host. No collection occurs while ordinary
Jank frames are live unless the linked spill configuration provides scannable
locals.

## Frame flow

Default build:

```text
rAF callback
  -> sample host input
  -> Jank frame!: step persistent model, then draw
  -> update native frame metrics
  -> collect_if_needed() at the safe frame boundary
  -> publish telemetry snapshot
```

Rendering many entities must not require one JS call per entity. Jank calls
raylib directly through C++ interop. Render a representative particle sample if
necessary so the workload remains CPU/Jank/GC-bound rather than GPU-bound.

## Collector variants

Collector choice is link-time, not a mutable in-game switch. Each page starts a
fresh Jank instance; reset does not attempt unsupported runtime teardown and
reinitialization.

| Output | Configuration | Role |
|---|---|---|
| `index.html` | Lowered memory, between-frame full GC | Default and first playable build |
| `stopwatch.html` | Patched `--spill-pointers`, stop-the-world | Arbitrary-allocation collection comparison |
| `phaser.html` | Patched spill + default-VDB incremental | Short stopped-phase comparison |
| `incremental.html` | No-spill slices between frames | Laboratory negative/retention comparison |
| `gc-off.html` | Collection disabled, controlled memory cap | Allocation-ceiling probe |
| `index-native64.html` | Native Memory64 | Opt-in compatibility/performance probe |

The default build must not require `EM_BINARYEN_ROOT`. Spill pages use the
repository's documented patched Binaryen only when explicitly built:
`./build-binaryen` builds `wasm-opt` from Binaryen `ec93a4a` with
`../jank-flappy-wasm/probes/binaryen-spill-pointers-wasm64.patch` under
`target/binaryen` and prints the `EM_BINARYEN_ROOT` to export;
`COLLECTOR=stopwatch ./build` / `COLLECTOR=phaser ./build` then link the same
objects with `--spill-pointers`.

All variants run the same AOT game namespaces and seed/input stream. Build-time
configuration may select collector policy but must not alter simulation code or
gameplay scoring.

## Telemetry

Use a fixed-size native ring buffer, not an allocating Jank structure, for raw
frame samples. A snapshot export can be JSON generated on demand.

Proposed sample fields:

```text
run_id, frame, raf_timestamp, frame_ms, simulation_ms, render_ms,
gc_heap_bytes, gc_free_bytes, wasm_memory_bytes, allocated_total_bytes,
gc_no, event_kind, event_duration_ms, live_entity_count, score
```

Measurement rules:

- Default full collections are timed around the complete call.
- No-spill incremental mode times complete driver slice calls and counts cycles
  using `GC_get_gc_no()` transitions.
- Allocation-driven incremental collection exposes stopped phases through
  `GC_set_on_collection_event`; unexposed slices are not invented or estimated.
  Whole-run time is required for total-cost comparisons.
- Heap, native malloc and total wasm memory are different metrics and are not
  combined into a misleading single number.
- `performance.memory`, if used at all, is Chromium-only and optional.
- Telemetry itself must not print expected `[gc]` diagnostics to stderr in the
  normal test build.

## Build and caching

Initially copy the small build recipe and pinned dependency inputs from the
flappy-bird full-runtime project, then simplify for this game. Reuse cached
runtime objects where practical, but correctness and inspectable flags come
before build cleverness.

Required properties:

- `cmp`-style dependency/version checks where relevant;
- one command for the default page and one per explicit variant;
- no upstream checkout edits;
- no required server for the self-contained default page;
- source and generated files clearly separated under `target/`;
- ignored generated pages except any intentionally tracked release artifact.

## Testing and measurement

`test.mjs` should drive real browser input through CDP and also support a
seeded attract-mode run. Assertions include menu/start, movement, firing,
pause/resume, boss completion, reset, final checksum and no unexpected console
errors.

Performance comparisons:

1. Wait for host load below 2 for controlled local measurements.
2. Warm up before recording.
3. Interleave modes rather than measuring all of one and then all of another.
4. Report raw run count and ranges/medians, not just the best run.
5. Export the seed, configuration, browser, commit and raw samples.
6. Keep manual gameplay results separate from deterministic benchmark results.

Lowered memory and touch input are baseline requirements. Native Memory64,
real GPUs and non-Chromium browsers receive separate results rather than
inferred claims. Check for orphaned Chromium after automated runs.

## Risk isolation

Normal gameplay uses bounded workloads and a conservative memory cap. A
compute-only, low-memory ceiling build can demonstrate `bad_alloc` quickly.
Known-corrupt manual-VDB and unprotected exception cases are isolated expected
failures, never default gameplay.

A worker-based compute laboratory may be investigated later. A worker is not
required for the first game and must not be confused with enabling threads in
the Jank runtime.

## Delivery phases

1. **Vertical slice:** default collector, one arena, real Jank simulation and
   basic input/rendering.
2. **Observatory:** native telemetry, heap skyline, deterministic attract mode
   and JSON export.
3. **Collector fleet:** spill and incremental variants with identical workloads.
4. **Boss encounters:** Monolith and Archive, including chunked generation.
5. **Polish and compatibility:** visual effects, touch, Safari and performance
   hardening.
6. **Advanced laboratories:** native resources, exception roots and WasmGC host
   boundaries.
