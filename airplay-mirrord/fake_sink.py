#!/usr/bin/env python3
"""Stand-in for nbt-aad's mirror input (host testing): accepts airplay-mirrord on 127.0.0.1:52791,
logs size messages, writes frames to OUT.h264 and audio (type 3, s16le 44.1 kHz stereo) to OUT.wav, one per session.
Check the result with: ffprobe OUT.h264 / ffplay OUT.h264, afplay OUT.wav"""
import socket, struct, sys, wave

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
        frames = audio = 0
        wav = wave.open(out.rsplit(".", 1)[0] + ".wav", "wb")
        wav.setnchannels(2); wav.setsampwidth(2); wav.setframerate(44100)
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
            elif typ == 3:
                wav.writeframes(payload)
                audio += len(payload) // 4
        c.close()
        wav.close()
        f.flush()
        print(f"fake_sink: session ended, {frames} frames, {audio / 44100:.1f} s audio", flush=True)
