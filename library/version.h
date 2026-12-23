#ifndef LZMA_LIBRARY_VERSION_H
#define LZMA_LIBRARY_VERSION_H
/* The library's own numbers, not liblzma's. The version goes up only when functions
 * are added, so OpenLibrary("lzma.library", n) guarantees those of version n. The
 * revision goes up for every other release, liblzma updates included, and restarts
 * at 0 with a new version. The date is day.month.year. */
#define LIB_VERSION  1
#define LIB_REVISION 0
#define LIB_DATE     "23.12.2026"

#define LIB_STR2(x) #x
#define LIB_STR(x) LIB_STR2(x)
#ifdef NEEDS_68020
#define LIB_BUILD "68020"
#else
#define LIB_BUILD "68000"
#endif
/* Needs lzma.h. */
#define LIB_IDSTRING "lzma.library " LIB_STR(LIB_VERSION) "." LIB_STR(LIB_REVISION) \
                     " (" LIB_DATE ") liblzma " LZMA_VERSION_STRING " " LIB_BUILD "\r\n"
#endif
