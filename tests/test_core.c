/* The codec without AmigaOS: round trips, damaged input, failing allocations.
 * For the host: it needs about 20 MB. test_library.c is for the Amiga. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lzmacore.h"
#include "lzma.h"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; \
    printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

/* What the rest of a test cannot do without. */
#define NEED(c) do { if (!(c)) { \
    printf("STOPPED line %d: %s\n", __LINE__, #c); exit(2); } } while (0)

static unsigned rng = 12345;
static unsigned next(void) { rng = rng * 1664525u + 1013904223u; return (rng & 0xFFFFFFFFu) >> 8; }

/* 0: zeros, 1: noise, 2: text with some noise */
static void make(unsigned char *b, size_t n, int kind)
{
    static const char *const words[] = { "amiga ", "copper ", "blitter ", "exec ",
        "library ", "chip ram ", "guru ", "workbench " };
    size_t i = 0;
    while (i < n) {
        const char *w = words[next() & 7];
        if (kind == 0) b[i++] = 0;
        else if (kind == 1 || (next() & 15) == 0) b[i++] = (unsigned char)next();
        else while (*w && i < n) b[i++] = (unsigned char)*w++;
    }
}

static int allocs_left = -1, live;
static void *test_alloc(size_t s)
{
    void *p;
    if (allocs_left == 0) return NULL;
    if (allocs_left > 0) allocs_left--;
    p = malloc(s);
    if (p) { memset(p, 0xA5, s); live++; }
    return p;
}
static void test_release(void *p) { live--; free(p); }

#define N 100000
static unsigned char src[N], cmp[N + 2000], bad[N + 2000], out[N + 1];

/* Presets with the dictionary cut to what the data needs. */
static lzma_options_lzma options(uint32_t preset, uint32_t dict)
{
    lzma_options_lzma o;
    NEED(!lzma_lzma_preset(&o, preset));
    if (o.dict_size > dict) o.dict_size = dict;
    return o;
}

static void roundtrip(size_t n, int kind, uint32_t preset, lzma_check check)
{
    size_t cap = lzma_stream_buffer_bound(n), c = 0, in = 0, d = 0;
    unsigned char *a = malloc(n + 1), *b = malloc(cap), *u = malloc(n + 1);
    lzma_options_lzma o = options(preset, 1 << 20);
    lzma_filter f[2] = { { LZMA_FILTER_LZMA2, &o }, { LZMA_VLI_UNKNOWN, NULL } };
    uint64_t limit = UINT64_MAX;
    NEED(a && b && u);
    make(a, n, kind);
    NEED(lzma_stream_buffer_encode(f, check, NULL, a, n, b, &c, cap) == LZMA_OK);
    CHECK(lzma_stream_buffer_decode(&limit, 0, NULL, b, &in, c, u, &d, n) == LZMA_OK);
    CHECK(in == c && d == n && !memcmp(a, u, n));
    if (n) {
        in = d = 0;
        CHECK(lzma_stream_buffer_decode(&limit, 0, NULL, b, &in, c, u, &d, n - 1) == LZMA_BUF_ERROR);
        CHECK(in == 0 && d == 0);
        limit = 1000;
        CHECK(lzma_stream_buffer_decode(&limit, 0, NULL, b, &in, c, u, &d, n) == LZMA_MEMLIMIT_ERROR);
        CHECK(limit > 1000);
    }
    free(a); free(b); free(u);
}

/* Runs a coder that is set up, in small steps. The output's size, or -1. */
static long run(lzma_stream *s, const unsigned char *in, size_t n, size_t instep,
                unsigned char *to, size_t cap, size_t outstep)
{
    lzma_ret r = LZMA_OK;
    size_t given = 0, room = 0;
    s->next_in = in; s->next_out = to; s->avail_in = s->avail_out = 0;
    while (r == LZMA_OK) {
        if (!s->avail_in && given < n) {
            s->avail_in = n - given < instep ? n - given : instep;
            given += s->avail_in;
        }
        if (!s->avail_out && room < cap) {
            s->avail_out = cap - room < outstep ? cap - room : outstep;
            room += s->avail_out;
        }
        r = lzma_code(s, given == n ? LZMA_FINISH : LZMA_RUN);
    }
    return r == LZMA_STREAM_END ? (long)s->total_out : -1;
}

enum { XZ, ALONE, MICRO, RAW, FORMATS };

static long pack(int format, uint32_t preset, lzma_vli prefilter)
{
    static lzma_options_delta delta = { .type = LZMA_DELTA_TYPE_BYTE, .dist = 4 };
    lzma_stream s = LZMA_STREAM_INIT;
    lzma_options_lzma o = options(preset, 1 << 17);
    lzma_filter f[3] = { { prefilter, prefilter == LZMA_FILTER_DELTA ? &delta : NULL },
                         { LZMA_FILTER_LZMA2, &o }, { LZMA_VLI_UNKNOWN, NULL } };
    lzma_filter *first = prefilter == LZMA_VLI_UNKNOWN ? f + 1 : f;
    lzma_ret r = format == XZ ? lzma_stream_encoder(&s, first, LZMA_CHECK_CRC64)
               : format == ALONE ? lzma_alone_encoder(&s, &o)
               : format == MICRO ? lzma_microlzma_encoder(&s, &o) : lzma_raw_encoder(&s, first);
    /* MicroLZMA wants everything in one call. */
    long n = r ? -1 : format == MICRO ? run(&s, src, N, N, cmp, sizeof cmp, sizeof cmp)
                    : run(&s, src, N, 7001, cmp, sizeof cmp, 500);
    lzma_end(&s);
    return n;
}

static long unpack(int format, const void *p, size_t n, size_t step, lzma_vli prefilter)
{
    static lzma_options_delta delta = { .type = LZMA_DELTA_TYPE_BYTE, .dist = 4 };
    lzma_stream s = LZMA_STREAM_INIT;
    lzma_options_lzma o = options(0, 1 << 17);
    lzma_filter f[3] = { { prefilter, prefilter == LZMA_FILTER_DELTA ? &delta : NULL },
                         { LZMA_FILTER_LZMA2, &o }, { LZMA_VLI_UNKNOWN, NULL } };
    lzma_ret r = format == XZ ? lzma_auto_decoder(&s, UINT64_MAX, 0)
               : format == ALONE ? lzma_alone_decoder(&s, UINT64_MAX)
               : format == MICRO ? lzma_microlzma_decoder(&s, n, N, 1, 1 << 17)
               : lzma_raw_decoder(&s, prefilter == LZMA_VLI_UNKNOWN ? f + 1 : f);
    long d = r ? -1 : run(&s, p, n, step, out, sizeof out, 333);
    lzma_end(&s);
    return d;
}

static void streams(void)
{
    static const uint32_t presets[] = { 0, 3, 4, 6, 9 | LZMA_PRESET_EXTREME };
    static const lzma_vli filters[] = { LZMA_FILTER_DELTA, LZMA_FILTER_X86, LZMA_FILTER_POWERPC,
        LZMA_FILTER_IA64, LZMA_FILTER_ARM, LZMA_FILTER_ARMTHUMB, LZMA_FILTER_SPARC,
        LZMA_FILTER_ARM64, LZMA_FILTER_RISCV };
    size_t i;
    long c = 0, k;
    int f;
    make(src, N, 2);
    for (i = 0; i < sizeof presets / sizeof *presets; i++)
        for (f = 0; f < FORMATS; f++) {
            c = pack(f, presets[i], LZMA_VLI_UNKNOWN);
            NEED(c > 0 && c < N);
            CHECK(unpack(f, cmp, c, 777, LZMA_VLI_UNKNOWN) == N && !memcmp(src, out, N));
        }
    for (i = 0; i < sizeof filters / sizeof *filters; i++) {
        make(src, N, 1);
        for (k = 0; k < N; k += 4) src[k] = (unsigned char)(i & 1 ? 0x48 : 0xE8);
        for (f = XZ; f <= RAW; f += RAW) {
            c = pack(f, 1, filters[i]);
            NEED(c > 0);
            CHECK(unpack(f, cmp, c, 4096, filters[i]) == N && !memcmp(src, out, N));
        }
    }
    make(src, N, 2);
    c = pack(XZ, 1, LZMA_VLI_UNKNOWN);
    NEED(c > 0);
    for (k = 0; k < c; k += 1 + c / 300) CHECK(unpack(XZ, cmp, k, 4096, LZMA_VLI_UNKNOWN) == -1);
    for (i = 0; i < 2000; i++) {          /* the checks catch all damage */
        memcpy(bad, cmp, c);
        bad[next() % c] ^= (unsigned char)(1 + next() % 255);
        CHECK(unpack(XZ, bad, c, 4096, LZMA_VLI_UNKNOWN) == -1);
    }
    c = pack(ALONE, 1, LZMA_VLI_UNKNOWN);   /* no check: it only must not crash */
    for (i = 0; i < 2000; i++) {
        memcpy(bad, cmp, c);
        bad[next() % c] ^= (unsigned char)(1 + next() % 255);
        unpack(ALONE, bad, c, 4096, LZMA_VLI_UNKNOWN);
    }
}

/* The index of a file, found from its end, and random access with it. */
static void indexes(void)
{
    lzma_stream s = LZMA_STREAM_INIT;
    lzma_index *x = NULL, *copy;
    lzma_index_iter it;
    long c = pack(XZ, 1, LZMA_VLI_UNKNOWN);
    lzma_ret r;
    NEED(c > 0 && lzma_file_info_decoder(&s, &x, UINT64_MAX, c) == LZMA_OK);
    s.next_in = cmp; s.avail_in = c;
    while ((r = lzma_code(&s, LZMA_RUN)) == LZMA_SEEK_NEEDED) {
        NEED(s.seek_pos <= (uint64_t)c);
        s.next_in = cmp + s.seek_pos; s.avail_in = c - s.seek_pos;
    }
    NEED(r == LZMA_STREAM_END && x);
    lzma_end(&s);
    CHECK(lzma_index_uncompressed_size(x) == N && lzma_index_file_size(x) == (lzma_vli)c);
    NEED((copy = lzma_index_dup(x, NULL)) != NULL);
    CHECK(lzma_index_cat(x, copy, NULL) == LZMA_OK);
    CHECK(lzma_index_stream_count(x) == 2 && lzma_index_uncompressed_size(x) == 2 * N);
    lzma_index_iter_init(&it, x);
    CHECK(!lzma_index_iter_locate(&it, N + 5) && it.stream.number == 2 &&
          it.block.uncompressed_file_offset == N);
    CHECK(lzma_index_iter_locate(&it, 2 * N));
    lzma_index_end(x, NULL);
}

/* What the library allocates for the caller. */
static void strings(void)
{
    lzma_filter f[LZMA_FILTERS_MAX + 1];
    char *s = NULL;
    int at = -1;
    CHECK(lzma_str_to_filters("delta:dist=4 lzma2:preset=3,dict=64KiB", &at, f, 0, NULL) == NULL);
    CHECK(f[0].id == LZMA_FILTER_DELTA && f[1].id == LZMA_FILTER_LZMA2 && f[2].id == LZMA_VLI_UNKNOWN);
    NEED(lzma_str_from_filters(&s, f, LZMA_STR_ENCODER, NULL) == LZMA_OK && s);
    CHECK(strstr(s, "delta:dist=4") && strstr(s, "dict=64KiB"));
    lzmac_free(s);
    lzma_filters_free(f, NULL);
    CHECK(lzma_str_to_filters("lzma2:dict=1", &at, f, 0, NULL) != NULL && at > 0);
    CHECK(live == 0);
}

static void failing_allocations(void)
{
    static const uint32_t presets[] = { 0, 3, 6 };
    size_t i;
    int f, n;
    long c = -1, d;
    for (i = 0; i < sizeof presets / sizeof *presets; i++)
        for (f = 0; f < FORMATS; f++) {
            for (n = 0; n < 100; n++) {
                allocs_left = n;
                c = pack(f, presets[i], LZMA_VLI_UNKNOWN);
                CHECK(live == 0);
                if (c > 0) break;
            }
            NEED(n > 0 && n < 100);
            for (n = 0; n < 100; n++) {
                allocs_left = n;
                d = unpack(f, cmp, c, 4096, LZMA_VLI_UNKNOWN);
                CHECK(live == 0);
                if (d == N) break;
            }
            NEED(n > 0 && n < 100);
            allocs_left = -1;
        }
}

int main(void)
{
    static const size_t sizes[] = { 0, 1, 11, 255, 4096, 65535, 65536, 131073, 300000 };
    static const uint32_t presets[] = { 0, 1, 2, 3, 4, 6, 9 | LZMA_PRESET_EXTREME };
    static const lzma_check kinds[] = { LZMA_CHECK_NONE, LZMA_CHECK_CRC32, LZMA_CHECK_CRC64, LZMA_CHECK_SHA256 };
    static const lzmac_allocator a = { test_alloc, test_release };
    size_t i, l;
    int k;
    lzmac_set_allocator(&a);
    CHECK(lzma_version_number() == LZMA_VERSION && !strcmp(lzma_version_string(), LZMA_VERSION_STRING));
    CHECK(lzma_crc32((const uint8_t *)"123456789", 9, 0) == 0xCBF43926u);
    CHECK(lzma_crc64((const uint8_t *)"123456789", 9, 0) == 0x995DC9BBDF1939FAull);
    for (i = 0; i < 4; i++) CHECK(lzma_check_is_supported(kinds[i]));
    for (i = 0; i < sizeof sizes / sizeof *sizes; i++)
        for (k = 0; k < 3; k++)
            for (l = 0; l < sizeof presets / sizeof *presets; l++)
                roundtrip(sizes[i], k, presets[l], kinds[(i + k + l) & 3]);
    streams();
    indexes();
    strings();
    failing_allocations();
    CHECK(live == 0);
    printf("core: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
