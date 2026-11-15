/*
 * airplay-mirrord: AirPlay screen-mirroring receiver for the NBT Evo head unit.
 * SPDX-License-Identifier: GPL-3.0-or-later (links UxPlay's lib/, GPLv3).
 *
 * UxPlay's lib/ does discovery (bundled mdnsd), RTSP, FairPlay, pairing, decryption and
 * AVCC -> Annex-B. This file only starts it and forwards the H.264 to a sink:
 *   -o host:port  (default 127.0.0.1:52791, nbt-aad's mirror input), or
 *   -f file       raw Annex-B H.264 for host testing (ffprobe / ffplay it).
 *
 * Sink protocol, one message per event, a new TCP connection per mirror session:
 *   [u8 type][u32 BE payload length][payload]
 *   type 1 = size:  u16 BE width, u16 BE height (stream size as the phone reports it)
 *   type 2 = frame: Annex-B access unit (SPS/PPS inline before IDR frames)
 *   type 3 = audio: PCM s16le, 44100 Hz, stereo interleaved (decoded AAC-ELD, iPhone volume applied)
 *   connection close = mirroring stopped
 * Audio needs FFmpeg's native AAC decoder (LGPL; build with FFMPEG=..., see Makefile). Without it audio is dropped.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "dnssd.h"
#include "logger.h"
#include "raop.h"
#include "stream.h"
#include "sps.h"

#ifdef MIRROR_AUDIO
#include <math.h>
#include <libavcodec/avcodec.h>
#endif

static const char *g_name = "iDrive";
static const char *g_mac = "02:4e:42:54:41:44";   /* locally administered; fixed so the phone sees one device */
static const char *g_file = NULL;
static char g_host[64] = "127.0.0.1";
static unsigned short g_sink_port = 52791;
static unsigned short g_display[2] = {1280, 720}; /* matches VideoManager's fixed mdev format */
static int g_verbose = 0;

static raop_t *g_raop = NULL;
static dnssd_t *g_dnssd = NULL;
static int g_sink = -1;
static pthread_mutex_t g_sink_lock = PTHREAD_MUTEX_INITIALIZER;   /* video and audio threads both send */
static FILE *g_fp = NULL;
static unsigned g_size[2];                     /* last size sent to the sink */
static unsigned short g_port;
static time_t g_last_connect = 0;
static volatile int g_open_conns = 0;
static volatile bool g_reset_httpd = false;
static volatile sig_atomic_t g_stop = 0;

static void logmsg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logmsg(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("[airplay-mirrord] ", stdout);
    vprintf(fmt, ap);
    fputc('\n', stdout);
    fflush(stdout);
    va_end(ap);
}

/* ---------- sink ---------- */

static void sink_close_locked(const char *why) {
    if (g_sink >= 0) {
        close(g_sink);
        g_sink = -1;
        g_size[0] = g_size[1] = 0;
        logmsg("sink closed (%s)", why);
    }
}

static void sink_close(const char *why) {
    pthread_mutex_lock(&g_sink_lock);
    sink_close_locked(why);
    pthread_mutex_unlock(&g_sink_lock);
}

static bool sink_open(void) {
    if (g_file) {
        if (!g_fp) g_fp = fopen(g_file, "ab");
        return g_fp != NULL;
    }
    if (g_sink >= 0) return true;
    time_t now = time(NULL);
    if (now == g_last_connect) return false;   /* nbt-aad not listening: retry at most once a second */
    g_last_connect = now;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(g_sink_port);
    sa.sin_addr.s_addr = inet_addr(g_host);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        logmsg("sink %s:%u: %s (frames dropped until it listens)", g_host, g_sink_port, strerror(errno));
        close(fd);
        return false;
    }
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    g_sink = fd;
    logmsg("sink connected to %s:%u", g_host, g_sink_port);
    return true;
}

static bool write_all(int fd, const unsigned char *p, size_t n) {
    while (n) {
        ssize_t w = write(fd, p, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return false;
        p += w;
        n -= (size_t)w;
    }
    return true;
}

static void sink_send(unsigned char type, const unsigned char *payload, uint32_t len) {
    pthread_mutex_lock(&g_sink_lock);
    if (!sink_open()) {
    } else if (g_fp) {                           /* file mode: raw H.264 only */
        if (type == 2) fwrite(payload, 1, len, g_fp);
    } else {
        unsigned char hdr[5] = {type, (unsigned char)(len >> 24), (unsigned char)(len >> 16),
                                (unsigned char)(len >> 8), (unsigned char)len};
        if (!write_all(g_sink, hdr, sizeof(hdr)) || !write_all(g_sink, payload, len)) sink_close_locked("write failed");
    }
    pthread_mutex_unlock(&g_sink_lock);
}

static void send_size(unsigned w, unsigned h) {
    unsigned char p[4] = {(unsigned char)(w >> 8), (unsigned char)w, (unsigned char)(h >> 8), (unsigned char)h};
    sink_send(1, p, sizeof(p));
    if (g_sink >= 0 || g_fp) { g_size[0] = w; g_size[1] = h; }
}

/* ---------- raop callbacks ---------- */

static void video_process(void *cls, raop_ntp_t *ntp, video_decode_struct *data) {
    (void)cls; (void)ntp;
    if (data->is_h265) return;                   /* never advertised; ignore if a client tries */
    unsigned w, h;
    if (sps_size(data->data, (size_t)data->data_len, &w, &h) && (w != g_size[0] || h != g_size[1])) {
        logmsg("stream size now %ux%u", w, h); /* the phone rotated: UxPlay only reports the first size */
        send_size(w, h);
    }
    sink_send(2, data->data, (uint32_t)data->data_len);
}

static int video_set_codec_and_size(void *cls, video_codec_t codec, unsigned short width_source,
                                    unsigned short height_source, unsigned short x_offset,
                                    unsigned short y_offset, unsigned short width, unsigned short height) {
    (void)cls; (void)x_offset; (void)y_offset;
    logmsg("stream %s %ux%u (source %ux%u)", codec == VIDEO_CODEC_H265 ? "H.265" : "H.264",
           width, height, width_source, height_source);
    send_size(width, height);
    return codec == VIDEO_CODEC_H265 ? -1 : 0;
}

static void video_reset(void *cls, reset_type_t type) {
    (void)cls;
    logmsg("video reset (type %d)", (int)type);
    sink_close("mirroring stopped");
}

static void conn_init(void *cls) { (void)cls; ++g_open_conns; }
static void conn_destroy(void *cls) {
    (void)cls;
    if (--g_open_conns <= 0) {
        g_open_conns = 0;
        sink_close("client gone");
        if (g_fp) fflush(g_fp);
    }
}
static void conn_reset(void *cls, int reason) {
    (void)cls;
    logmsg("connection reset (reason %d)", reason);
    sink_close("connection reset");
    g_reset_httpd = true;
}
static void report_client_request(void *cls, char *deviceid, char *model, char *name, bool *admit) {
    (void)cls;
    logmsg("client %s (%s) deviceID %s", name, model, deviceid);
    *admit = true;
}

/* Not used for screen mirroring (HLS, pin/password, audio metadata): no-ops so lib/ never calls NULL. */
static void noop(void *c) { (void)c; }
static double audio_set_client_volume(void *c) { (void)c; return 0.0; }

#ifdef MIRROR_AUDIO
/* Mirroring audio is AAC-ELD (ct 8), 44.1 kHz stereo, 480 samples per frame, one raw frame per RTP packet,
   already decrypted by lib/. Decoded to s16 and sent as type 3. Runs on lib/'s audio thread, which only ever
   calls these two callbacks, so the globals need no lock. */
static AVCodecContext *g_aac = NULL;
static AVPacket *g_pkt = NULL;
static AVFrame *g_frm = NULL;
static volatile float g_gain = 1.0f;
static unsigned g_aac_errors = 0;

static bool aac_open(void) {
    static const uint8_t asc[4] = {0xf8, 0xe8, 0x50, 0x00};   /* AudioSpecificConfig: ELD, 44100, 2 ch, 480 spf */
    static bool failed = false;
    if (g_aac) return true;
    if (failed) return false;
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_AAC);
    AVCodecContext *c = codec ? avcodec_alloc_context3(codec) : NULL;
    if (c && (c->extradata = av_mallocz(sizeof(asc) + AV_INPUT_BUFFER_PADDING_SIZE))) {
        memcpy(c->extradata, asc, sizeof(asc));
        c->extradata_size = sizeof(asc);
        /* the ER/ELD path copies these into each frame and never sets them itself (GStreamer's caps do it for
           UxPlay); without them every frame is rejected as "invalid frame was output by a decoder" */
        c->sample_rate = 44100;
        av_channel_layout_default(&c->ch_layout, 2);
    }
    g_pkt = av_packet_alloc();
    g_frm = av_frame_alloc();
    if (!c || !c->extradata || !g_pkt || !g_frm || avcodec_open2(c, codec, NULL) < 0) {
        logmsg("AAC-ELD decoder unavailable: audio dropped");
        avcodec_free_context(&c);
        failed = true;
        return false;
    }
    g_aac = c;
    return true;
}

static inline int16_t to_s16(float f) {
    f *= 32767.0f;
    return f >= 32767.0f ? 32767 : f <= -32768.0f ? -32768 : (int16_t)lrintf(f);
}

static void audio_process(void *c, raop_ntp_t *n, audio_decode_struct *d) {
    (void)c; (void)n;
    static int16_t pcm[2 * 2048];
    if (d->ct != 8) {                                /* AirPlay audio-only streaming (ALAC/AAC): not handled */
        static unsigned char logged = 0;
        if (d->ct != logged) { logmsg("audio ct %u ignored (only mirroring's AAC-ELD is decoded)", d->ct); logged = d->ct; }
        return;
    }
    if (d->data_len <= 0 || g_sink < 0 || !aac_open()) return;   /* no video sink yet: nobody to play it */
    g_pkt->data = d->data;
    g_pkt->size = d->data_len;
    if (avcodec_send_packet(g_aac, g_pkt) < 0) {
        if (g_aac_errors++ % 500 == 0) logmsg("AAC-ELD: bad frame (%u so far)", g_aac_errors);
        return;
    }
    while (avcodec_receive_frame(g_aac, g_frm) == 0) {
        int ns = g_frm->nb_samples, ch = g_frm->ch_layout.nb_channels;
        if (ns > 2048 || ch < 1 || g_frm->format != AV_SAMPLE_FMT_FLTP) continue;
        const float *l = (const float *)g_frm->extended_data[0];
        const float *r = (const float *)g_frm->extended_data[ch > 1 ? 1 : 0];
        float g = g_gain;
        for (int i = 0; i < ns; i++) {
            pcm[2 * i] = to_s16(l[i] * g);
            pcm[2 * i + 1] = to_s16(r[i] * g);
        }
        static bool first = true;
        if (first) { logmsg("audio: AAC-ELD %d Hz, %d ch, %d samples per frame -> PCM", g_frm->sample_rate, ch, ns); first = false; }
        sink_send(3, (const unsigned char *)pcm, (uint32_t)(ns * 4));   /* s16le: ARM and the Mac are little-endian */
    }
}

/* iPhone volume, dB: -30 (lowest) .. 0, -144 = mute */
static void audio_set_volume(void *c, float v) {
    (void)c;
    g_gain = v <= -144.0f ? 0.0f : powf(10.0f, (v > 0.0f ? 0.0f : v) / 20.0f);
}
#else
static void audio_process(void *c, raop_ntp_t *n, audio_decode_struct *d) { (void)c; (void)n; (void)d; }
static void audio_set_volume(void *c, float v) { (void)c; (void)v; }
#endif
static void audio_set_metadata(void *c, const void *b, int l) { (void)c; (void)b; (void)l; }
static void audio_set_coverart(void *c, const void *b, int l) { (void)c; (void)b; (void)l; }
static void audio_remote_control_id(void *c, const char *a, const char *b) { (void)c; (void)a; (void)b; }
static void audio_set_progress(void *c, uint32_t *s, uint32_t *p, uint32_t *e) { (void)c; (void)s; (void)p; (void)e; }
static void audio_get_format(void *c, unsigned char *ct, unsigned short *spf, bool *scr, bool *media, uint64_t *f) {
    (void)c; (void)ct; (void)spf; (void)scr; (void)media; (void)f;
}
static void mirror_video_running(void *c, bool r) { (void)c; logmsg("mirroring %s", r ? "running" : "stopped"); }
static void display_pin(void *c, char *pin) { (void)c; (void)pin; }
static void register_client(void *c, const char *d, const char *pk, const char *n) { (void)c; (void)d; (void)pk; (void)n; }
static bool check_register(void *c, const char *pk) { (void)c; (void)pk; return false; }
static const char *passwd(void *c, int *len) { (void)c; *len = 0; return NULL; }
static void export_dacp(void *c, const char *a, const char *d) { (void)c; (void)a; (void)d; }
static void on_video_play(void *c, const char *l, const float s) { (void)c; (void)l; (void)s; }
static void on_video_scrub(void *c, const float p) { (void)c; (void)p; }
static void on_video_rate(void *c, const float r) { (void)c; (void)r; }
static void on_video_acquire_playback_info(void *c, playback_info_t *p) { (void)c; (void)p; }
static float on_video_playlist_remove(void *c) { (void)c; return 0.0f; }
static void get_custom_profile(void *c, const char **p) { (void)c; *p = NULL; }

static void log_callback(void *cls, int level, const char *msg) {
    (void)cls;
    if (level <= LOGGER_INFO || g_verbose) logmsg("%s", msg);
}

/* ---------- setup ---------- */

static int parse_mac(const char *s, char out[6]) {
    unsigned v[6];
    if (sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return -1;
    for (int i = 0; i < 6; i++) out[i] = (char)v[i];
    return 0;
}

static int start_dnssd(void) {
    char hw[6];
    int err = 0;
    if (parse_mac(g_mac, hw)) { logmsg("bad -m address %s", g_mac); return -1; }
    g_dnssd = dnssd_init(g_name, (int)strlen(g_name), hw, 6, 0, &err);
    if (err || !g_dnssd) { logmsg("dnssd_init failed (%d)", err); return -1; }
    dnssd_set_airplay_features(g_dnssd, 0, 0);    /* no AirPlay video (HLS) */
    dnssd_set_airplay_features(g_dnssd, 4, 0);
    dnssd_set_airplay_features(g_dnssd, 42, 0);   /* no H.265 */
    dnssd_set_airplay_features(g_dnssd, 27, 0);   /* AirPlay 2 client pairing (UxPlay default) */
    return 0;
}

/* The address the bundled mdnsd advertises: it asks the routing table once, at start (mdns_get_default_ipv4). At
   boot the car's hotspot (uap0, 172.16.224.1) may not be up yet, so the phone never sees "iDrive"; recheck it. */
static uint32_t mdns_ipv4(void) {
    uint32_t addr = 0;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    struct sockaddr_in sa, local;
    socklen_t len = sizeof(local);
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(5353);
    sa.sin_addr.s_addr = inet_addr("224.0.0.251");
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0 &&
        getsockname(fd, (struct sockaddr *)&local, &len) == 0) addr = local.sin_addr.s_addr;
    close(fd);
    return addr;
}

static const char *ipstr(uint32_t a) {
    struct in_addr in;
    in.s_addr = a;
    return a ? inet_ntoa(in) : "none";
}

static int register_mdns(void) {
    return dnssd_register_raop(g_dnssd, g_port) || dnssd_register_airplay(g_dnssd, g_port);
}

static int start_raop(void) {
    raop_callbacks_t cb;
    memset(&cb, 0, sizeof(cb));
    cb.audio_process = audio_process;
    cb.video_process = video_process;
    cb.video_pause = noop;
    cb.video_resume = noop;
    cb.conn_feedback = noop;
    cb.conn_reset = conn_reset;
    cb.video_reset = video_reset;
    cb.video_set_codec_and_size = video_set_codec_and_size;
    cb.conn_init = conn_init;
    cb.conn_destroy = conn_destroy;
    cb.audio_flush = noop;
    cb.video_flush = noop;
    cb.audio_set_client_volume = audio_set_client_volume;
    cb.audio_set_volume = audio_set_volume;
    cb.audio_set_metadata = audio_set_metadata;
    cb.audio_set_coverart = audio_set_coverart;
    cb.audio_stop_coverart_rendering = noop;
    cb.audio_remote_control_id = audio_remote_control_id;
    cb.audio_set_progress = audio_set_progress;
    cb.audio_get_format = audio_get_format;
    cb.mirror_video_running = mirror_video_running;
    cb.report_client_request = report_client_request;
    cb.display_pin = display_pin;
    cb.register_client = register_client;
    cb.check_register = check_register;
    cb.passwd = passwd;
    cb.export_dacp = export_dacp;
    cb.on_video_play = on_video_play;
    cb.on_video_scrub = on_video_scrub;
    cb.on_video_rate = on_video_rate;
    cb.on_video_stop = noop;
    cb.on_video_acquire_playback_info = on_video_acquire_playback_info;
    cb.on_video_playlist_remove = on_video_playlist_remove;
    cb.get_custom_profile = get_custom_profile;

    g_raop = raop_init(&cb);
    if (!g_raop) { logmsg("raop_init failed"); return -1; }
    raop_set_log_callback(g_raop, log_callback, NULL);
    raop_set_log_level(g_raop, g_verbose ? LOGGER_DEBUG : LOGGER_INFO);
    if (raop_init2(g_raop, 1, g_mac, "")) { logmsg("raop_init2 failed"); return -1; }
    raop_set_plist(g_raop, "width", g_display[0]);
    raop_set_plist(g_raop, "height", g_display[1]);
    raop_set_plist(g_raop, "maxFPS", 30);
    /* ponytail: all ports dynamic (0) and advertised by mDNS, so a port CarPlay already holds can't clash */
    unsigned short tcp[2] = {0, 0}, udp[3] = {0, 0, 0};
    raop_set_tcp_ports(g_raop, tcp);
    raop_set_udp_ports(g_raop, udp);
    unsigned short port = raop_get_port(g_raop);
    if (raop_start_httpd(g_raop, &port) < 0) { logmsg("raop_start_httpd failed"); return -1; }
    raop_set_port(g_raop, port);
    raop_set_dnssd(g_raop, g_dnssd);
    g_port = port;
    if (register_mdns()) {
        logmsg("mDNS registration failed (is UDP 5353 free, and is the packet filter off?)");
        return -1;
    }
    logmsg("\"%s\" ready on %s port %u, display %ux%u, sink %s", g_name, ipstr(mdns_ipv4()), port, g_display[0],
           g_display[1], g_file ? g_file : "tcp");
    return 0;
}

static void on_signal(int s) { (void)s; g_stop = 1; }

static void usage(const char *argv0) {
    printf("usage: %s [-n name] [-s WxH] [-o host:port | -f file.h264] [-m aa:bb:cc:dd:ee:ff] [-v]\n"
           "  -n  name shown in Screen Mirroring (default %s)\n"
           "  -s  display size offered to the phone (default %ux%u)\n"
           "  -o  nbt-aad mirror input (default %s:%u)\n"
           "  -f  write raw H.264 to a file instead (host testing)\n"
           "  -m  device id / MAC (default %s)\n", argv0, g_name, g_display[0], g_display[1], g_host,
           g_sink_port, g_mac);
}

int main(int argc, char **argv) {
    /* nbt-aad spawns us without close-on-exec: drop its sockets (control port 52790, AA port 5277, mdev) so an
       orphaned receiver can never keep them and block the next nbt-aad start. ponytail: first 256 fds is plenty. */
    for (int fd = 3; fd < 256; fd++) close(fd);
    pid_t parent = getppid();
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = (i + 1 < argc) ? argv[i + 1] : NULL;
        if (!strcmp(a, "-n") && v) { g_name = v; i++; }
        else if (!strcmp(a, "-f") && v) { g_file = v; i++; }
        else if (!strcmp(a, "-m") && v) { g_mac = v; i++; }
        else if (!strcmp(a, "-v")) g_verbose = 1;
        else if (!strcmp(a, "-s") && v && sscanf(v, "%hux%hu", &g_display[0], &g_display[1]) == 2) i++;
        else if (!strcmp(a, "-o") && v && sscanf(v, "%63[^:]:%hu", g_host, &g_sink_port) == 2) i++;
        else { usage(argv[0]); return a[1] == 'h' ? 0 : 2; }
    }
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    if (start_dnssd() || start_raop()) return 1;
    uint32_t mdns_addr = mdns_ipv4();
    for (unsigned tick = 0; !g_stop; tick++) {
        usleep(100000);
        if (tick % 20 == 0 && g_open_conns == 0) {   /* every 2 s, never under a live session */
            uint32_t a = mdns_ipv4();
            if (a != mdns_addr) {                     /* re-registering restarts mdnsd, which picks the new address */
                logmsg("network address %s -> %s: re-announcing \"%s\"", ipstr(mdns_addr), ipstr(a), g_name);
                mdns_addr = a;
                dnssd_unregister_raop(g_dnssd);
                dnssd_unregister_airplay(g_dnssd);
                if (register_mdns()) logmsg("mDNS registration failed");
            }
        }
        if (getppid() != parent) {                /* nbt-aad died (crash, Force Stop's SIGKILL): go with it */
            logmsg("parent process gone");
            break;
        }
        if (g_reset_httpd) {                      /* same recovery as uxplay.cpp after a lost client */
            g_reset_httpd = false;
            raop_stop_httpd(g_raop);
            raop_remove_known_connections(g_raop);
            unsigned short port = raop_get_port(g_raop);
            raop_start_httpd(g_raop, &port);
            raop_set_port(g_raop, port);
            logmsg("httpd restarted on port %u", port);
            if (port != g_port) {                     /* advertise the new port, or the phone can't reach us */
                g_port = port;
                dnssd_unregister_raop(g_dnssd);
                dnssd_unregister_airplay(g_dnssd);
                if (register_mdns()) logmsg("mDNS registration failed");
            }
        }
    }
    logmsg("stopping");
    sink_close("shutdown");
    if (g_fp) fclose(g_fp);
    dnssd_unregister_raop(g_dnssd);
    dnssd_unregister_airplay(g_dnssd);
    raop_destroy(g_raop);
    dnssd_destroy(g_dnssd);
    return 0;
}
