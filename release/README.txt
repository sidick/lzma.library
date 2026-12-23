lzma.library: liblzma 5.8.5 as a shared library, with an XPK packer

What has been tested

  Everything so far has been tested in emulators, not on a real Amiga. Both
  libraries pass their tests under volamos, as a 68020, 68040 and 68060,
  and on an emulated A1200 with the Kickstart 3.2 ROM (Copperline), with the
  real xpkmaster.library. They are written for Kickstart 2.0 and up, but no
  real Kickstart older than 3.2 has been tried.

Is it for your Amiga?

  It needs a 68020 or better, and does not open on anything older.

  LZMA makes the smallest files, and it is what .xz files use. It is also the
  slowest to unpack: 22 KB a second on an A1200 with fast memory. Use it where
  size matters most. For speed see lz4.library, and for something in between
  zstd.library.

  Packing for XPK takes 1.8 to 2.6 MB of memory. Unpacking takes 0.2 MB there,
  but an .xz file from another computer can need far more: 8 MB for most, and
  up to 64 MB for those packed with "xz -9".

Installing

  Copy Libs/lzma.library to LIBS:
  If you use XPK, copy Libs/compressors/xpkL2XZ.library to LIBS:compressors/

  xpkL2XZ.library needs lzma.library, and XPK's xpkmaster.library, which is
  not in this archive.

Using it from XPK

  The packer is called L2XZ. Higher modes pack smaller and slower; unpacking
  takes the same time for all of them.

    Mode    Preset                  Memory for packing
    0-19    0                       1.8 MB
    20-59   3 (the default is 50)   2.0 MB
    60-79   4                       2.5 MB
    80-100  6                       2.5 MB

  XPK's own buffers come on top. If there is not enough memory for packing,
  XPK reports that, or packs with a lower mode if the program allows that.

  The speeds XPK programs show for these modes are estimates for a 50 MHz
  68060 from an emulator. Take them as a guide to how the modes compare.

Files from AmigaOS 4

  Chris Young's XPK packer for AmigaOS 4 is also called L2XZ, and this one
  uses the same format. Each should unpack the files of the other, but THIS IS
  UNTESTED: no file from that packer was at hand. The tests only have files
  made with the same settings by other means.

  Can you try it? Confirmation is very welcome, that it works or that it does
  not: open an issue at https://github.com/sidick/lzma.library/issues or mail
  the address in lzma_library.readme. Keep the originals of anything that
  matters until you have seen it unpack.

  Files from its higher modes need more memory to unpack there than here, as
  this packer never takes a dictionary larger than the chunk.

Writing programs

  Put Developer/include on the compiler's include path and include
  <proto/lzma.h>. Define struct Library *LzmaBase and open the library with
  OpenLibrary("lzma.library", 1). The functions are liblzma's own, without
  threads; Developer/autodocs/lzma.doc describes them. The headers are tested
  with gcc, in C and C++.

  Many functions take or return 64-bit numbers, in two data registers. The
  autodoc's section "64-bit-numbers" explains this, for C and for assembler.

  liblzma's presets take a lot of memory: 93 MB for the usual one. The
  autodoc's section "memory" shows how to pack with less.

  Docs/benchmarks.md has speeds for several CPUs, all from emulators, and says
  how far to trust them.

Timing your Amiga

  The Bench directory has a benchmark that takes a few minutes. Results from
  real machines are very welcome, PiStorms above all, as there are none yet.
  Bench/BENCH.txt says how to run it and where to send the results.

Licence

  BSD 2-Clause for the library and the packer: LICENSE. liblzma is by Lasse
  Collin and others, under the BSD Zero Clause License: LICENSE-XZ.

  The benchmark's data, Bench/bench.dat, has parts of Zstandard, under a BSD
  3-Clause licence: LICENSE-ZSTD. The libraries have nothing of it.
