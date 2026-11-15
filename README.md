# airplay-mirrord

AirPlay **screen-mirroring** receiver for the BMW NBT Evo (iDrive 6) head unit, as in the Toyota GR Supra (J29),
QNX 6.5 on armv7le. It makes the car show up as **iDrive** in the iPhone's Control Center → Screen Mirroring, and
hands the phone's H.264 to [NBT-AAD](https://github.com/alabalag1/nbt-aad/tree/airplay-mirror) (branch
`airplay-mirror`), which shows it through the car's hardware decoder.

- Display only: AirPlay mirroring has no touch or knob channel back to the phone.
- Audio: the phone's AAC-ELD is decoded with FFmpeg's native AAC decoder (LGPL) and sent to NBT-AAD as PCM, which
  plays it through the car's browser audio source. Built only with `FFMPEG=` (see Build); without it audio is dropped.

This is a thin `main` around [UxPlay](https://github.com/FDH2/UxPlay)'s `lib/`, which does all the AirPlay work:
- service discovery, with its bundled mDNS responder
- RTSP, FairPlay and pairing
- decryption, and AVCC → Annex-B conversion

Status: works end to end on a Mac with an iPhone 16 Pro Max (964 frames of H.264 332x720 portrait, 0 decode
errors). Builds and links for QNX 6.5 armv7le. **Not yet run on the car.**

## How it fits together

```
iPhone ─Wi-Fi (the car's CarPlay hotspot)─► airplay-mirrord ─127.0.0.1:52791─► nbt-aad ─► screen
```

- NBT-AAD starts `/opt/aa/airplay-mirrord -n iDrive` itself if the file is there.
- The receiver drops the file descriptors it inherits from NBT-AAD, and exits when NBT-AAD goes away.
- All ports are dynamic and advertised over mDNS, so nothing clashes with the car's CarPlay. Only UDP 5353 has to
  be free, and NBT-AAD's `pfctl -d` opens the firewall.

Socket protocol, one TCP connection per mirroring session:

```
[u8 type][u32 BE payload length][payload]
type 1 = stream size: u16 BE width, u16 BE height (sent first, and again if the phone rotates)
type 2 = Annex-B access unit, SPS/PPS inline before IDR frames
type 3 = audio: PCM s16le, 44100 Hz, stereo interleaved (iPhone volume applied)
connection closed = mirroring stopped
```

## Usage

```
airplay-mirrord [-n name] [-s WxH] [-o host:port | -f file.h264] [-m aa:bb:cc:dd:ee:ff] [-v]
  -n  name shown in Screen Mirroring (default iDrive)
  -s  display size offered to the phone (default 1280x720)
  -o  where to send the video (default 127.0.0.1:52791, NBT-AAD's mirror input)
  -f  write raw H.264 to a file instead (testing)
  -m  device id / MAC (default 02:4e:42:54:41:44, fixed so the phone sees one device)
```

## Build

Dependencies, cloned next to the Makefile (they're git-ignored):

```
git clone https://github.com/FDH2/UxPlay.git UxPlay && git -C UxPlay checkout 534e2cc
git clone --depth 1 --branch 2.2.0 https://github.com/libimobiledevice/libplist.git libplist-2.2.0
git clone --depth 1 --branch openssl-3.5.9 https://github.com/openssl/openssl.git openssl-src
```

`534e2cc` is the UxPlay commit this was built and tested against.

### Host (macOS / Linux), for testing with an iPhone on the same Wi-Fi

```
make FFMPEG=$(brew --prefix ffmpeg)       # macOS: brew install libplist openssl ffmpeg
python3 fake_sink.py mirror.h264 &        # stands in for nbt-aad; audio goes to mirror.wav
./airplay-mirrord -n iDrive-test          # iPhone: Control Center → Screen Mirroring → iDrive-test
ffprobe mirror.h264
```

### QNX 6.5 armv7le (the car), in the QNX SDP 6.5.0 shell

1. **Static OpenSSL 3.5.** The car's own libcrypto is OpenSSL 1.0.1l, which is too old. Where Perl is available,
   inside `openssl-src`:
   ```
   ./Configure linux-armv4 no-asm no-shared no-async no-tests no-apps no-afalgeng
   make build_generated
   grep -E '^[A-Za-z0-9_./-]+\.(c|h): [A-Za-z0-9_./-]+\.in( |$)' Makefile | cut -d: -f1 | sort -u | xargs make
   make crypto/buildinf.h
   python3 ../qnx/openssl_bat.py C:\path\to\openssl-src
   ```
   Then in the SDP shell, inside `openssl-src`:
   ```
   ossl_build.bat
   ntoarmv7-ar rcs libcrypto.a @ossl_objs.lst
   ```
   That compiles 989 objects with plain `qcc` (0 failures).
2. **Receiver:**
   ```
   make qnx OPENSSL=openssl-src PLIST_SRC=libplist-2.2.0
   ```
   The flags were tested from a batch file; this exact `make` invocation hasn't been run yet.
3. **Audio (optional):** FFmpeg's AAC decoder is cross-built on the Mac, not in the SDP: `build-ffmpeg-qnx.sh`
   (project folder `third_party/`) runs FFmpeg 8.1.3's configure with clang as a QNX 6.5 compiler (`qnx-clang`: the
   SDP's headers and libraries, qcc's predefined macros, EABI softfp) and merges the objects into one
   `ffmpeg-aac.o` (Apple's `ar` can't index ELF). Then add `-DMIRROR_AUDIO -I<prefix>/include` when compiling
   `airplay_mirrord.c` and `<prefix>/lib/ffmpeg-aac.o` when linking (`make qnx ... FFMPEG=<prefix>`). Two shims:
   `static_assert` for QNX's pre-C11 `<assert.h>`, and the RTABI `__aeabi_memcpy`/`memclr` helpers clang emits.

The result needs only `libc.so.3`, `libm.so.2` and `libsocket.so.3`, which are already on the car.

QNX 6.5 / gcc 4.4.2 quirks this works around:
- `qcc` takes `-Wc,-std=gnu99` and `-Wc,-include,qnx/compat.h`, not the bare flags.
- libplist 2.3+ repeats a typedef, which pre-C11 gcc rejects, so it uses 2.2.0 (`-DPLIST_210` only).
- `qnx/endian.h` stands in for the missing `<endian.h>`.
- `qnx/compat.h` adds `TCP_KEEPINTVL` / `TCP_KEEPCNT` and a `__builtin_unreachable` fallback.
- OpenSSL 4.x headers use `deprecated("msg")`, which gcc 4.4 can't parse; 3.5 checks the gcc version.
- OpenSSL's AF_ALG engine is Linux-only (`no-afalgeng`).
- **Misaligned reads crash the car** (SIGBUS; found on the G30 on 2026-10-30, right after the first video packet).
  UxPlay's `byteutils.c` reads through cast pointers at arbitrary packet offsets, so `uxplay-fixes/byteutils.c`
  replaces it with `memcpy` reads. The Makefile builds it instead of UxPlay's. Test:
  `cc -fsanitize=alignment -fno-sanitize-recover=all -IUxPlay/lib tests/test_byteutils.c uxplay-fixes/byteutils.c`

## Install on the car

See the NBT-AAD branch for the full steps. In short:
1. **Back up first.**
2. **Test the receiver alone:** run `/tmp/airplay-mirrord -n iDrive -f /mnt/umassXXXX/mirror.h264` from the car
   shell, with the stock NBT-AAD running so `pfctl -d` has run. Mirror from the iPhone after joining the car's Wi-Fi
   and stopping CarPlay for this car. Then `ffprobe` the file.
3. **Full install:** copy it to `/opt/aa/airplay-mirrord`, `chmod 755`, and install NBT-AAD from the
   `airplay-mirror` branch.

## License

GPL-3.0-or-later (see `LICENSE`), because it links UxPlay's `lib/`. That includes:
- UxPlay's own code (GPLv3)
- playfair (GPLv3)
- RPiPlay / shairplay parts (LGPL-2.1+)
- llhttp (MIT)

NBT-AAD is a separate program under the PolyForm Noncommercial license. The two only talk over a local socket.
