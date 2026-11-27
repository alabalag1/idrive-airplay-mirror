/* ARM RTABI memory helpers that clang's armv7a-none-eabi target emits; QNX 6.5's libc only has the plain functions
   (gcc for QNX never emits these). Merged into ffmpeg-aac.o by build-ffmpeg-qnx.sh. Note the RTABI memset order. */
#include <stddef.h>
#include <string.h>
#define A(n) __attribute__((visibility("hidden"), alias(n)))
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) A("__aeabi_memcpy");
void __aeabi_memcpy8(void *d, const void *s, size_t n) A("__aeabi_memcpy");
void __aeabi_memmove4(void *d, const void *s, size_t n) A("__aeabi_memmove");
void __aeabi_memmove8(void *d, const void *s, size_t n) A("__aeabi_memmove");
void __aeabi_memset4(void *d, size_t n, int c) A("__aeabi_memset");
void __aeabi_memset8(void *d, size_t n, int c) A("__aeabi_memset");
void __aeabi_memclr4(void *d, size_t n) A("__aeabi_memclr");
void __aeabi_memclr8(void *d, size_t n) A("__aeabi_memclr");
