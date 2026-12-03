# When one frame allocates too much to wait for a frame boundary

The shipping flappy-bird build collects only between frames. This note explains
the workload that policy cannot handle, and the alternatives measured in this
repository.

Suppose one frame imports and indexes a large data set:

```clojure
(defn import-frame! []
  (let [records (read-records!)              ; millions of temporary maps
        indexed (into {} (map index-record) records)]
    (reset! app-db indexed)))                ; only 40 MB remains reachable
```

If reading and indexing produces 2 GB of temporary objects, the final 40 MB
does not help during the computation.

## Current between-frame collector

While Jank code runs, the collector is disabled because optimized wasm locals
can hold live references that BDWGC cannot scan:

```text
import-frame! starts
  -> temporary records and indexes accumulate
  -> no safe collection point inside the call
  -> the wasm memory limit can be reached before the call returns
  -> allocation fails, so the next between-frame collection never happens
```

Calling `GC_gcollect()` inside the call is not safe: it can reclaim objects
held only by those unscannable locals. Below the memory limit, the same
workload still causes a heap spike and leaves more memory for the next
collection.

## Collecting during the computation

The patched Binaryen `--spill-pointers` pass puts live pointer locals on the
scannable C stack, making collection at allocation points possible:

- **Stop-the-world** reclaims garbage during the computation, but a collection
  can stop it for tens or hundreds of milliseconds.
- **Default-VDB incremental** divides marking into allocation-time slices. It
  shortens stopped phases, but reclamation can lag behind allocation, so its
  peak heap is not necessarily lower than stop-the-world collection.

The allocation stress probe is a measured analogue of one long Jank call
(Node 24, lowered memory, n = 500,000):

| Collection during computation | Result | Peak heap | Maximum stopped phase |
|---|---|---:|---:|
| None, as in the current build until the call returns | Correct | 802 MiB | — |
| Stop-the-world | Correct | 315 MiB | 208–245 ms |
| Default-VDB incremental | Correct | 710 MiB | 1.9–2.1 ms |

Incremental marking still needs the stopped phase counted in the last column;
its other slices are not exposed by `GC_set_on_collection_event`.

Limits remain: collection happens only at allocations, so a non-allocating
loop cannot be interrupted; the spill pass over-retains some dead values;
arbitrary-point collection also needs thrown-value roots in general Jank code;
and the spill build requires a patched Binaryen.

## Usually simpler: divide the work across frames

If the computation can be suspended, process a bounded batch each frame and
store the continuation in a rooted Var or other GC-visible state. The normal
between-frame collector then remains safe. This keeps the smaller page, faster
startup and unpatched toolchain.

Spill-based collection is mainly for computations that cannot practically be
divided. Driving incremental slices between frames without spilling also
passed, but retained more memory without improving pauses; see the
[between-frame slice results](../../../../jank-flappy-wasm/probes/#between-frame-incremental-slices-without-spill).
