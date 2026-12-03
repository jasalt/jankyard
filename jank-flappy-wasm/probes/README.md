# Host roots at the WasmGC / linear-memory boundary

From `jank-flappy-wasm/`, after `./build`, in the same Emscripten/collector environment (plus Binaryen 133 `wasm-as` on PATH and Node 24):

```sh
mkdir -p target/probes
em++ -m64 -O2 -fexceptions -I"$GC_SRC/include" -Itarget/runtime/include/cpp \
  probes/host-root.cpp target/obj/*.o "$GC_LIB" -sALLOW_MEMORY_GROWTH \
  -sSTACK_SIZE=4MB -sMODULARIZE -sENVIRONMENT=node -o target/probes/root.cjs
wasm-as --enable-gc --enable-reference-types probes/handle.wat -o target/probes/handle.wasm
node probes/host-root.cjs target/probes/root.cjs target/probes/handle.wasm
```

Expected finalizer counts: `2/2`, `1/2`, `1/2` before release; `3/3` after release in all three cases. A heap-growth warning during GC-disabled startup is expected. See the [diagnosis and limits](../../docs/upstream-issues/2026-12-03-jank-wasm-host-roots/).

## Compatibility checks

After `MEMORY=lowered ./build`, from the same directory:

```sh
mkdir -p target/probes
for kind in i32 i64; do
  printf '(module (memory %s 1))\n' "${kind/i32/}" >target/probes/$kind.wat
  wasm-as --enable-memory64 target/probes/$kind.wat -o target/probes/$kind.wasm
done
python3 probes/jsc-validate.py target/probes/{i32,i64}.wasm target/index-lowered.wasm
```

Linux JavaScriptCoreGTK 2.54.3: `True`, `False`, `True`. This tests validation only, not host imports, WebGL or gameplay. To test startup with a working graphical WebKitGTK environment, serve `target/`, start `WebKitWebDriver --port=4444` and run `python3 probes/webkit-menu.py http://localhost:4444 http://localhost:8000/index-lowered.html`. Our MiniBrowser 2.52.6/Xvfb attempt stopped at `Could not create default EGL display: EGL_BAD_PARAMETER`.
