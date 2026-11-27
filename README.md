# idrive-airplay-mirror

iPhone **screen mirroring** (AirPlay) on the BMW / Toyota **NBT Evo** head unit (iDrive 6, QNX 6.5). The car shows
up as **iDrive** in the iPhone's Control Center → Screen Mirroring; the phone's screen and sound play in the car,
next to Android Auto and CarPlay. iDrive gets an **iPhone Mirroring** entry under Media/Radio.

This is built **on top of [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)**, the native Android
Auto project by **nanaisu / Sq00ky**. Almost all of the code in `nbt-aad/` is theirs; this repo adds iPhone
mirroring to it and an AirPlay receiver next to it.

## What is in here

| Folder | What | License |
|---|---|---|
| [`nbt-aad/`](nbt-aad) | A full copy of NBT-AAD v1.9.120 (upstream `main`, `0a2bcaf`) with its history, plus 4 commits of ours (below) | PolyForm Noncommercial 1.0.0 (theirs) |
| [`airplay-mirrord/`](airplay-mirrord) | The AirPlay receiver: a small `main` around [UxPlay](https://github.com/FDH2/UxPlay)'s `lib/` (discovery, pairing, FairPlay, decryption), AAC-ELD audio via FFmpeg | GPL-3.0-or-later |
| [`car/`](car) | Installer, read-only check, and the mDNS wrapper the receiver runs under | GPL-3.0-or-later |

Our commits on top of NBT-AAD (`git log 0a2bcaf..HEAD -- nbt-aad`):
1. **The iDrive app never blocks iDrive's shared plugin threads** (fixes iDrive freezing with other plugins such as
   iDriveDeck's gauges). The same commit as
   [Sq00ky/Supra-iDrive6-Android-Auto#370](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/370).
2. **iPhone screen mirroring** with its own iDrive entry: mirror input on 127.0.0.1:52791, decoder rebuilt per stream
   size (rotation), the "iPhone Mirroring" page (rhmiapp-97-mirror; XML ids 600-623, texts 600/601).
3. **Mirroring audio** through the car's browser audio source, released after 2 s of silence.
4. **Controller input steps the picture aside**: any key, tilt or knob turn while the iPhone is mirrored shows iDrive;
   the page's "Show iPhone screen" brings the picture back.

To follow upstream: rebase these 4 commits onto its new `main` (branch `feature/iphone-mirroring-v1.9.120` of
[alabalag1/Supra-iDrive6-Android-Auto](https://github.com/alabalag1/Supra-iDrive6-Android-Auto)), then replace `nbt-aad/` here.

## How it works

```
iPhone ─Wi-Fi (the car's CarPlay hotspot)─► airplay-mirrord ─127.0.0.1:52791─► nbt-aad ─► hardware decoder ─► screen
```

NBT-AAD starts the receiver (`NBT_MIRROR_CMD`, default `/opt/aa/airplay-mirrord`) and owns the screen, the audio and
the iDrive app. The receiver does the AirPlay side and sends size / H.264 / PCM messages over the local socket
(protocol in [`airplay-mirrord/README.md`](airplay-mirrord/README.md)). Android Auto has priority: mirroring stops
when it connects.

## Status

Runs on a **BMW G30 NBT Evo** (firmware NBTevo_S19322l) with an iPhone, 2026-11:
picture, rotation, audio, iDrive entry, controller step-aside, CarPlay afterwards. All of that was tested on
NBT-AAD v1.9.78; the rebase onto v1.9.120 (2026-11-27) builds, but has not been tested in the car yet. Known limits:

- **Black bars at the sides.** iOS mirrors in the phone's own shape (landscape 1280x590, 2.17:1), whatever size is
  offered; the panel is 2.67:1. Cropping or stretching made it worse, so the whole picture is shown.
- **No touch or knob on the phone.** AirPlay mirroring has no input channel back to the iPhone.
- Picking Bluetooth audio on the iPhone ends mirroring.
- After mirroring, CarPlay needs NBT-AAD's **Settings → CarPlay compatibility** ticked (else CarPlay stays black).
- The radio may not resume by itself after you pause music on the iPhone.
- `car/` assumes a two-node unit (the HMI on `hu-omap`, as in the G30). The J29 Supra and other cars may differ.

## Build

Everything runs on the head unit as QNX 6.5 SP1 armv7le binaries, built with the **QNX SDP 6.5.0** (`qcc`; not
included, not redistributable).

- **nbt-aad and libNbtAad.so:** in `nbt-aad/milestone-7`, `make nbt-aad rhmiapp` in the SDP shell. Upstream's own
  build notes: [`nbt-aad/build.sh`](nbt-aad/build.sh), [`nbt-aad/install.md`](nbt-aad/install.md).
- **airplay-mirrord:** see [`airplay-mirrord/README.md`](airplay-mirrord/README.md) (UxPlay `534e2cc`, libplist 2.2.0,
  a static OpenSSL 3.5, optionally FFmpeg's AAC decoder from `airplay-mirrord/ffmpeg/build-ffmpeg-qnx.sh`).
- Host tests: `nbt-aad/milestone-7/tests` (Linux; `make check`).

## Install

You need SSH access to the head unit (see NBT-AAD's [`install.md`](nbt-aad/install.md)) and NBT-AAD's usual setup.
**Back up first.**

```
ssh -M -S ~/.ssh/car.sock -o ControlPersist=yes -o HostKeyAlgorithms=+ssh-rsa -m hmac-sha1 root@169.254.199.99
car/check.sh                 # read-only: what is installed now
car/install.sh <build dir>   # nbt-aad, airplay-mirrord, libNbtAad.so from <build dir>; backs up to /opt/aa/backup-<date>/
```

Then restart the head unit (hold the volume knob). `install.sh` was put together from the per-step scripts used on
the car; it has not been run as one piece yet. On the iPhone: join the car's CarPlay Wi-Fi (the iPhone Mirroring page
shows its name), then Control Center → Screen Mirroring → **iDrive**, then **Show iPhone screen** in iDrive.

`car/airplay-mirrord-wrap` keeps mDNS on the hotspot: the G30 routes all multicast over its internal network
(vlan73), so without it the iPhone sees "iDrive" but cannot connect. It assumes the hotspot address 172.16.224.1.

## Licenses and credits

- `nbt-aad/`: **PolyForm Noncommercial License 1.0.0** ([`nbt-aad/LICENSE.md`](nbt-aad/LICENSE.md)).
  Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto).
  Free of charge; selling it, or bundling it with anything sold, is not permitted.
- `airplay-mirrord/` and `car/`: **GPL-3.0-or-later** ([`airplay-mirrord/LICENSE`](airplay-mirrord/LICENSE)), because
  the receiver links UxPlay's `lib/` (UxPlay, playfair: GPLv3; RPiPlay / shairplay parts: LGPL-2.1+; llhttp: MIT).
  FFmpeg's AAC decoder is LGPL-2.1+.
- The two programs are separate: they only talk over a local socket.

No affiliation with BMW, Toyota or Apple. Use at your own risk: a broken head unit can only be reflashed by a dealer.
