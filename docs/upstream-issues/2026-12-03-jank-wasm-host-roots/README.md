# Embedding: object bits crossing the host boundary are neither roots nor precise handles

Local investigation/draft, not filed against jank or BDWGC. Tested jank `15a4be957`, Emscripten 6.0.9, patched jank BDWGC `327ef1f8`, single-threaded memory64, Node 24.18.0. This is a limitation of combining the two heaps, not evidence of a WebAssembly engine bug.

**Witness:** [`probes/`](../../../jank-flappy-wasm/probes/) links the game's compiled static runtime and collector. `jank_init_static` creates the runtime; `jank_string_create` allocates an actual persistent string. The probe installs a finalizer on its untagged allocation, returns the full signed wasm i64 via JS BigInt, and stores it in a real WasmGC `struct` in a second module. JS keeps the struct live until *after* collection. Each run uses a fresh module instance and an unreachable second string as a positive control. No byte of a finalized allocation is read.

| Registered linear-memory slot | Finalizers before clearing slot (of 2) | After clear + third unreachable allocation (of 3) |
|---|---:|---:|
| empty; only the engine handle holds the bits | 2 | 3 |
| actual tagged string `oref` | 1; retained value still compares equal via jank | 3 |
| `jank_integer_create(low48(string_ref))`, verified inline integer tag | 1 | 3 |

**Two distinct blockers.** In `jank/c_api.h`, `jank_object_ref` is `void *`, not a retaining foreign handle. An i64 in an engine-traced struct survives; its contents are not an edge into BDWGC's heap. Conversely BDWGC *over*-retains in the integer case: `runtime/oref.hpp` uses `0xfff9` for small ints and `0xfffa` for pointers; jank's `cmake/dependency/bdwgc.cmake` sets `POINTER_MASK=0x0000FFFFFFFFFFFF`. Stripping both prefixes makes the integer look like the object's address in a scanned slot. This is a constructed collision, **not** a measured game leak, and release is not generally guaranteed to cause prompt finalization with a conservative collector.

**Workaround demonstrated:** a registered `oref` slot owned by the embedding, explicitly cleared on release. For an asynchronous browser API, return an opaque index + generation and reject stale IDs on lookup; root each occupied slot in stable, scanned memory. Never hand a JS `Number` a tagged word, trust a caller-provided address, or rely on JS finalizers for timely release. The one-slot witness is not a production handle table. For this game the simpler approach is already used: the Var owns the state and JS gets scalar observations.

**Upstream opportunities:** specify host retain/release semantics or expose a rooted handle API. A tag-aware marker could reject inline integers *in known `oref` fields*; blindly rejecting all untagged words would lose raw pointers held by C++ and the persistent collections. Shadow roots only address locals, not this heap-edge precision problem. A WasmGC backend would need reference-typed fields/calls, not the current integer/pointer ABI. `make_box` in `runtime/oref.hpp` constructs C++ objects in BDWGC memory, `jank_box`/`jank_unbox` traffic in native pointers, and a persistent vector contains native immer nodes. A managed facade can call that runtime through handles; it does not migrate or trace those nodes. A whole managed runtime or shared cross-heap cycle collector has not been implemented or measured here.
