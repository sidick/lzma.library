/* xpkL2XZ.library: LZMA2 for XPK, through lzma.library.
 *
 * Format: each packed XPK chunk is one complete .xz stream, like those of Chris
 * Young's xpkL2XZ.library for AmigaOS 4, so each should unpack the other's
 * files. That is untested: there was no file from that packer to try.
 * The streams made here have no check of their own: XPK's chunk header has one,
 * and both sizes. Chunks are independent, so they can be unpacked in any order. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <xpk/xpksub.h>
#include <proto/exec.h>
#include <proto/lzma.h>

#include "version.h"

#define NEEDS_LZMALIB 1           /* the lzma.library this needs */

struct ExecBase *SysBase;
struct Library *LzmaBase;

struct SubBase {
    struct Library lib;
    BPTR seglist;
};

static const char libName[] = "xpkL2XZ.library";
static const char libId[] = SUB_IDSTRING;
static const char verTag[] __attribute__((used)) = "$VER: " SUB_IDSTRING;

/* The packing modes. Speeds are KB/s for a 68060 at 50 MHz, estimated with
 * volamos and not measured on a real Amiga. Ratios are for tests/bench.dat.
 * Memory is what the default chunk size takes. */
#define CHUNK_K    128
#define UNPACK_MEM 166320

static const UBYTE presets[] = { 0, 3, 4, 6 };
static const struct XpkMode modes[] = {
    { (struct XpkMode *)&modes[1],  19, 0, 1831123, UNPACK_MEM, 83, 419, 658, CHUNK_K, "fast" },
    { (struct XpkMode *)&modes[2],  59, 0, 2093267, UNPACK_MEM, 74, 445, 674, CHUNK_K, "medium" },
    { (struct XpkMode *)&modes[3],  79, 0, 2617559, UNPACK_MEM, 31, 445, 685, CHUNK_K, "good" },
    { NULL,                        100, 0, 2617559, UNPACK_MEM, 21, 450, 691, CHUNK_K, "best" }
};

static const struct XpkInfo info = {
    1,                               /* info version */
    SUB_VERSION,
    0,                               /* any master */
    1,                               /* modes version */
    (STRPTR)"L2XZ",
    (STRPTR)"LZMA2 XZ",
    (STRPTR)"The smallest files, but slow to unpack",
    0x4C32585AUL,                    /* 'L2XZ' */
    XPKIF_PK_CHUNK | XPKIF_UP_CHUNK | XPKIF_MODES,
    16UL * 1024 * 1024,              /* largest chunk */
    64,                              /* smallest: less is stored as it is */
    CHUNK_K * 1024UL,
    (STRPTR)"Packing", (STRPTR)"Unpacking", (STRPTR)"Packed", (STRPTR)"Unpacked",
    50,                              /* default mode */
    0,
    (struct XpkMode *)modes,
    { 0 }
};

static const struct XpkInfo *PackerInfo(void) { return &info; }

/* xsp_Sub[0]: one more than the entry of presets[] in use; 0 before the first
 * chunk. liblzma's own state lasts for one call only. */
#define SETTING(p) ((p)->xsp_Sub[0])

/* LZMA2 has no smaller dictionary, and none larger than the data is of use. */
static ULONG dictionary(ULONG len) { return len < LZMA_DICT_SIZE_MIN ? LZMA_DICT_SIZE_MIN : len; }

static void PackFree(struct XpkSubParams *p __asm("a0")) { SETTING(p) = 0; }

static LONG PackReset(struct XpkSubParams *p __asm("a0"))
{
    (void)p;                         /* nothing carries over between chunks */
    return XPKERR_OK;
}

static LONG PackChunk(struct XpkSubParams *p __asm("a0"))
{
    ULONG cap;

    if (!SETTING(p)) {
        ULONG n = 0;
        while (n < sizeof modes / sizeof *modes - 1 && p->xsp_Mode > modes[n].xm_Upto) n++;
        SETTING(p) = n + 1;
    }
    /* A result no smaller than the input is no use: XPK stores that chunk. */
    if (p->xsp_InLen < 2 || p->xsp_InLen > info.xi_MaxPkInChunk) return XPKERR_EXPANSION;
    cap = p->xsp_InLen - 1;
    if (cap > p->xsp_OutBufLen) cap = p->xsp_OutBufLen;

    for (;;) {
        lzma_options_lzma o;
        lzma_filter f[2] = { { LZMA_FILTER_LZMA2, &o }, { LZMA_VLI_UNKNOWN, NULL } };
        size_t len = 0;
        lzma_lzma_preset(&o, presets[SETTING(p) - 1]);
        o.dict_size = dictionary(p->xsp_InLen);
        switch (lzma_stream_buffer_encode(f, LZMA_CHECK_NONE, NULL, p->xsp_InBuf, p->xsp_InLen,
                                          p->xsp_OutBuf, &len, cap)) {
        case LZMA_OK:
            p->xsp_OutLen = len;
            return XPKERR_OK;
        case LZMA_BUF_ERROR:
            return XPKERR_EXPANSION;
        case LZMA_MEM_ERROR:
            /* Stepping down: a lower mode needs less, and stays for the rest. */
            if (!(p->xsp_Flags & XSF_STEPDOWN) || SETTING(p) == 1) return XPKERR_NOMEM;
            SETTING(p)--;
            break;
        default:
            return XPKERR_UNKNOWN;
        }
    }
}

/* xsp_OutLen is the unpacked size. The buffer is only sure to be that long.
 *
 * This takes the stream apart itself rather than call lzma_stream_buffer_decode():
 * the OS4 packer's files ask for a dictionary of up to 16 MB, however short the
 * chunk is, and liblzma would allocate that. The index and the footer after the
 * blocks say nothing new. */
static LONG UnpackChunk(struct XpkSubParams *p __asm("a0"))
{
    const UBYTE *in = p->xsp_InBuf;
    size_t inlen = p->xsp_InLen, pos = LZMA_STREAM_HEADER_SIZE, done = 0;
    lzma_stream_flags flags;

    if ((LONG)inlen <= LZMA_STREAM_HEADER_SIZE || (LONG)p->xsp_OutLen < 0) return XPKERR_CORRUPTPKD;
    if (p->xsp_OutLen > p->xsp_OutBufLen) return XPKERR_SMALLBUF;
    if (lzma_stream_header_decode(&flags, in) != LZMA_OK) return XPKERR_CORRUPTPKD;

    while (pos < inlen && in[pos] != 0) {              /* 0: the index */
        lzma_filter f[LZMA_FILTERS_MAX + 1];
        lzma_block b;
        lzma_ret r;
        ULONG i;

        b.version = 1;
        b.check = flags.check;
        b.filters = f;
        b.ignore_check = 0;
        b.header_size = lzma_block_header_size_decode(in[pos]);
        if (b.header_size > inlen - pos) return XPKERR_CORRUPTPKD;
        r = lzma_block_header_decode(&b, NULL, in + pos);
        if (r != LZMA_OK) return r == LZMA_MEM_ERROR ? XPKERR_NOMEM : XPKERR_CORRUPTPKD;
        for (i = 0; f[i].id != LZMA_VLI_UNKNOWN; i++)
            if (f[i].id == LZMA_FILTER_LZMA2) {
                lzma_options_lzma *o = f[i].options;
                if (o->dict_size > dictionary(p->xsp_OutLen)) o->dict_size = dictionary(p->xsp_OutLen);
            }
        pos += b.header_size;
        r = lzma_block_buffer_decode(&b, NULL, in, &pos, inlen, p->xsp_OutBuf, &done, p->xsp_OutLen);
        lzma_filters_free(f, NULL);
        if (r != LZMA_OK) return r == LZMA_MEM_ERROR ? XPKERR_NOMEM : XPKERR_CORRUPTPKD;
    }
    return done == p->xsp_OutLen ? XPKERR_OK : XPKERR_CORRUPTPKD;
}

static void UnpackFree(struct XpkSubParams *p __asm("a0")) { (void)p; }

/* Open, Close and Expunge are called under Forbid(). */

static struct Library *LibOpen(struct SubBase *base __asm("a6"))
{
    base->lib.lib_OpenCnt++;
    base->lib.lib_Flags &= ~LIBF_DELEXP;
    return &base->lib;
}

static void freeBase(struct SubBase *base)
{
    FreeMem((char *)base - base->lib.lib_NegSize,
            base->lib.lib_NegSize + base->lib.lib_PosSize);
}

static BPTR LibExpunge(struct SubBase *base __asm("a6"))
{
    BPTR seg;
    if (base->lib.lib_OpenCnt) {
        base->lib.lib_Flags |= LIBF_DELEXP;
        return 0;
    }
    seg = base->seglist;
    Remove(&base->lib.lib_Node);
    CloseLibrary(LzmaBase);
    freeBase(base);
    return seg;
}

static BPTR LibClose(struct SubBase *base __asm("a6"))
{
    if (--base->lib.lib_OpenCnt == 0 && (base->lib.lib_Flags & LIBF_DELEXP))
        return LibExpunge(base);
    return 0;
}

static ULONG LibReserved(void) { return 0; }

/* As in library/lib_main.c, compiled for the 68000 to check for a 68020.
 * Without lzma.library this one does not open, and XPK says it is missing. */
static struct Library *LibInit(struct SubBase *base __asm("d0"),
                               BPTR seg __asm("a0"),
                               struct ExecBase *sys __asm("a6"))
{
    SysBase = sys;
#ifdef NEEDS_68020
    if (!(sys->AttnFlags & AFF_68020)) {
        freeBase(base);
        return NULL;
    }
#endif
    LzmaBase = OpenLibrary((CONST_STRPTR)"lzma.library", NEEDS_LZMALIB);
    if (!LzmaBase) {
        freeBase(base);
        return NULL;
    }
    base->seglist = seg;
    base->lib.lib_Node.ln_Type = NT_LIBRARY;
    base->lib.lib_Node.ln_Name = (char *)libName;
    base->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    base->lib.lib_Version = SUB_VERSION;
    base->lib.lib_Revision = SUB_REVISION;
    base->lib.lib_IdString = (APTR)libId;
    return &base->lib;
}

static const APTR vectors[] = {
    (APTR)LibOpen, (APTR)LibClose, (APTR)LibExpunge, (APTR)LibReserved,
    (APTR)PackerInfo, (APTR)PackChunk, (APTR)PackFree, (APTR)PackReset,
    (APTR)UnpackChunk, (APTR)UnpackFree,
    (APTR)-1
};

static const APTR initTable[4] = {
    (APTR)sizeof(struct SubBase), (APTR)vectors, NULL, (APTR)LibInit
};

const struct Resident romTag __attribute__((used)) = {
    RTC_MATCHWORD, (struct Resident *)&romTag, (APTR)(&romTag + 1),
    RTF_AUTOINIT, SUB_VERSION, NT_LIBRARY, 0,
    (char *)libName, (char *)libId, (APTR)initTable
};
