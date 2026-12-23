/* Runs the fixed files in corpus/ through the codec.
 * Built for the Amiga against lzma.library and XPK, and for the host against the
 * same liblzma sources directly (XPK lines are skipped there).
 *   test_corpus DIR                         DIR is this directory, with ":" or "/"
 *   test_corpus DIR golden                  print the "pack" lines
 *   test_corpus DIR xpk MODE CHUNK IN OUT   write an XPK file
 * corpus/README.md describes the manifests. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __amigaos__
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/lzma.h>
#include <xpk/xpk.h>
#include <proto/xpkmaster.h>
struct Library *LzmaBase, *XpkBase;
/* Exact sizes, so that volamos --sanitize sees every byte out of bounds. */
#define ALLOC(n)   AllocMem((n) ? (n) : 1, MEMF_PUBLIC)
#define FREE(p, n) FreeMem(p, (n) ? (n) : 1)
#else
#include "lzma.h"
#define ALLOC(n)   malloc((n) ? (n) : 1)
#define FREE(p, n) free(p)
#endif

typedef struct { char *p; unsigned long n; } buf;

static const char *dir;
static int checks, failures, skipped;

static void check(int ok, const char *what, const char *file, long got)
{
    checks++;
    if (!ok) { failures++; printf("FAIL %s %s: %ld\n", what, file, got); }
}

static unsigned long crc32(const char *p, unsigned long n)
{
    static unsigned long table[256];
    unsigned long c, i, k;
    if (!table[1])
        for (i = 0; i < 256; i++) {
            for (c = i, k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320UL ^ c >> 1 : c >> 1;
            table[i] = c;
        }
    for (c = 0xFFFFFFFFUL; n--; ) c = table[(c ^ (unsigned char)*p++) & 255] ^ c >> 8;
    return ~c & 0xFFFFFFFFUL;
}

static buf get(unsigned long n)
{
    buf b;
    b.n = n;
    b.p = ALLOC(n);
    if (!b.p) { printf("not enough memory for %lu bytes\n", n); exit(20); }
    memset(b.p, 0x55, n);
    return b;
}
static void drop(buf b) { FREE(b.p, b.n); }

static FILE *open_in_dir(const char *name, const char *mode)
{
    char path[200];
    FILE *f;
    snprintf(path, sizeof path, "%s%s", dir, name);
    f = fopen(path, mode);
    if (!f) { printf("cannot open %s\n", path); exit(20); }
    return f;
}

static buf load(const char *name)
{
    FILE *f = open_in_dir(name, "rb");
    buf b;
    long n;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    b = get(n);
    if (n && fread(b.p, 1, n, f) != (size_t)n) { printf("cannot read %s\n", name); exit(20); }
    fclose(f);
    return b;
}

/* The decoders: the size, or minus the lzma_ret. */

/* Any format, taking "step" bytes at a time. */
#define LIMIT 100000000u
static long decode_by(buf in, buf out, unsigned long step)
{
    lzma_stream s = LZMA_STREAM_INIT;
    lzma_ret r = lzma_auto_decoder(&s, LIMIT, LZMA_CONCATENATED);
    unsigned long given = 0;
    s.next_in = (uint8_t *)in.p;
    s.next_out = (uint8_t *)out.p;
    s.avail_out = out.n;
    while (r == LZMA_OK) {
        if (!s.avail_in && given < in.n) {
            s.avail_in = in.n - given < step ? in.n - given : step;
            given += s.avail_in;
        }
        r = lzma_code(&s, given == in.n ? LZMA_FINISH : LZMA_RUN);
    }
    lzma_end(&s);
    return r == LZMA_STREAM_END ? (long)s.total_out : -(long)r;
}
static long decode(buf in, buf out) { return decode_by(in, out, in.n ? in.n : 1); }
static long decode_steps(buf in, buf out) { return decode_by(in, out, 777); }
static long decode_bytes(buf in, buf out) { return decode_by(in, out, 1); }

/* The .xz streams of a file, each in one call. */
static long decode_xz(buf in, buf out)
{
    uint64_t limit = LIMIT;
    size_t i = 0, o = 0;
    do {
        lzma_ret r = lzma_stream_buffer_decode(&limit, 0, NULL, (uint8_t *)in.p, &i, in.n,
                                               (uint8_t *)out.p, &o, out.n);
        if (r != LZMA_OK) return -(long)r;
        while (i < in.n && !in.p[i]) i++;             /* padding */
    } while (i < in.n);
    return (long)o;
}

#ifdef __amigaos__
static long unxpk_err;
static long unxpk(buf in, buf out)
{
    buf work = get(out.n + XPK_MARGIN);
    ULONG len = 0;
    unxpk_err = XpkUnpackTags(XPK_InBuf, (ULONG)in.p, XPK_InLen, in.n, XPK_OutBuf, (ULONG)work.p,
                              XPK_OutBufLen, work.n, XPK_GetOutLen, (ULONG)&len, TAG_DONE);
    if (unxpk_err == XPKERR_OK && len <= out.n) memcpy(out.p, work.p, len);
    drop(work);
    return unxpk_err == XPKERR_OK ? (long)len : unxpk_err;
}

static long pack_xpk(buf in, buf out, ULONG mode, ULONG chunk)
{
    ULONG len = 0;
    LONG err = XpkPackTags(XPK_InBuf, (ULONG)in.p, XPK_InLen, in.n, XPK_OutBuf, (ULONG)out.p,
                           XPK_OutBufLen, out.n, XPK_GetOutLen, (ULONG)&len,
                           XPK_PackMethod, (ULONG)"L2XZ", XPK_PackMode, mode,
                           chunk ? XPK_ChunkSize : XPK_Ignore, chunk, TAG_DONE);
    return err == XPKERR_OK ? (long)len : err;
}

#endif

/* "preset3", "alone3", "delta3", "x86-3", "stream3", "xpk50": pack with those
 * settings. The dictionary is 128 KB, for memory. */
static long pack_as(const char *set, buf in, buf out)
{
    const char *digits = strrchr(set, '-');
    int level = atoi(digits ? digits + 1 : set + strcspn(set, "0123456789"));
    lzma_options_delta delta = { .type = LZMA_DELTA_TYPE_BYTE, .dist = 4 };
    lzma_options_lzma o;
    lzma_filter f[3] = { { LZMA_FILTER_DELTA, &delta }, { LZMA_FILTER_LZMA2, &o }, { LZMA_VLI_UNKNOWN, NULL } };
    lzma_stream s = LZMA_STREAM_INIT;
    lzma_ret r;
    size_t n = 0;
#ifdef __amigaos__
    if (!strncmp(set, "xpk", 3)) return pack_xpk(in, out, level, 0);
#endif
    if (lzma_lzma_preset(&o, level)) return -LZMA_OPTIONS_ERROR;
    o.dict_size = 131072;
    if (!strncmp(set, "x86", 3)) { f[0].id = LZMA_FILTER_X86; f[0].options = NULL; }
    if (!strncmp(set, "alone", 5) || !strncmp(set, "stream", 6)) {     /* 5000 bytes at a time */
        size_t given = 0;
        r = *set == 'a' ? lzma_alone_encoder(&s, &o) : lzma_stream_encoder(&s, f + 1, LZMA_CHECK_SHA256);
        s.next_in = (uint8_t *)in.p;
        s.next_out = (uint8_t *)out.p;
        s.avail_out = out.n;
        while (r == LZMA_OK) {
            if (!s.avail_in) {
                s.avail_in = in.n - given < 5000 ? in.n - given : 5000;
                given += s.avail_in;
            }
            r = lzma_code(&s, given == in.n ? LZMA_FINISH : LZMA_RUN);
        }
        lzma_end(&s);
        return r == LZMA_STREAM_END ? (long)s.total_out : -(long)r;
    }
    r = lzma_stream_buffer_encode(*set == 'p' ? f + 1 : f, LZMA_CHECK_CRC64, NULL,
                                  (uint8_t *)in.p, in.n, (uint8_t *)out.p, &n, out.n);
    return r == LZMA_OK ? (long)n : -(long)r;
}

static void golden(const char *plain)
{
    static const char *const sets[] = { "preset0", "preset3", "preset4", "preset6", "stream1",
                                        "alone3", "delta3", "x86-3", "xpk50" };
    buf in = load(plain), out = get(in.n + in.n / 16 + 2048);
    unsigned i;
    for (i = 0; i < sizeof sets / sizeof *sets; i++) {
        long n;
        if (!in.n && !strncmp(sets[i], "xpk", 3)) continue;   /* XPK refuses empty input */
        n = pack_as(sets[i], in, out);
        if (n <= 0) { printf("cannot pack %s with %s: %ld\n", plain, sets[i], n); exit(20); }
        printf("pack %s %s %ld %08lx\n", plain, sets[i], n, crc32(out.p, n));
    }
    drop(in);
    drop(out);
}

static void good(const char *kind, const char *file, const char *plain, long (*decoder)(buf, buf))
{
    /* With no room left, liblzma may not see the end marker of an .lzma file. */
    buf in = load(file), want = load(plain), out = get(want.n + (strstr(file, ".lzma") != NULL));
    long n = decoder(in, out);
    check(n == (long)want.n && !memcmp(out.p, want.p, want.n), kind, file, n);
    if (decoder == decode) {
        if (want.n) {                                  /* one byte too little room */
            buf small = get(want.n - 1);
            n = decoder(in, small);
            check(n == -LZMA_BUF_ERROR, "output too small:", file, n);
            drop(small);
        }
        if (in.n <= 600) {                             /* every shorter length */
            unsigned long cut;
            for (cut = 0; cut < in.n; cut++) {
                buf part = get(cut);
                memcpy(part.p, in.p, cut);
                n = decoder(part, out);
                /* A cut between two streams leaves a whole one. */
                check(n < 0 || (long)want.n > n, "cut short:", file, n);
                drop(part);
            }
        }
    }
    drop(in);
    drop(want);
    drop(out);
}

static void bad(const char *kind, const char *file, unsigned long room, unsigned long error,
                long (*decoder)(buf, buf))
{
    buf in = load(file), out = get(room);
    long n = decoder(in, out);
    check(n == -(long)error, kind, file, n);
    drop(in);
    drop(out);
}

static void run(const char *line, int print)
{
    char kind[16], a[64], b[64];
    unsigned long n = 0, crc = 0;
    int got;
    if (sscanf(line, "%15s %63s %63s %lu %lx", kind, a, b, &n, &crc) < 3) {
        printf("bad line: %s", line);
        exit(20);
    }
    if (!strcmp(kind, "plain")) {
        got = sscanf(line, "%*s %*s %lu %lx", &n, &crc);
        if (!print) {
            buf p = load(a);
            check(got == 2 && p.n == n && crc32(p.p, p.n) == crc, kind, a, p.n);
            drop(p);
        }
        else golden(a);
    } else if (print) {
        return;
    } else if (!strcmp(kind, "file")) {
        good(kind, a, b, decode);
        good("file in steps", a, b, decode_steps);
        good("file in bytes", a, b, decode_bytes);
        if (strstr(a, ".xz")) good("file in one call", a, b, decode_xz);
    } else if (!strcmp(kind, "badfile")) {
        bad(kind, a, strtoul(b, NULL, 10), n, decode);
        bad("badfile in steps", a, strtoul(b, NULL, 10), n, decode_steps);
    } else if (!strcmp(kind, "pack")) {               /* the same bytes on every machine */
        buf in, out;
#ifndef __amigaos__
        if (!strncmp(b, "xpk", 3)) { skipped++; return; }
#endif
        in = load(a);
        out = get(in.n + in.n / 16 + 2048);
        {
            long len = pack_as(b, in, out);
            check(len == (long)n && crc32(out.p, len) == crc, b, a, len);
        }
        drop(in);
        drop(out);
#ifdef __amigaos__
    } else if (!strcmp(kind, "xpk")) {
        good(kind, a, b, unxpk);
    } else if (!strcmp(kind, "badxpk")) {             /* the exact XPK error */
        buf in = load(a), out = get(strtoul(b, NULL, 10));
        unxpk(in, out);
        check(unxpk_err == -(long)n, kind, a, unxpk_err);
        drop(in);
        drop(out);
#else
    } else if (!strcmp(kind, "xpk") || !strcmp(kind, "badxpk")) {
        skipped++;
#endif
    } else {
        printf("bad line: %s", line);
        exit(20);
    }
}

static void run_file(const char *name, int print)
{
    char line[200];
    FILE *f = open_in_dir(name, "r");
    while (fgets(line, sizeof line, f))
        if (*line == '<') { line[strcspn(line, "\r\n")] = 0; run_file(line + 1, print); }
        else if (*line != '#' && *line != '\n' && *line != '\r') run(line, print);
    fclose(f);
}

int main(int argc, char **argv)
{
    if (argc < 2) { printf("usage: test_corpus DIR\n"); return 20; }
    dir = argv[1];
#ifdef __amigaos__
    LzmaBase = OpenLibrary((CONST_STRPTR)"lzma.library", 1);
    XpkBase = OpenLibrary((CONST_STRPTR)XPKNAME, 0);
    if (!LzmaBase || !XpkBase) {
        printf("cannot open the libraries\n");
        if (LzmaBase) CloseLibrary(LzmaBase);
        if (XpkBase) CloseLibrary(XpkBase);
        return 20;
    }
    if (argc == 7 && !strcmp(argv[2], "xpk")) {
        buf in = load(argv[5]), out = get(in.n * 2 + 1024);
        long n = pack_xpk(in, out, atoi(argv[3]), atoi(argv[4]));
        FILE *f = open_in_dir(argv[6], "wb");
        if (n <= 0 || fwrite(out.p, 1, n, f) != (size_t)n) { printf("failed: %ld\n", n); failures++; }
        fclose(f);
        drop(in);
        drop(out);
    } else
#endif
    {
        int print = argc > 2 && !strcmp(argv[2], "golden");
        run_file("corpus/manifest.txt", print);
        if (!print)
            printf("corpus: %d checks, %d failures, %d lines skipped\n", checks, failures, skipped);
        if (!print && !checks) failures++;
    }
#ifdef __amigaos__
    CloseLibrary(XpkBase);
    CloseLibrary(LzmaBase);
#endif
    return failures ? 10 : 0;
}
