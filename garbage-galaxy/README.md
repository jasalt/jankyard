# Garbage Galaxy

**Garbage Galaxy** is a planned neon arcade survival game and interactive GC
observatory for Jank on WebAssembly. Pilot a reclaimer drone, destroy
data-creatures, survive allocation storms and watch real collections reshape a
living memory city.

> Status: **playable vertical slice**. `./build` produces a self-contained
> `index.html` (lowered memory, ordinary between-frame collector) that runs
> from `file://`. No live deployment yet.

All gameplay and simulation will be AOT-compiled Jank using persistent maps,
vectors and runtime Vars. Rendering, browser input and telemetry sit at the
C++/JavaScript boundary. The visual effects will follow measured events rather
than simulate a fictional collector.

## Documents

- [`DESIGN.md`](DESIGN.md): game concept, collector ships, waves, bosses and
  visual direction.
- [`ARCHITECTURE.md`](ARCHITECTURE.md): proposed modules, browser driver,
  collector variants, telemetry, testing and deployment.
- [`TASKS.md`](TASKS.md): prioritized Markdown checklists and acceptance
  criteria.

## Initial playable scope

1. One neon arena with keyboard/mouse and touch controls.
2. A deterministic persistent-data particle/enemy simulation.
3. The shipping between-frame collector as the default build.
4. Spill stop-the-world and spill incremental as explicit comparison builds.
5. A **Monolith** boss that generates a large temporary world in one Jank call,
   with both monolithic and rooted multi-frame strategies.
6. A heap skyline, collection shockwaves, frame-time graph and raw JSON export.

The first milestone is a small, tested game using the existing unpatched
toolchain. Fancy rendering and additional collector modes follow that vertical
slice; they are not prerequisites for the first playable page.

## Ground rules

- The game logic must really run as Jank, not as a JavaScript simulator.
- Gameplay score and performance results are separate.
- GC visualizations are schematic effects triggered by real events; they do not
  claim per-object visibility into BDWGC.
- Incremental stopped phases, complete slice calls and whole-run time are
  labeled as different measurements.
- Expected crashes and corruption controls stay out of normal gameplay.
- Lowered memory is the browser default; native Memory64 is opt-in.
- Performance claims include browser, configuration and run counts.

The collector foundation and measured trade-offs are documented in the
[flappy-bird README](../jank-flappy-wasm/README.md#garbage-collection-what-is-rooted-and-why-it-is-safe),
the [collector notes](../vector-feedback/web/wasm/collector/README.md), and the
[long-frame allocation note](../vector-feedback/web/wasm/collector/long-frame-allocation.md).

## Build and test

Requires host jank with matching sources and installed headers, Emscripten,
the patched wasm64 BDWGC (`libgc.a`), curl, git, unzip and Node ≥ 22. The
toolchain paths are the same as `../jank-flappy-wasm`:

```sh
cp build.env.example build.env   # adjust paths
. ./build.env
./build                          # first run fetches the pins and compiles ~170 objects
node test.mjs /path/to/chromium  # keyboard/mouse gameplay + determinism
TOUCH=1 node test.mjs /path/to/chromium
node bench.mjs /path/to/chromium 3
```

No `EM_BINARYEN_ROOT` and no upstream jank checkout changes are needed. The
generated page and objects live under `target/` (ignored), except the final
self-contained `index.html` at the project root (also ignored).

### Collector ships

Stopwatch (`stopwatch.html`) and Phaser (`phaser.html`) link the same objects
with a patched Binaryen `--spill-pointers` pass, so BDWGC can collect during
jank code. They are opt-in:

```sh
./build-binaryen                                  # once, ~6 min, under target/binaryen
export EM_BINARYEN_ROOT=$PWD/target/binaryen/root
COLLECTOR=stopwatch ./build
COLLECTOR=phaser ./build
PAGE=stopwatch.html node test.mjs /path/to/chromium
PAGES=index.html,stopwatch.html,phaser.html node bench.mjs /path/to/chromium 3   # interleaved
PAGES=index.html,stopwatch.html,phaser.html ROUNDS=3 node monolith.mjs /path/to/chromium
```

## Controls

WASD/arrows move, mouse aims and fires (hold), Shift dashes, P pauses, Enter
starts/restarts, 1/2 trigger the Monolith (overcharge/partition) during play. Touch: a touch on the left half moves toward it, a touch on
the right half aims and fires toward it, a tap in the top-right corner pauses.

## Next task

**GG-020** in [`TASKS.md`](TASKS.md): native frame telemetry and the heap
skyline, then the collector comparison builds.
