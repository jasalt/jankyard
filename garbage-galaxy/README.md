# Garbage Galaxy

**Garbage Galaxy** is a planned neon arcade survival game and interactive GC
observatory for Jank on WebAssembly. Pilot a reclaimer drone, destroy
data-creatures, survive allocation storms and watch real collections reshape a
living memory city.

> Status: **design only**. There is no executable or live demo yet.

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

## Next task

Start with **GG-010** in [`TASKS.md`](TASKS.md): bootstrap the full-runtime AOT
build and render an empty arena using the current default collector.
