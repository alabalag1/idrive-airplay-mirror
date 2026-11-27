#!/bin/zsh
# FFmpeg's native AAC decoder (LGPL, AAC-ELD for AirPlay mirroring audio) for airplay-mirrord.
#   ./build-ffmpeg-qnx.sh       QNX 6.5 armv7le, cross-built on the Mac with clang (qnx-clang, QNX headers/libs from the
#                               SDP in qnx650/) -> ffmpeg-qnx/{include,lib/ffmpeg-aac.o}: one relocatable object that
#                               qcc links in the VM (make qnx FFMPEG=.../ffmpeg-qnx). Apple's ar can't index ELF, hence -r.
#   ./build-ffmpeg-qnx.sh mac   the same configuration for the Mac -> ffmpeg-mac/ (make FFMPEG=.../ffmpeg-mac)
# Needs, next to this script: ffmpeg/ (git clone --depth 1 --branch n8.1.3 https://github.com/FFmpeg/FFmpeg.git ffmpeg)
# and qnx650/ (usr/include and armle-v7/{lib,usr/lib} copied from a QNX SDP 6.5.0 install; not redistributable).
set -e
cd "$(dirname "$0")"
D=$PWD
FLAGS=(--disable-everything --enable-decoder=aac --disable-programs --disable-doc --disable-avformat --disable-avdevice
       --disable-avfilter --disable-swscale --disable-swresample --disable-network --disable-asm --disable-autodetect
       --enable-pthreads --disable-runtime-cpudetect --disable-debug --enable-static --disable-shared)
if [ "$1" = mac ]; then
  mkdir -p build-ffmpeg-mac && cd build-ffmpeg-mac
  ../ffmpeg/configure "${FLAGS[@]}" --prefix=$D/ffmpeg-mac
  make -j10 && make install
  exit 0
fi
LLD=${LLD:-$HOME/.rustup/toolchains/stable-aarch64-apple-darwin/lib/rustlib/aarch64-apple-darwin/bin/gcc-ld/ld.lld}
mkdir -p build-ffmpeg-qnx && cd build-ffmpeg-qnx
../ffmpeg/configure --enable-cross-compile --target-os=qnx --arch=arm --cpu=armv7-a --cc=$D/qnx-clang --nm=nm "${FLAGS[@]}"
make -j10
rm -rf $D/ffmpeg-qnx && make install-headers prefix=$D/ffmpeg-qnx && mkdir -p $D/ffmpeg-qnx/lib
$D/qnx-clang -O2 -fno-builtin -c $D/aeabi_mem.c -o aeabi_mem.o
$LLD -r -o $D/ffmpeg-qnx/lib/ffmpeg-aac.o aeabi_mem.o $(find libavcodec libavutil -name '*.o' | sort)
ls -l $D/ffmpeg-qnx/lib/ffmpeg-aac.o
