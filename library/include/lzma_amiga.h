/* What lzma.library adds to lzma.h. <proto/lzma.h> includes both. */
#ifndef LZMA_AMIGA_H
#define LZMA_AMIGA_H
#include <lzma.h>

#if defined(__cplusplus) && __cplusplus >= 201103L
#define LZMA_AMIGA_NOTHROW noexcept
#elif defined(__cplusplus)
#define LZMA_AMIGA_NOTHROW throw()
#else
#define LZMA_AMIGA_NOTHROW
#endif

/* Frees what a function has allocated with a NULL allocator, where liblzma's
 * documentation says to call free(): a program's own free() cannot. */
#ifdef __cplusplus
extern "C"
#endif
void lzma_freeA(void *ptr) LZMA_AMIGA_NOTHROW;

/* The toolchain's LPn() do not suit a 64-bit result: that comes in d0 and d1, and
 * the macros have d1 as an output of their own too, so the compiler may use the
 * wrong one. The build puts these in inline/lzma.h instead. */
#ifdef __GNUC__
#define LZMA_LP0_64(offs, rt, name, bt, bn) \
(__extension__({ \
    rt _##name##_re2 = (__extension__({ \
        register int _a0 __asm("a0"); \
        register int _a1 __asm("a1"); \
        register rt _##name##_re __asm("d0"); \
        register void *const _##name##_bn __asm("a6") = (bn); \
        __asm volatile ("jsr a6@(-"#offs":W)" \
            : "=r" (_##name##_re), "=r" (_a0), "=r" (_a1) \
            : "r" (_##name##_bn) \
            : "fp0", "fp1", "cc", "memory"); \
        _##name##_re; \
    })); \
    _##name##_re2; \
}))

#define LZMA_LP1_64(offs, rt, name, t1, v1, r1, bt, bn) \
(__extension__({ \
    t1 _##name##_v1 = (v1); \
    rt _##name##_re2 = (__extension__({ \
        register int _a0 __asm("a0"); \
        register int _a1 __asm("a1"); \
        register rt _##name##_re __asm("d0"); \
        register void *const _##name##_bn __asm("a6") = (bn); \
        register t1 _n1 __asm(#r1) = _##name##_v1; \
        __asm volatile ("jsr a6@(-"#offs":W)" \
            : "=r" (_##name##_re), "=r" (_a0), "=r" (_a1) \
            : "r" (_##name##_bn), "r" (_n1) \
            : "fp0", "fp1", "cc", "memory"); \
        _##name##_re; \
    })); \
    _##name##_re2; \
}))

#define LZMA_LP2_64(offs, rt, name, t1, v1, r1, t2, v2, r2, bt, bn) \
(__extension__({ \
    t1 _##name##_v1 = (v1); \
    t2 _##name##_v2 = (v2); \
    rt _##name##_re2 = (__extension__({ \
        register int _a0 __asm("a0"); \
        register int _a1 __asm("a1"); \
        register rt _##name##_re __asm("d0"); \
        register void *const _##name##_bn __asm("a6") = (bn); \
        register t1 _n1 __asm(#r1) = _##name##_v1; \
        register t2 _n2 __asm(#r2) = _##name##_v2; \
        __asm volatile ("jsr a6@(-"#offs":W)" \
            : "=r" (_##name##_re), "=r" (_a0), "=r" (_a1) \
            : "r" (_##name##_bn), "r" (_n1), "r" (_n2) \
            : "fp0", "fp1", "cc", "memory"); \
        _##name##_re; \
    })); \
    _##name##_re2; \
}))

#define LZMA_LP3_64(offs, rt, name, t1, v1, r1, t2, v2, r2, t3, v3, r3, bt, bn) \
(__extension__({ \
    t1 _##name##_v1 = (v1); \
    t2 _##name##_v2 = (v2); \
    t3 _##name##_v3 = (v3); \
    rt _##name##_re2 = (__extension__({ \
        register int _a0 __asm("a0"); \
        register int _a1 __asm("a1"); \
        register rt _##name##_re __asm("d0"); \
        register void *const _##name##_bn __asm("a6") = (bn); \
        register t1 _n1 __asm(#r1) = _##name##_v1; \
        register t2 _n2 __asm(#r2) = _##name##_v2; \
        register t3 _n3 __asm(#r3) = _##name##_v3; \
        __asm volatile ("jsr a6@(-"#offs":W)" \
            : "=r" (_##name##_re), "=r" (_a0), "=r" (_a1) \
            : "r" (_##name##_bn), "r" (_n1), "r" (_n2), "r" (_n3) \
            : "fp0", "fp1", "cc", "memory"); \
        _##name##_re; \
    })); \
    _##name##_re2; \
}))
#endif
#endif
