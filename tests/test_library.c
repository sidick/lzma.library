/* Calls every lzma.library vector and checks the results. Built for the Amiga
 * against the library, and for the host against the same sources directly.
 *   test_library              run the checks
 *   test_library write FILE   write an .xz file of the test data
 *   test_library read FILE    decode such a file and compare */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __amigaos__
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/lzma.h>
#include "version.h"
struct Library *LzmaBase;
#else
#include "lzma.h"
#include "lzmacore.h"
#define lzma_freeA(p) lzmac_free(p)
#endif

#define N     60000
#define CAP   61000
#define DICT  65536

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; \
    printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
/* What the rest of a test cannot do without. */
#define NEED(c) do { CHECK(c); if (failures) return; } while (0)

static uint8_t *src, *cmp, *out;

static void make_data(void)
{
    static const char *const words[] = { "amiga ", "copper ", "blitter ", "exec ",
        "library ", "chip ram ", "guru ", "workbench " };
    unsigned r = 12345;
    int n = 0;
    while (n < N) {
        const char *w;
        r = (r * 1103515245u + 12345u) & 0x7FFFFFFFu;
        for (w = words[(r >> 16) & 7]; *w && n < N; ) src[n++] = *w++;
        if (((r >> 20) & 15) == 0 && n < N) src[n++] = (uint8_t)(r >> 8);
    }
}

/* All of the data is in out. Clears it for the next check. */
static int same(size_t got)
{
    int ok = got == N && !memcmp(out, src, N);
    memset(out, 0, N);
    return ok;
}

static lzma_options_lzma lz;
static lzma_filter filters[2];
static void set_filters(uint32_t preset)
{
    CHECK(!lzma_lzma_preset(&lz, preset));
    lz.dict_size = DICT;
    filters[0].id = LZMA_FILTER_LZMA2; filters[0].options = &lz;
    filters[1].id = LZMA_VLI_UNKNOWN;  filters[1].options = NULL;
}

/* A program's own allocator, called back by the library. */
static int live, calls;
static void *my_alloc(void *opaque, size_t n, size_t size)
{
    if (opaque != &live) return NULL;
    live++; calls++;
    return malloc(n * size);
}
static void my_free(void *opaque, void *p) { if (p) { live -= opaque == &live; free(p); } }
static const lzma_allocator mine = { my_alloc, my_free, &live };

static void test_buffers(void)
{
    static const uint32_t presets[] = { 0, 2, 4, 6 };
    size_t c, i, d, in, bound = lzma_stream_buffer_bound(N);
    uint64_t limit;
    CHECK(lzma_version_number() == LZMA_VERSION);
    CHECK(!strcmp(lzma_version_string(), LZMA_VERSION_STRING));
    NEED(bound > N && bound <= CAP);
    for (i = 0; i < sizeof presets / sizeof *presets; i++) {
        set_filters(presets[i]);
        c = in = d = 0;
        CHECK(lzma_stream_buffer_encode(filters, LZMA_CHECK_SHA256, i & 1 ? &mine : NULL, src, N, cmp, &c, CAP) == LZMA_OK);
        CHECK(c > 0 && c < N / 2);
        limit = UINT64_MAX;
        CHECK(lzma_stream_buffer_decode(&limit, 0, i & 1 ? &mine : NULL, cmp, &in, c, out, &d, N) == LZMA_OK);
        CHECK(in == c && same(d));
    }
    CHECK(calls > 0 && live == 0);
    c = in = d = 0;
    CHECK(lzma_easy_buffer_encode(0, LZMA_CHECK_CRC32, NULL, src, N, cmp, &c, CAP) == LZMA_OK);
    limit = 5000;                           /* it says what it needs */
    CHECK(lzma_stream_buffer_decode(&limit, 0, NULL, cmp, &in, c, out, &d, N) == LZMA_MEMLIMIT_ERROR);
    CHECK(limit > 5000 && limit < 1000000 && in == 0 && d == 0);
    CHECK(lzma_easy_encoder_memusage(6) > 0x5000000 && lzma_easy_encoder_memusage(6) < 0x7000000);
    CHECK(lzma_easy_decoder_memusage(6) > 0x800000 && lzma_easy_decoder_memusage(6) < 0x900000);
    CHECK(lzma_easy_encoder_memusage(77) == UINT64_MAX);

    set_filters(1);
    CHECK(lzma_raw_encoder_memusage(filters) > lzma_raw_decoder_memusage(filters));
    CHECK(lzma_raw_decoder_memusage(filters) > DICT && lzma_raw_decoder_memusage(filters) < 3 * DICT);
    c = in = d = 0;
    CHECK(lzma_raw_buffer_encode(filters, NULL, src, N, cmp, &c, CAP) == LZMA_OK);
    CHECK(lzma_raw_buffer_decode(filters, NULL, cmp, &in, c, out, &d, N) == LZMA_OK);
    CHECK(in == c && same(d));
    c = 0;
    CHECK(lzma_raw_buffer_encode(filters, NULL, src, N, cmp, &c, 100) == LZMA_BUF_ERROR && c == 0);
}

/* Runs the coder s in small steps. The output's size, or -1. */
static long run(lzma_stream *s, const uint8_t *in, size_t n, uint8_t *to, size_t cap, size_t step)
{
    lzma_ret r = LZMA_OK;
    size_t given = 0, room = 0;
    s->next_in = in; s->next_out = to; s->avail_in = s->avail_out = 0;
    s->total_in = s->total_out = 0;
    while (r == LZMA_OK) {
        if (!s->avail_in && given < n) {
            s->avail_in = n - given < step ? n - given : step;
            given += s->avail_in;
        }
        if (!s->avail_out && room < cap) {
            s->avail_out = cap - room < step ? cap - room : step;
            room += s->avail_out;
        }
        r = lzma_code(s, given == n ? LZMA_FINISH : LZMA_RUN);
    }
    return r == LZMA_STREAM_END ? (long)s->total_out : -1;
}

static void test_streams(void)
{
    lzma_stream s = LZMA_STREAM_INIT;
    uint64_t in = 1, done = 1;
    long c;
    set_filters(1);
    s.allocator = &mine;
    CHECK(lzma_easy_encoder(&s, 0, LZMA_CHECK_CRC64) == LZMA_OK);
    c = run(&s, src, N, cmp, CAP, 7000);
    NEED(c > 0);
    lzma_get_progress(&s, &in, &done);
    CHECK(in == N && done == (uint64_t)c && live > 0);

    CHECK(lzma_stream_decoder(&s, 5000, LZMA_TELL_ANY_CHECK) == LZMA_OK);
    s.next_in = cmp; s.avail_in = c; s.next_out = out; s.avail_out = N;
    CHECK(lzma_memlimit_get(&s) == 5000);
    CHECK(lzma_code(&s, LZMA_RUN) == LZMA_GET_CHECK && lzma_get_check(&s) == LZMA_CHECK_CRC64);
    CHECK(lzma_code(&s, LZMA_RUN) == LZMA_MEMLIMIT_ERROR);
    CHECK(lzma_memusage(&s) > 5000 && lzma_memusage(&s) < 1000000);
    CHECK(lzma_memlimit_set(&s, 0x100000000ull) == LZMA_OK && lzma_memlimit_get(&s) == 0x100000000ull);
    CHECK(lzma_code(&s, LZMA_FINISH) == LZMA_STREAM_END && same(N - s.avail_out));

    CHECK(lzma_auto_decoder(&s, UINT64_MAX, 0) == LZMA_OK);
    CHECK(run(&s, cmp, c, out, N, 1000) == N && same(N));
    CHECK(lzma_stream_encoder(&s, filters, LZMA_CHECK_NONE) == LZMA_OK);
    c = run(&s, src, N, cmp, CAP, 1000);
    CHECK(lzma_stream_decoder(&s, UINT64_MAX, 0) == LZMA_OK);
    CHECK(run(&s, cmp, c, out, N, 1000) == N && same(N));
    CHECK(lzma_alone_encoder(&s, &lz) == LZMA_OK);
    c = run(&s, src, N, cmp, CAP, 1000);
    CHECK(lzma_alone_decoder(&s, UINT64_MAX) == LZMA_OK);
    CHECK(run(&s, cmp, c, out, N, 1000) == N && same(N));
    CHECK(lzma_microlzma_encoder(&s, &lz) == LZMA_OK);
    c = run(&s, src, N, cmp, CAP, CAP);
    CHECK(lzma_microlzma_decoder(&s, c, N, 1, DICT) == LZMA_OK);
    CHECK(run(&s, cmp, c, out, N, 1000) == N && same(N));
    CHECK(lzma_raw_encoder(&s, filters) == LZMA_OK);
    c = run(&s, src, N, cmp, CAP, 1000);
    CHECK(lzma_raw_decoder(&s, filters) == LZMA_OK);
    CHECK(run(&s, cmp, c, out, N, 1000) == N && same(N));

    /* Other options from the middle on. */
    CHECK(lzma_stream_encoder(&s, filters, LZMA_CHECK_CRC32) == LZMA_OK);
    s.next_in = src; s.avail_in = N / 2; s.next_out = cmp; s.avail_out = CAP;
    CHECK(lzma_code(&s, LZMA_FULL_FLUSH) == LZMA_STREAM_END);
    lz.lc = 0;
    CHECK(lzma_filters_update(&s, filters) == LZMA_OK);
    s.avail_in = N - N / 2;
    CHECK(lzma_code(&s, LZMA_FINISH) == LZMA_STREAM_END);
    c = CAP - s.avail_out;
    CHECK(lzma_stream_decoder(&s, UINT64_MAX, 0) == LZMA_OK);
    CHECK(run(&s, cmp, c, out, N, 1000) == N && same(N));
    lzma_end(&s);
    CHECK(live == 0 && s.internal == NULL);
}

/* "hello, amiga\n" as an .lz file, put together by its specification. */
static void test_lzip(void)
{
    static const uint8_t lz_file[] = {
        0x4C, 0x5A, 0x49, 0x50, 0x01, 0x0C, 0x00, 0x34, 0x19, 0x49, 0xEE, 0x8D, 0xEF, 0x8C,
        0x68, 0xE2, 0xB4, 0xA9, 0x80, 0x08, 0x9D, 0xEF, 0xF3, 0x2F, 0xFF, 0xFE, 0xDC, 0x88,
        0x00, 0x8F, 0x0D, 0x51, 0xAD, 0x0D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x31,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    lzma_stream s = LZMA_STREAM_INIT;
    CHECK(lzma_lzip_decoder(&s, UINT64_MAX, 0) == LZMA_OK);
    CHECK(run(&s, lz_file, sizeof lz_file, out, N, 5) == 13 && !memcmp(out, "hello, amiga\n", 13));
    lzma_end(&s);
}

static void test_filters(void)
{
    static const char text[] = "x86 lzma2:preset=1,dict=64KiB";
    lzma_filter f[LZMA_FILTERS_MAX + 1], g[LZMA_FILTERS_MAX + 1], h;
    uint8_t b[32];
    uint32_t size = 0;
    size_t pos = 0, in = 0;
    char *s = NULL;
    int at = -1;
    CHECK(lzma_filter_encoder_is_supported(LZMA_FILTER_LZMA2) && lzma_filter_decoder_is_supported(LZMA_FILTER_LZMA1));
    CHECK(!lzma_filter_encoder_is_supported(0x1234567890ull) && !lzma_filter_decoder_is_supported(0x2100000000ull));
    CHECK(lzma_mf_is_supported(LZMA_MF_BT4) && !lzma_mf_is_supported((lzma_match_finder)99));
    CHECK(lzma_mode_is_supported(LZMA_MODE_NORMAL) && !lzma_mode_is_supported((lzma_mode)99));
    CHECK(lzma_lzma_preset(&lz, 77));

    NEED(lzma_str_to_filters(text, &at, f, 0, NULL) == NULL);
    CHECK(at == (int)strlen(text) && f[0].id == LZMA_FILTER_X86 && f[1].id == LZMA_FILTER_LZMA2);
    NEED(lzma_filters_copy(f, g, &mine) == LZMA_OK);
    CHECK(live > 0 && g[1].options != f[1].options);
    NEED(lzma_str_from_filters(&s, g, LZMA_STR_ENCODER, NULL) == LZMA_OK && s);
    CHECK(!strncmp(s, "x86 lzma2:dict=64KiB,", 21));
    lzma_freeA(s);
    s = NULL;
    NEED(lzma_str_list_filters(&s, LZMA_FILTER_DELTA, LZMA_STR_ENCODER, NULL) == LZMA_OK && s);
    CHECK(!strcmp(s, "delta:dist=<1-256>"));
    lzma_freeA(s);
    lzma_freeA(NULL);
    lzma_filters_free(g, &mine);
    CHECK(live == 0 && g[0].id == LZMA_VLI_UNKNOWN);

    CHECK(lzma_properties_size(&size, &f[1]) == LZMA_OK && size == 1);
    CHECK(lzma_properties_encode(&f[1], b) == LZMA_OK && b[0] == 8);
    h.id = LZMA_FILTER_LZMA2;
    NEED(lzma_properties_decode(&h, NULL, b, 1) == LZMA_OK);
    CHECK(((lzma_options_lzma *)h.options)->dict_size == DICT);
    lzma_freeA(h.options);
    CHECK(lzma_filter_flags_size(&size, &f[1]) == LZMA_OK && size == 3);
    CHECK(lzma_filter_flags_encode(&f[1], b, &pos, sizeof b) == LZMA_OK && pos == 3);
    NEED(lzma_filter_flags_decode(&h, NULL, b, &in, pos) == LZMA_OK);
    CHECK(in == 3 && h.id == LZMA_FILTER_LZMA2 && ((lzma_options_lzma *)h.options)->dict_size == DICT);
    lzma_freeA(h.options);
    lzma_filters_free(f, NULL);
}

static void test_checks(void)
{
    static const uint8_t nine[] = "123456789";
    CHECK(lzma_check_is_supported(LZMA_CHECK_SHA256) && !lzma_check_is_supported((lzma_check)15));
    CHECK(lzma_check_size(LZMA_CHECK_CRC64) == 8 && lzma_check_size((lzma_check)99) == UINT32_MAX);
    CHECK(lzma_crc32(nine, 9, 0) == 0xCBF43926u && lzma_crc32(nine + 4, 5, lzma_crc32(nine, 4, 0)) == 0xCBF43926u);
    CHECK(lzma_crc64(nine, 9, 0) == 0x995DC9BBDF1939FAull);
    CHECK(lzma_crc64(nine + 4, 5, lzma_crc64(nine, 4, 0)) == 0x995DC9BBDF1939FAull);
}

static void test_vli(void)
{
    uint8_t b[LZMA_VLI_BYTES_MAX];
    size_t n = 0, in = 0;
    lzma_vli v = 0;
    CHECK(lzma_vli_size(0x123456789ABCull) == 7 && lzma_vli_size(127) == 1);
    CHECK(lzma_vli_encode(0x123456789ABCull, NULL, b, &n, sizeof b) == LZMA_OK && n == 7);
    CHECK(lzma_vli_decode(&v, NULL, b, &in, n) == LZMA_OK && in == 7 && v == 0x123456789ABCull);
}

static void test_bcj(void)
{
    size_t a, b;
    memcpy(out, src, 4000);
    for (a = 0; a + 8 <= 4000; a += 8) { out[a] = 0xE8; out[a + 4] = 0; out[a + 3] = 0x94; out[a + 7] = 0x17; }
    memcpy(cmp, out, 4000);
#define BOTH(x) \
    a = lzma_bcj_##x##_encode(0x1000, cmp, 4000); \
    CHECK(a > 3900 && a <= 4000 && memcmp(cmp, out, 4000)); \
    b = lzma_bcj_##x##_decode(0x1000, cmp, 4000); \
    CHECK(a == b && !memcmp(cmp, out, 4000))
    BOTH(x86);
    BOTH(arm64);
    for (a = 0; a + 8 <= 4000; a += 8) { out[a] = 0xEF; out[a + 1] = 0; }
    memcpy(cmp, out, 4000);
    BOTH(riscv);
    memset(out, 0, N);
}

/* An .xz file put together from its parts, and its index. */
static void test_blocks(void)
{
    lzma_stream_flags sf, back;
    lzma_block b;
    lzma_filter f[LZMA_FILTERS_MAX + 1];
    lzma_stream s = LZMA_STREAM_INIT;
    lzma_index *x, *y = NULL;
    lzma_index_hash *hash;
    lzma_index_iter it;
    uint64_t limit = UINT64_MAX;
    size_t pos = LZMA_STREAM_HEADER_SIZE, start, in, d = 0;
    lzma_ret r;
    set_filters(1);
    memset(&sf, 0, sizeof sf);
    sf.check = LZMA_CHECK_CRC32;
    CHECK(lzma_stream_header_encode(&sf, cmp) == LZMA_OK);
    CHECK(lzma_stream_header_decode(&back, cmp) == LZMA_OK && back.check == LZMA_CHECK_CRC32);

    memset(&b, 0, sizeof b);
    b.check = LZMA_CHECK_CRC32;
    b.filters = filters;
    CHECK(lzma_block_buffer_bound(N) > N && lzma_block_buffer_bound(N) < CAP);
    NEED(lzma_block_buffer_encode(&b, NULL, src, N, cmp, &pos, CAP) == LZMA_OK);
    CHECK(b.uncompressed_size == N && lzma_block_total_size(&b) == pos - LZMA_STREAM_HEADER_SIZE);
    start = LZMA_STREAM_HEADER_SIZE;
    {   /* read it back, in one call and in steps */
        lzma_block c;
        memset(&c, 0, sizeof c);
        c.version = 1;
        c.check = LZMA_CHECK_CRC32;
        c.filters = f;
        c.header_size = lzma_block_header_size_decode(cmp[start]);
        CHECK(c.header_size == b.header_size);
        NEED(lzma_block_header_decode(&c, NULL, cmp + start) == LZMA_OK);
        CHECK(lzma_block_compressed_size(&c, lzma_block_unpadded_size(&b)) == LZMA_OK && c.compressed_size == b.compressed_size);
        in = start + c.header_size;
        CHECK(lzma_block_buffer_decode(&c, NULL, cmp, &in, pos, out, &d, N) == LZMA_OK && in == pos && same(d));
        c.compressed_size = c.uncompressed_size = LZMA_VLI_UNKNOWN;
        CHECK(lzma_block_decoder(&s, &c) == LZMA_OK);
        CHECK(run(&s, cmp + start + c.header_size, pos - start - c.header_size, out, N, 900) == N && same(N));
        lzma_filters_free(f, NULL);
    }
    NEED((x = lzma_index_init(NULL)) != NULL);
    CHECK(lzma_index_append(x, NULL, lzma_block_unpadded_size(&b), N) == LZMA_OK);
    CHECK(lzma_index_memusage(1, 1) > 0 && lzma_index_memusage(1, 0x1000000000ull) > 0x1000000000ull);
    CHECK(lzma_index_memused(x) > 0 && lzma_index_memused(x) < 100000);
    CHECK(lzma_index_total_size(x) == lzma_block_total_size(&b));

    /* The hash agrees with the index it belongs to. */
    NEED((hash = lzma_index_hash_init(NULL, NULL)) != NULL);
    CHECK(lzma_index_hash_append(hash, lzma_block_unpadded_size(&b), N) == LZMA_OK);
    CHECK(lzma_index_hash_size(hash) == lzma_index_size(x));
    start = pos;
    CHECK(lzma_index_buffer_encode(x, cmp, &pos, CAP) == LZMA_OK && pos - start == lzma_index_size(x));
    in = start;
    CHECK(lzma_index_hash_decode(hash, cmp, &in, pos) == LZMA_STREAM_END && in == pos);
    lzma_index_hash_end(hash, NULL);
    in = start;
    CHECK(lzma_index_buffer_decode(&y, &limit, NULL, cmp, &in, pos) == LZMA_OK && y && in == pos);
    CHECK(lzma_index_uncompressed_size(y) == N);
    lzma_index_end(y, NULL);
    y = NULL;
    CHECK(lzma_index_decoder(&s, &y, UINT64_MAX) == LZMA_OK);
    s.next_in = cmp + start; s.avail_in = pos - start;
    CHECK(lzma_code(&s, LZMA_RUN) == LZMA_STREAM_END && y && lzma_index_block_count(y) == 1);
    lzma_index_end(y, NULL);
    CHECK(lzma_index_encoder(&s, x) == LZMA_OK);
    s.next_out = out; s.avail_out = 1000;
    CHECK(lzma_code(&s, LZMA_RUN) == LZMA_STREAM_END && !memcmp(out, cmp + start, pos - start));

    sf.backward_size = lzma_index_size(x);
    CHECK(lzma_stream_footer_encode(&sf, cmp + pos) == LZMA_OK);
    CHECK(lzma_stream_footer_decode(&back, cmp + pos) == LZMA_OK && back.backward_size == sf.backward_size);
    CHECK(lzma_stream_flags_compare(&sf, &back) == LZMA_OK);
    pos += LZMA_STREAM_HEADER_SIZE;
    CHECK(lzma_index_stream_flags(x, &sf) == LZMA_OK && lzma_index_checks(x) == 1u << LZMA_CHECK_CRC32);
    CHECK(lzma_index_stream_size(x) == pos && lzma_index_file_size(x) == pos);
    in = d = 0;
    CHECK(lzma_stream_buffer_decode(&limit, 0, NULL, cmp, &in, pos, out, &d, N) == LZMA_OK && same(d));

    /* The whole file's index, found from its end. */
    y = NULL;
    CHECK(lzma_file_info_decoder(&s, &y, UINT64_MAX, pos) == LZMA_OK);
    s.next_in = cmp; s.avail_in = pos;
    while ((r = lzma_code(&s, LZMA_RUN)) == LZMA_SEEK_NEEDED) {
        s.next_in = cmp + s.seek_pos; s.avail_in = pos - s.seek_pos;
    }
    NEED(r == LZMA_STREAM_END && y);
    lzma_index_end(x, NULL);

    /* Two files, with 8 bytes of padding between them. */
    NEED((x = lzma_index_dup(y, NULL)) != NULL);
    CHECK(lzma_index_stream_padding(x, 8) == LZMA_OK && lzma_index_cat(x, y, NULL) == LZMA_OK);
    CHECK(lzma_index_stream_count(x) == 2 && lzma_index_file_size(x) == 2 * pos + 8);
    lzma_index_iter_init(&it, x);
    CHECK(!lzma_index_iter_next(&it, LZMA_INDEX_ITER_BLOCK) && it.stream.number == 1);
    CHECK(!lzma_index_iter_locate(&it, N + 5) && it.stream.number == 2 && it.block.uncompressed_file_offset == N);
    CHECK(lzma_index_iter_locate(&it, 0x100000000ull));
    lzma_index_iter_rewind(&it);
    CHECK(!lzma_index_iter_next(&it, LZMA_INDEX_ITER_STREAM) && it.stream.number == 1);
    lzma_index_end(x, NULL);

    /* A block in steps, and one that is stored. */
    memset(&b, 0, sizeof b);
    b.check = LZMA_CHECK_CRC32;
    b.compressed_size = b.uncompressed_size = LZMA_VLI_UNKNOWN;
    b.filters = filters;
    CHECK(lzma_block_header_size(&b) == LZMA_OK && lzma_block_header_encode(&b, cmp) == LZMA_OK);
    CHECK(lzma_block_encoder(&s, &b) == LZMA_OK);
    {
        long n = run(&s, src, N, cmp, CAP, 1000);
        CHECK(n > 0 && lzma_block_decoder(&s, &b) == LZMA_OK && run(&s, cmp, n, out, N, 1000) == N && same(N));
    }
    pos = 0;
    CHECK(lzma_block_uncomp_encode(&b, src, N, cmp, &pos, CAP) == LZMA_OK && pos > N);
    lzma_end(&s);
}

#ifdef __amigaos__
/* A caller may rely on d2-d7 and a2-a5 (a6 is the base). Load them with known
 * values around an lzma_easy_buffer_encode(), and look at them after. */
static int registers_kept(void)
{
    static ULONG before[10], after[10], args[4];
    static size_t pos;
    int i;
    for (i = 0; i < 10; i++) before[i] = 0x11110000UL * (i + 1) + i;
    before[0] = N;                         /* d2 */
    before[1] = CAP;                       /* d3 */
    before[6] = (ULONG)cmp;                /* a2 */
    before[7] = (ULONG)&pos;               /* a3 */
    args[0] = (ULONG)src;
    args[1] = (ULONG)LzmaBase;
    args[2] = (ULONG)after;
    __asm volatile (
        "movem.l d2-d7/a2-a6,-(sp)\n\t"
        "move.l %1,-(sp)\n\t"
        "move.l %0,a0\n\t"
        "movem.l (a0),d2-d7/a2-a5\n\t"
        "move.l (sp),a1\n\t"
        "move.l 4(a1),a6\n\t"
        "move.l (a1),a1\n\t"
        "sub.l a0,a0\n\t"
        "moveq #0,d0\n\t"
        "moveq #1,d1\n\t"
        "jsr -96(a6)\n\t"                  /* lzma_easy_buffer_encode, the 12th vector */
        "move.l (sp)+,a1\n\t"
        "move.l 8(a1),a0\n\t"
        "movem.l d2-d7/a2-a5,(a0)\n\t"
        "movem.l (sp)+,d2-d7/a2-a6"
        : : "g" (before), "g" (args) : "d0", "d1", "a0", "a1", "memory", "cc");
    return pos > 100 && !memcmp(before, after, sizeof before);
}

static void test_base(void)
{
    struct Library *again;
    CHECK(LzmaBase->lib_Version == LIB_VERSION && LzmaBase->lib_Revision == LIB_REVISION);
    CHECK(LzmaBase->lib_Node.ln_Type == NT_LIBRARY);
    CHECK(!strncmp((char *)LzmaBase->lib_IdString, "lzma.library ", 13));
    CHECK(LzmaBase->lib_OpenCnt == 1);
    again = OpenLibrary((CONST_STRPTR)"lzma.library", LIB_VERSION);
    CHECK(again == LzmaBase && LzmaBase->lib_OpenCnt == 2);
    if (again) CloseLibrary(again);
    CHECK(LzmaBase->lib_OpenCnt == 1);
    CHECK(OpenLibrary((CONST_STRPTR)"lzma.library", LIB_VERSION + 1) == NULL);
}

/* An expunge waits for the last close, then takes the library off the list. */
static void test_expunge(void)
{
    struct Node *n;
    Forbid();
    RemLibrary(LzmaBase);
    n = FindName(&SysBase->LibList, (CONST_STRPTR)"lzma.library");
    CHECK(n == &LzmaBase->lib_Node && (LzmaBase->lib_Flags & LIBF_DELEXP));
    CloseLibrary(LzmaBase);
    n = FindName(&SysBase->LibList, (CONST_STRPTR)"lzma.library");
    Permit();
    CHECK(n == NULL);
    LzmaBase = OpenLibrary((CONST_STRPTR)"lzma.library", LIB_VERSION);
    CHECK(LzmaBase != NULL);
}
#endif

static int file_mode(const char *mode, const char *name)
{
    FILE *f = fopen(name, *mode == 'w' ? "wb" : "rb");
    size_t c = 0, in = 0, d = 0;
    uint64_t limit = UINT64_MAX;
    int ok;
    if (!f) return 0;
    if (*mode == 'w') {
        set_filters(6);
        ok = lzma_stream_buffer_encode(filters, LZMA_CHECK_CRC64, NULL, src, N, cmp, &c, CAP) == LZMA_OK &&
             fwrite(cmp, 1, c, f) == c;
    } else {
        c = fread(cmp, 1, CAP, f);
        ok = lzma_stream_buffer_decode(&limit, 0, NULL, cmp, &in, c, out, &d, N) == LZMA_OK && same(d);
    }
    if (fclose(f)) ok = 0;
    printf("%s %s: %s\n", mode, name, ok ? "ok" : "FAILED");
    return ok;
}

int main(int argc, char **argv)
{
    int rc = 1;
#ifdef __amigaos__
    LzmaBase = OpenLibrary((CONST_STRPTR)"lzma.library", LIB_VERSION);
    if (!LzmaBase) { printf("cannot open lzma.library\n"); return 20; }
#endif
    src = malloc(N);
    cmp = malloc(CAP);
    out = malloc(N);
    if (src && cmp && out) {
        make_data();
        if (argc == 3) {
            rc = !file_mode(argv[1], argv[2]);
        } else {
#ifdef __amigaos__
            test_base();
            test_expunge();
            if (!LzmaBase) return 20;
            CHECK(registers_kept());
#endif
            test_buffers();
            test_streams();
            test_lzip();
            test_filters();
            test_checks();
            test_vli();
            test_bcj();
            test_blocks();
            printf("library: %d checks, %d failures\n", checks, failures);
            rc = failures != 0;
        }
    }
    free(src);
    free(cmp);
    free(out);
#ifdef __amigaos__
    CloseLibrary(LzmaBase);
#endif
    return rc ? 20 : 0;
}
