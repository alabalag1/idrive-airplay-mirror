/*
 * Picture size from an H.264 SPS. UxPlay reports the stream size only for the first codec packet, but the phone
 * sends a new SPS (and a new size) whenever it rotates; this reads it so the sink hears about the change.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef AIRPLAY_MIRRORD_SPS_H
#define AIRPLAY_MIRRORD_SPS_H

#include <stddef.h>

typedef struct { const unsigned char *p; size_t n, bit; int zeros; } sps_bits;

static int sps_bit(sps_bits *b) {
    for (;;) {
        size_t byte = b->bit >> 3;
        if (byte >= b->n) return -1;
        if ((b->bit & 7) == 0) {   /* drop emulation-prevention bytes (00 00 03) */
            if (b->zeros >= 2 && b->p[byte] == 3) { b->bit += 8; b->zeros = 0; continue; }
            b->zeros = b->p[byte] ? 0 : b->zeros + 1;
        }
        int v = (b->p[byte] >> (7 - (b->bit & 7))) & 1;
        b->bit++;
        return v;
    }
}

static unsigned sps_u(sps_bits *b, int n) {
    unsigned v = 0;
    while (n--) { int x = sps_bit(b); if (x < 0) return 0; v = (v << 1) | (unsigned)x; }
    return v;
}

static unsigned sps_ue(sps_bits *b) {
    int z = 0, x;
    while ((x = sps_bit(b)) == 0) if (++z > 31) return 0;
    if (x < 0) return 0;
    return (1u << z) - 1 + sps_u(b, z);
}

/* Annex-B access unit -> 1 and the cropped size if it starts with an SPS (NAL type 7), else 0. */
static int sps_size(const unsigned char *d, size_t n, unsigned *w, unsigned *h) {
    size_t i = 0;
    while (i + 3 < n && !(d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1)) i++;
    if (i + 4 >= n || (d[i + 3] & 0x1f) != 7) return 0;
    sps_bits b = {d + i + 4, n - i - 4, 0, 0};
    unsigned profile = sps_u(&b, 8);
    sps_u(&b, 16);                                     /* constraint flags, level */
    sps_ue(&b);                                        /* seq_parameter_set_id */
    unsigned chroma = 1;
    if (profile == 100 || profile == 110 || profile == 122 || profile == 244 || profile == 44 ||
        profile == 83 || profile == 86 || profile == 118 || profile == 128) {
        chroma = sps_ue(&b);
        if (chroma == 3) sps_u(&b, 1);
        sps_ue(&b); sps_ue(&b); sps_u(&b, 1);          /* bit depths, transform bypass */
        if (sps_u(&b, 1)) return 0;                    /* ponytail: scaling matrices, iPhones never send them */
    }
    sps_ue(&b);                                        /* log2_max_frame_num */
    unsigned poc = sps_ue(&b);
    if (poc == 0) sps_ue(&b);
    else if (poc == 1) {
        sps_u(&b, 1); sps_ue(&b); sps_ue(&b);
        for (unsigned k = sps_ue(&b); k; k--) sps_ue(&b);
    }
    sps_ue(&b); sps_u(&b, 1);                          /* max_num_ref_frames, gaps allowed */
    unsigned mbw = sps_ue(&b) + 1, mbh = sps_ue(&b) + 1;
    unsigned frame_mbs_only = sps_u(&b, 1);
    if (!frame_mbs_only) sps_u(&b, 1);
    sps_u(&b, 1);                                      /* direct_8x8_inference */
    unsigned cl = 0, cr = 0, ct = 0, cb = 0;
    if (sps_u(&b, 1)) { cl = sps_ue(&b); cr = sps_ue(&b); ct = sps_ue(&b); cb = sps_ue(&b); }
    unsigned cx = chroma == 0 || chroma == 3 ? 1 : 2, cy = (chroma == 1 ? 2 : 1) * (2 - frame_mbs_only);
    unsigned fw = mbw * 16, fh = (2 - frame_mbs_only) * mbh * 16;
    if (cx * (cl + cr) >= fw || cy * (ct + cb) >= fh) return 0;
    *w = fw - cx * (cl + cr);
    *h = fh - cy * (ct + cb);
    return 1;
}

#endif
