"""Validate emitted binaries with system JavaScriptCoreGTK, no DOM or GPU needed."""
import ctypes as c
import sys
from pathlib import Path

jsc = c.CDLL('libjavascriptcoregtk-4.1.so.0')
p = c.c_void_p


def api(name, result, *args):
    f = getattr(jsc, name)
    f.restype, f.argtypes = result, args
    return f


ctx = api('JSGlobalContextCreate', p, p)(None)
string = api('JSStringCreateWithUTF8CString', p, c.c_char_p)
evaluate = api('JSEvaluateScript', p, p, p, p, p, c.c_int, c.POINTER(p))
boolean = api('JSValueToBoolean', c.c_bool, p, p)
for path in sys.argv[1:]:
    # Use hex rather than atob (a browser API, not an ECMAScript builtin).
    data = Path(path).read_bytes().hex()
    expr = f"WebAssembly.validate(Uint8Array.from('{data}'.match(/../g), x => parseInt(x,16)))"
    script = string(expr.encode())
    exc = p()
    value = evaluate(ctx, script, None, None, 1, c.byref(exc))
    if exc.value:
        sys.exit(f'{path}: exception evaluating validator')
    print(path, boolean(ctx, value))
    api('JSStringRelease', None, p)(script)
api('JSGlobalContextRelease', None, p)(ctx)
