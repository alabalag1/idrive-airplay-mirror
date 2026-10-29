/* Forced in front of every source for the QNX 6.5 build (-include qnx/compat.h). */
#ifndef QNX_COMPAT_H
#define QNX_COMPAT_H
#include <netinet/tcp.h>
/* QNX 6.5 io-pkt has neither; UxPlay only logs a warning when setsockopt() rejects them (NetBSD's numbers). */
#ifndef TCP_KEEPINTVL
#define TCP_KEEPINTVL 5
#endif
#ifndef TCP_KEEPCNT
#define TCP_KEEPCNT 6
#endif
/* llhttp uses it; gcc gained it in 4.5 and QNX 6.5 ships 4.4.2. */
#if defined(__GNUC__) && __GNUC__ == 4 && __GNUC_MINOR__ < 5
#include <stdlib.h>
#define __builtin_unreachable() abort()
#endif
#endif
