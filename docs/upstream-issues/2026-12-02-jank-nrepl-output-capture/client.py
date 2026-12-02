#!/usr/bin/env python3
"""Send one eval to the nREPL server in .nrepl-port and print every reply."""
import socket
import sys


def encode(x):
    if isinstance(x, int):
        return b"i%de" % x
    if isinstance(x, str):
        x = x.encode()
    if isinstance(x, bytes):
        return b"%d:%s" % (len(x), x)
    if isinstance(x, list):
        return b"l" + b"".join(encode(i) for i in x) + b"e"
    if isinstance(x, dict):
        return b"d" + b"".join(encode(k) + encode(v) for k, v in sorted(x.items())) + b"e"
    raise TypeError(x)


def decode(buf, i=0):
    c = buf[i:i + 1]
    if c == b"i":
        end = buf.index(b"e", i)
        return int(buf[i + 1:end]), end + 1
    if c in (b"l", b"d"):
        i += 1
        items = []
        while buf[i:i + 1] != b"e":
            item, i = decode(buf, i)
            items.append(item)
        if c == b"l":
            return items, i + 1
        return dict(zip(items[::2], items[1::2])), i + 1
    colon = buf.index(b":", i)
    n = int(buf[i:colon])
    return buf[colon + 1:colon + 1 + n].decode(), colon + 1 + n


port = int(open(".nrepl-port").read())
with socket.create_connection(("127.0.0.1", port)) as s:
    s.sendall(encode({"op": "eval", "code": sys.argv[1], "id": "1"}))
    buf = b""
    while True:
        chunk = s.recv(65536)
        if not chunk:
            break
        buf += chunk
        while buf:
            try:
                msg, used = decode(buf)
            except (ValueError, IndexError):
                break
            buf = buf[used:]
            shown = {k: v for k, v in msg.items() if k in ("out", "err", "value", "status")}
            print("reply:", shown)
            if "done" in msg.get("status", []):
                sys.exit(0)
