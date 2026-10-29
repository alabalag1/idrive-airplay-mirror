/* Misaligned reads must work: the car's ARMv7 QNX raises SIGBUS on them.
 * cc -fsanitize=alignment -fno-sanitize-recover=all -IUxPlay/lib tests/test_byteutils.c uxplay-fixes/byteutils.c */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "byteutils.h"

int main(void) {
    unsigned char buf[32];
    for (int i = 0; i < 32; i++) buf[i] = (unsigned char)i;
    for (int off = 1; off < 8; off += 2) {   /* odd offsets, like the NAL lengths in raop_rtp_mirror.c */
        unsigned b = (unsigned)off;
        assert(byteutils_get_int_be(buf, off) == (b << 24 | (b + 1) << 16 | (b + 2) << 8 | (b + 3)));
        assert(byteutils_get_short_be(buf, off) == (b << 8 | (b + 1)));
        assert(byteutils_get_long_be(buf, off) >> 56 == b);
        (void)byteutils_get_float(buf, off);
    }
    byteutils_put_long_be(buf, 3, 0x0102030405060708ULL);
    assert(buf[3] == 1 && buf[10] == 8);
    puts("test_byteutils: OK");
    return 0;
}
