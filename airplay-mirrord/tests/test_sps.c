/* cc -I. tests/test_sps.c -o /tmp/test_sps && /tmp/test_sps
 * SPS from the G30's nbt-aad.log (2026-10-30): the iPhone 16 Pro Max portrait, and the same phone rotated. */
#include <assert.h>
#include <stdio.h>
#include "sps.h"

static void check(const unsigned char *d, size_t n, unsigned ew, unsigned eh) {
    unsigned w = 0, h = 0;
    assert(sps_size(d, n, &w, &h));
    printf("%ux%u\n", w, h);
    assert(w == ew && h == eh);
}

int main(void) {
    const unsigned char portrait[] = {0, 0, 0, 1, 0x27, 0x64, 0, 0x1e, 0xac, 0x13, 0x14, 0x50, 0x54, 0x16, 0xfb,
                                      0xe6, 0xe0, 0x21, 0xa0, 0x20, 0x40, 0, 0, 0, 1, 0x28, 0xee, 0x3c, 0xb0, 0, 0, 0, 1, 0x25};
    const unsigned char level20[] = {0, 0, 0, 1, 0x27, 0x64, 0, 0x20, 0xac, 0x13, 0x14, 0x50, 0x54, 0x16, 0xfb,
                                     0xe6, 0xe0, 0x21, 0xa0, 0x20, 0x40, 0, 0, 0, 1, 0x28, 0xee, 0x3c, 0xb0};
    const unsigned char landscape[] = {0, 0, 0, 1, 0x27, 0x64, 0, 0x1f, 0xac, 0x13, 0x14, 0x50, 0x14, 0x01, 0x2f,
                                       0xea, 0x6e, 0x02, 0x1a, 0x02, 0x04, 0, 0, 0, 1, 0x28, 0xee, 0x3c, 0xb0};
    const unsigned char pframe[] = {0, 0, 0, 1, 0x21, 0x9a, 0x00};
    unsigned w, h;
    check(portrait, sizeof(portrait), 332, 720);
    check(level20, sizeof(level20), 332, 720);
    check(landscape, sizeof(landscape), 1280, 590);
    assert(!sps_size(pframe, sizeof(pframe), &w, &h));
    puts("ok");
    return 0;
}
