/* Linked first, so that the library run as a program exits at once. It has a
 * file to itself because the compiler may reorder functions within one. */
int lzmalib_noexec(void);
int lzmalib_noexec(void) { return -1; }
