# airplay-mirrord: UxPlay lib/ (bundled mdnsd) + airplay_mirrord.c
#
# Host (macOS, Homebrew libplist >= 2.3 + openssl):  make
# QNX 6.5 armv7le (SDP shell, after building a static OpenSSL, see README.md):
#   make qnx OPENSSL=openssl-src PLIST_SRC=libplist-2.2.0
#
# UXPLAY    = a UxPlay checkout       (git clone --depth 1 https://github.com/FDH2/UxPlay.git)
# PLIST_SRC = libplist sources, compiled in directly so no libplist build is needed. For QNX use 2.2.0
#             (git clone --depth 1 --branch 2.2.0 https://github.com/libimobiledevice/libplist.git):
#             2.3+ repeats a typedef, which QNX 6.5's gcc 4.4 (pre-C11) rejects.

UXPLAY    ?= UxPlay
OPENSSL   ?= $(shell brew --prefix openssl@4 2>/dev/null || brew --prefix openssl@3 2>/dev/null)
PLIST     ?= $(shell brew --prefix libplist 2>/dev/null)
PLIST_SRC ?=
PLIST_DEFS ?= -DPLIST_210 -DPLIST_230

# uxplay-fixes/ replaces UxPlay files that need changes for the car (byteutils.c: alignment-safe reads; the
# original faults with SIGBUS on the head unit's ARMv7 QNX).
FIXES    = $(wildcard uxplay-fixes/*.c)
LIB_SRCS = $(filter-out $(addprefix $(UXPLAY)/lib/,$(notdir $(FIXES))),$(wildcard $(UXPLAY)/lib/*.c)) $(FIXES) \
           $(wildcard $(UXPLAY)/lib/mdnsd/*.c) $(wildcard $(UXPLAY)/lib/playfair/*.c) $(wildcard $(UXPLAY)/lib/llhttp/*.c)
SRCS     = airplay_mirrord.c $(LIB_SRCS)

ifneq ($(PLIST_SRC),)
SRCS        += $(wildcard $(PLIST_SRC)/src/*.c) $(PLIST_SRC)/libcnary/node.c $(PLIST_SRC)/libcnary/node_list.c
PLIST_HAVE  ?= -DHAVE_STRNDUP
PLIST_INC    = -I$(PLIST_SRC)/include -I$(PLIST_SRC)/src -I$(PLIST_SRC)/libcnary/include \
               -DPACKAGE_VERSION=\"2.x\" $(PLIST_HAVE)
PLIST_LIB    =
else
PLIST_INC    = -I$(PLIST)/include
PLIST_LIB    = -L$(PLIST)/lib -lplist-2.0
endif

# FFMPEG = an FFmpeg prefix for mirroring audio (AAC-ELD -> PCM; only the native "aac" decoder, LGPL). Empty = no audio.
#          Host: include/ + lib/libavcodec, lib/libavutil (FFmpeg 8.1.3 built by build-ffmpeg-qnx.sh mac, or Homebrew's).
#          QNX: include/ + lib/ffmpeg-aac.o, cross-built on the Mac by build-ffmpeg-qnx.sh (see README.md).
FFMPEG  ?=
ifneq ($(FFMPEG),)
AUDIO_INC = -DMIRROR_AUDIO -I$(FFMPEG)/include
AUDIO_LIB = -L$(FFMPEG)/lib -lavcodec -lavutil -lm
endif

CPPFLAGS = $(TARGET_INC) -DNOHOLD $(PLIST_DEFS) -DOPENSSL_API_COMPAT=0x10101000L $(AUDIO_INC) \
           -I$(UXPLAY)/lib -I$(UXPLAY)/lib/playfair -I$(UXPLAY)/lib/llhttp -I$(UXPLAY)/lib/mdnsd \
           -I$(OPENSSL)/include $(PLIST_INC)
CFLAGS  ?= -O2 -Wall -std=gnu99
LDLIBS   = $(AUDIO_LIB) $(PLIST_LIB) -L$(OPENSSL)/lib -lcrypto -lpthread

airplay-mirrord: $(SRCS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(SRCS) $(LDLIBS)

# QNX: static OpenSSL (the car's libcrypto is 1.0.1), pthreads live in libc, sockets in libsocket,
# qnx/ fills in <endian.h> and two TCP keepalive names QNX 6.5 lacks.
qnx: CC = qcc -Vgcc_ntoarmv7le
qnx: TARGET_INC = -Iqnx -Wc,-include,qnx/compat.h
qnx: PLIST_HAVE =
qnx: PLIST_DEFS = -DPLIST_210
qnx: CFLAGS = -O2 -Wall -Wc,-std=gnu99 -D_QNX_SOURCE -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp
qnx: AUDIO_LIB = $(if $(FFMPEG),$(FFMPEG)/lib/ffmpeg-aac.o)
qnx: LDLIBS = $(AUDIO_LIB) $(PLIST_LIB) $(OPENSSL)/libcrypto.a -lsocket -lm
qnx: airplay-mirrord

clean:
	rm -f airplay-mirrord

.PHONY: qnx clean
