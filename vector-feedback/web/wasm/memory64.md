# Can a wasm64 runtime load a Jank AOT module?

**Not with the pinned collector as shipped.** Tested in the Fedora 44 Lima guest on 2026-12-02, with Jank `15a4be957`, its BDWGC fork `327ef1f8`, Zig 0.16.0 (`sudo dnf install zig`), Emscripten 6.0.9 (`nix profile add nixpkgs#emscripten`) and Node 24.18.0. These are command-line memory64 tests in Node, not browser or WebGL tests. The website build is unchanged.

| Probe | Actual result |
| --- | --- |
| Zig freestanding wasm64 export returning `sizeof(void*)` | Node instantiated it; returned `8`. |
| `emcc -m64` C program printing `sizeof(void*)` | Linked with the Emscripten sysroot and ran in Node; printed `width=8`. |
| `em++ -m64` on `feedback.model`'s generated C++ | Emitted LLVM IR with triple `wasm64-unknown-emscripten` and external references including `jank_ns_intern_c`. Full object generation timed out at 150 s; no claim it cannot compile. |
| Minimal Jank `(ns probe) (defn answer [] 42)` | Host Jank emitted C++; `em++ -m64` produced a Wasm object. Linking the module initializer with the installed **host** static runtime left `_jank_fn`, `_jank_var_owned`, `var::bind_root` and others unresolved. This is not a target libjank. |
| Pinned BDWGC with `emcc -m64`, threads off | CMake configured, compilation failed: `64-bit WebAssembly is not yet supported`, `Bad pointer size`, and `sizeof(word) * 8 == CPP_WORDSZ` with `CPP_WORDSZ` set to 32. See [the target configuration](https://github.com/jank-lang/bdwgc/blob/327ef1f8c80a611b2f8b915850c8b2fd38e6595e/include/private/gcconfig.h#L2587-L2606). |
| Same collector, default wasm32, threads off | Built `libgc.a`; `GC_INIT`, `GC_malloc`, and `GC_gcollect` with an ordinary global root preserved its value (`42`) in Node. This does **not** test Jank's tagged roots or make Jank wasm32-compatible. |

## Reproduce the collector blocker independently

In a scratch directory with `emcc`, `emcmake`, CMake and Ninja on PATH:

```sh
export EM_CACHE="$PWD/emcache" # writable sysroot/cache for the Nix toolchain
git clone https://github.com/jank-lang/bdwgc.git gc
git -C gc checkout 327ef1f8c80a611b2f8b915850c8b2fd38e6595e
emcmake cmake -G Ninja -S gc -B gc64 -DCMAKE_C_FLAGS=-m64 \
  -Denable_threads=OFF -DBUILD_SHARED_LIBS=OFF
cmake --build gc64 --target gc
```

For the wasm32 control, use a fresh `-B gc32` and replace `-DCMAKE_C_FLAGS=-m64` with `-DCMAKE_C_FLAGS=-DPOINTER_MASK=0x0000FFFFFFFFFFFF` (the mask used by Jank). Build `gc`, then:

```sh
cat > smoke.c <<'EOF'
#include <gc.h>
#include <stdio.h>
static int *volatile root;
int main(void) {
  GC_INIT(); root=GC_malloc(sizeof *root); *root=42; GC_gcollect();
  printf("root=%d\n", *root); return *root!=42;
}
EOF
emcc -Igc/include smoke.c gc32/libgc.a -sENVIRONMENT=node -o smoke.cjs
node smoke.cjs
```

To repeat the wasm64 object probe, set `JANK` to the host executable and `INC` to its packaged header directory (`lib/jank/0.1/include` in the tested package):

```sh
printf '(ns probe)\n(defn answer [] 42)\n' >probe.jank
"$JANK" --target-dir "$PWD/aot" --module-path . --output-target cpp compile-module probe
em++ -m64 -std=c++20 -DIMMER_HAS_LIBGC=1 -DIMMER_TAGGED_NODE=0 -I"$INC" \
  -c "$(find aot -name probe.cpp -print -quit)" -o probe.o
```

**Follow-up:** the [wasm64 collector probe](collector/README.md) found an upstream patch that also works on the fork for explicitly rooted tagged references, and a remaining failure for optimized locals.

**Runtime milestone:** port or replace the collector and validate scanning of tagged roots in globals, heap and stack under wasm64. Removing the preprocessor guard is not such a port. Then build a target runtime, link its initialization and the module loader, invoke `answer`, force collection, and invoke it again. Neither SDK supplies that runtime; no Jank function ran in Node in these tests.
