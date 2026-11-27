/* QNX 6.5 has no <endian.h>; UxPlay's byteutils.c only needs these two. */
#ifndef QNX_COMPAT_ENDIAN_H
#define QNX_COMPAT_ENDIAN_H
#include <gulliver.h>
#define htobe64(x) ENDIAN_BE64(x)
#define be64toh(x) ENDIAN_BE64(x)
#endif
