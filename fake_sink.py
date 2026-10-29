#!/usr/bin/env python3
"""Stand-in for nbt-aad's mirror input (host testing): accepts airplay-mirrord on 127.0.0.1:52791,
logs size messages, writes frames to OUT.h264. Check the result with: ffprobe OUT.h264 / ffplay OUT.h264"""
import socket, struct, sys

out = sys.argv[1] if len(sys.argv) > 1 else "mirror.h264"
srv = socket.socket()
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", 52791))
srv.listen(1)
print(f"fake_sink: listening on 127.0.0.1:52791, writing {out}", flush=True)


def read_all(c, n):
    b = b""
    while len(b) < n:
        chunk = c.recv(n - len(b))
        if not chunk:
            return None
        b += chunk
    return b


with open(out, "ab") as f:
    while True:
        c, _ = srv.accept()
        print("fake_sink: session started", flush=True)
        frames = 0
        while (hdr := read_all(c, 5)) is not None:
            typ, n = hdr[0], struct.unpack(">I", hdr[1:])[0]
            payload = read_all(c, n) if n else b""
            if payload is None:
                break
            if typ == 1:
                print("fake_sink: size %dx%d" % struct.unpack(">HH", payload[:4]), flush=True)
            elif typ == 2:
                f.write(payload)
                frames += 1
        c.close()
        f.flush()
        print(f"fake_sink: session ended, {frames} frames", flush=True)
