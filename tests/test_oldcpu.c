/* Run on a 68000 next to the 68020 build: the library may not open. */
#include <stdio.h>
#include <proto/exec.h>

int main(void)
{
    struct Library *lib = OpenLibrary((CONST_STRPTR)"lzma.library", 0);
    printf("wrong CPU: %s\n", lib ? "FAIL: lzma.library opened" : "ok");
    if (lib) CloseLibrary(lib);
    return lib ? 10 : 0;
}
