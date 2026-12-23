/* Times lzma.library at the presets the XPK packer uses, on emulated and real
 * Amigas (Kickstart 2.0 up). bench.dat must be in the current directory.
 *   bench [LIBRARY] [CACHES] [QUICK]
 * LIBRARY is another file than lzma.library. CACHES turns the CPU's caches on
 * for the run, for a machine started without SetPatch. QUICK leaves out the slow presets, 4 and 6.
 * Ctrl-C stops it. release/BENCH.txt is the guide for users, and tools/bench.py
 * runs this in emulators and reads its output. */
#include <string.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/lzma.h>
#include <proto/timer.h>

#define CHUNK (128UL * 1024)

extern struct ExecBase *SysBase;
struct Library *LzmaBase;
struct Device *TimerBase;

static const int presets[] = { 0, 3, 4, 6 };
#define PRESETS (sizeof presets / sizeof *presets)

/* dos.library's output: printf() would need the maths libraries. Every number
 * is a longword. */
#define say(fmt, ...) do { LONG a_[] = { __VA_ARGS__ }; \
    VPrintf((CONST_STRPTR)(fmt), a_); Flush(Output()); } while (0)

typedef unsigned long long ticks;

static ULONG rate;                  /* E-clock ticks in a second */
static ticks now(void)
{
    struct EClockVal e;
    rate = ReadEClock(&e);
    return (ticks)e.ev_hi << 32 | e.ev_lo;
}

static int stopped(void)
{
    static int stop;
    if (!stop && (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)) {
        say("*** stopped\n", 0);
        stop = 1;
    }
    return stop;
}

/* movec cacr,d0; rte. Supervisor() calls it. The bits differ between CPUs. */
static const UWORD read_cacr[] = { 0x4E7A, 0x0002, 0x4E73 };

/* Whether the CPU's own library is there, and the data cache in copyback mode:
 * on a 68040 or 68060 the speeds depend on both. The cache can still be
 * write-through for some addresses, if the MMU tables say so. */
static void say_cpu(void)
{
    static const char *const names[] = { "68060.library", "68040.library", "mmu.library" };
    ULONG cacr = CacheControl(0, 0), i;
    UWORD attn = SysBase->AttnFlags;
    say("CPU: %s (flags %04lx), exec %ld.%ld\n",
        (LONG)(attn & 0x80 ? "68060" : attn & AFF_68040 ? "68040" : attn & AFF_68030 ? "68030" :
               attn & AFF_68020 ? "68020" : attn & AFF_68010 ? "68010" : "68000"),
        attn, SysBase->LibNode.lib_Version, SysBase->LibNode.lib_Revision);
    if (attn & AFF_68020)
        say("CACR register: %08lx\n", Supervisor((ULONG (*)())(ULONG)read_cacr));
    say("data cache %s, copyback %s\n", (LONG)(cacr & CACRF_EnableD ? "on" : "off"),
        (LONG)(cacr & CACRF_CopyBack ? "on" : "off"));
    for (i = 0; i < sizeof names / sizeof *names; i++) {
        struct Library *lib;
        LONG version = 0, revision = 0;
        Forbid();
        lib = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)names[i]);
        if (lib) { version = lib->lib_Version; revision = lib->lib_Revision; }
        Permit();
        if (lib) say("%s %ld.%ld\n", (LONG)names[i], version, revision);
    }
}

/* Speed in hundredths of a KB/s. */
static ULONG speed(ULONG bytes, ticks t) { return t ? (ticks)bytes * 100 * rate / 1024 / t : 0; }

static char *src, *dst, *back;
static ULONG cap;

/* Whether bench.dat is whole and the right one: other data has other speeds. */
static int data_ok(BPTR f)
{
    ULONG n, i, chunks = 0, a = 0, b = 0;
    while (Read(f, &n, 4) == 4) {
        if (n != CHUNK || Read(f, src, n) != (LONG)n) return 0;
        for (i = 0; i < n; i++) b += a += (UBYTE)src[i];
        chunks++;
    }
    return chunks == 2 && b == 0x9dd97e18UL;
}

/* All of the data at one preset, as the XPK packer does it: .xz files without a
 * check, and a dictionary of one chunk. Each call is repeated for half a second, so
 * that a fast machine is timed well too. 0: a preset with no result; -1: give up. */
static int run_preset(BPTR f, int preset)
{
    lzma_options_lzma o;
    lzma_filter filters[2] = { { LZMA_FILTER_LZMA2, &o }, { LZMA_VLI_UNKNOWN, NULL } };
    ULONG n, in = 0, out = 0, permille, p, u;
    ticks pack = 0, unpack = 0, start, t;
    int rc = 1;

    say("preset %ld: ", preset);
    lzma_lzma_preset(&o, preset);
    o.dict_size = CHUNK;
    Seek(f, 0, OFFSET_BEGINNING);
    while (rc > 0 && Read(f, &n, 4) == 4 && n <= CHUNK && Read(f, src, n) == (LONG)n) {
        size_t packed, len, at;
        lzma_ret r;
        ULONG times = 0;
        start = now();
        do {
            packed = 0;
            r = lzma_stream_buffer_encode(filters, LZMA_CHECK_NONE, NULL, (uint8_t *)src, n,
                                          (uint8_t *)dst, &packed, cap);
            times++;
            t = now() - start;
        } while (r == LZMA_OK && t < rate / 2);
        if (r != LZMA_OK) {                               /* on a small machine */
            if (r == LZMA_MEM_ERROR) say("not enough memory\n", 0);
            else say("error %ld\n", r);
            rc = 0;
            break;
        }
        pack += t / times;
        if (stopped()) { rc = -1; break; }
        memset(back, 0, n);
        times = 0;
        start = now();
        do {
            uint64_t limit = UINT64_MAX;
            len = at = 0;
            r = lzma_stream_buffer_decode(&limit, 0, NULL, (uint8_t *)dst, &at, packed,
                                          (uint8_t *)back, &len, n);
            times++;
            t = now() - start;
        } while (r == LZMA_OK && t < rate / 2);
        unpack += t / times;
        if (r == LZMA_MEM_ERROR) { say("not enough memory\n", 0); rc = 0; break; }
        if (r != LZMA_OK || len != n || memcmp(src, back, n)) { say("WRONG DATA\n", 0); rc = -1; break; }
        in += n;
        out += packed;
        if (stopped()) { rc = -1; break; }
    }
    if (rc > 0 && in != 2 * CHUNK) { say("cannot read bench.dat\n", 0); rc = -1; }
    if (rc > 0) {
        permille = 1000 - (out * 125 + in / 16) / (in / 8);      /* below 32 bits */
        p = speed(in, pack);
        u = speed(in, unpack);
        say("saves %ld.%ld%%, packs %lu.%02lu KB/s, unpacks %lu.%02lu KB/s, memory %lu + %lu KB\n",
            permille / 10, permille % 10, p / 100, p % 100, u / 100, u % 100,
            (ULONG)(lzma_raw_encoder_memusage(filters) >> 10),
            (ULONG)(lzma_raw_decoder_memusage(filters) >> 10));
    }
    return rc;
}

int main(int argc, char **argv)
{
    static struct timerequest req;
    const ULONG caches = CACRF_EnableI | CACRF_EnableD | CACRF_IBE | CACRF_DBE | CACRF_CopyBack;
    LONG args[3] = { 0, 0, 0 };                           /* LIBRARY, CACHES, QUICK */
    struct RDArgs *rd;
    ULONG i, before = 0;
    int rc = 20;
    BPTR f = 0;

    (void)argv;
    if (!argc) return 20;                                 /* Workbench: there is no output */
    rd = ReadArgs((CONST_STRPTR)"LIBRARY,CACHES/S,QUICK/S", args, NULL);
    if (!rd) { PrintFault(IoErr(), (CONST_STRPTR)"bench"); return 20; }
    LzmaBase = OpenLibrary(args[0] ? (CONST_STRPTR)args[0] : (CONST_STRPTR)"lzma.library", 1);
    if (!LzmaBase) {
        say("cannot open lzma.library: is the right build in LIBS:?\n", 0);
        FreeArgs(rd);
        return 20;
    }
    if (!OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)&req, 0)) {
        TimerBase = req.tr_node.io_Device;
        cap = lzma_stream_buffer_bound(CHUNK);
        src = AllocMem(CHUNK, MEMF_PUBLIC);
        back = AllocMem(CHUNK, MEMF_PUBLIC);
        dst = AllocMem(cap, MEMF_PUBLIC);
        f = Open((CONST_STRPTR)"bench.dat", MODE_OLDFILE);
        if (args[1]) before = CacheControl(caches, caches);
        if (!src || !back || !dst) say("not enough memory\n", 0);
        else if (!f) say("cannot open bench.dat: it must be in the current directory\n", 0);
        else if (!data_ok(f)) say("bench.dat is damaged or incomplete: copy it again\n", 0);
        else {
            say("%s", (LONG)LzmaBase->lib_IdString);
            say_cpu();
            say("free memory: %lu KB, largest piece %lu KB; data in %s RAM\n", AvailMem(0) >> 10,
                AvailMem(MEMF_LARGEST) >> 10, (LONG)(TypeOfMem(src) & MEMF_CHIP ? "chip" : "fast"));
            rc = 0;
            for (i = 0; i < PRESETS - (args[2] ? 2 : 0); i++)
                if (run_preset(f, presets[i]) < 0) { rc = 10; break; }
        }
        if (args[1]) CacheControl(before, caches);
        if (f) Close(f);
        if (dst) FreeMem(dst, cap);
        if (back) FreeMem(back, CHUNK);
        if (src) FreeMem(src, CHUNK);
        CloseDevice((struct IORequest *)&req);
    }
    CloseLibrary(LzmaBase);
    FreeArgs(rd);
    return rc;
}
