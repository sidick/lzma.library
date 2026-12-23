// The headers from C++, with 64-bit numbers both ways.
#include <stdio.h>
#include <proto/exec.h>
#include <proto/lzma.h>

struct Library *LzmaBase;

int main()
{
    LzmaBase = OpenLibrary((CONST_STRPTR)"lzma.library", 1);
    if (!LzmaBase) return 20;
    char *s = NULL;
    bool ok = lzma_vli_size(0x123456789ABCull) == 7 &&
              lzma_crc64((const uint8_t *)"123456789", 9, 0) == 0x995DC9BBDF1939FAull &&
              lzma_str_list_filters(&s, LZMA_VLI_UNKNOWN, 0, NULL) == LZMA_OK && s;
    lzma_freeA(s);
    CloseLibrary(LzmaBase);
    printf("C++: %s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 20;
}
