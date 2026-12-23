# lzma.library

[XZ Utils](https://tukaani.org/xz/)' liblzma 5.8.5 as a shared library for
AmigaOS, for a 68020 or better. A sister of
[lz4.library](https://github.com/sidick/lz4.library) and
[zstd.library](https://github.com/sidick/zstd.library), with the same layout.

Download it from the
[releases page](https://github.com/sidick/lzma.library/releases). All testing so
far is in emulators, [volamos](https://github.com/sidick/volamos) and Copperline:
**it has not run on a real Amiga**. `release/README.txt` says what was tested.

`lzma.library` has liblzma's functions under their usual names, 108 of them, and one
of its own, `lzma_freeA()`. It reads and writes `.xz` and `.lzma` files, and reads
`.lz` files. Of the three libraries it makes the smallest files and is the slowest
to unpack. It leaves out multithreading and the two questions about the hardware.
The library's version number is its own, starting at 1.0; the liblzma version is in
the ID string. The build makes an autodoc, `build/amiga/gen/lzma.doc`, from
`library/sfd/lzma_lib.sfd` and `autodocs/lzma.txt`.

Packed data is the same, byte for byte, on every CPU, including a modern host.

## XPK

`xpkL2XZ.library` is an XPK packer that uses `lzma.library`, for any program that
supports XPK. It goes in `LIBS:compressors/` and needs `lzma.library`. Its ID is
`L2XZ`. Each packed XPK chunk is one complete `.xz` stream, without a check of its
own, as XPK has one. Chunks are independent of each other.

| Mode | Preset | Space saved | Packing, KB/s | Unpacking, KB/s | Memory to pack |
|---|---:|---:|---:|---:|---:|
| 0-19 | 0 | 65.8% | 83 | 416 | 1.8 MB |
| 20-59 (default 50) | 3 | 67.3% | 74 | 441 | 2.0 MB |
| 60-79 | 4 | 68.5% | 31 | 441 | 2.5 MB |
| 80-100 | 6 | 69.1% | 21 | 447 | 2.5 MB |

The data is that of `docs/benchmarks.md`, in 128 KB chunks. The speeds are estimates
for a 50 MHz 68060, from an emulator with a real card's memory times; Copperline
gives a quarter to two fifths of them. Unpacking takes 0.2 MB.

### Files from AmigaOS 4

The ID and the format are those of Chris Young's L2XZ packer for AmigaOS 4. Each
packer should unpack the other's files, but **this is untested**: no file from the
AmigaOS 4 packer was at hand. The tests have files with its settings, put together
by other means. If you can try it, confirmation would be very welcome, as an
[issue](https://github.com/sidick/lzma.library/issues), whether it works or not.

## Building

The build uses CMake 3.21 or later and Ninja. On the host it builds and tests the portable
core:

    cmake --preset host
    cmake --build --preset host
    ctest --preset host

The preset `asan` does the same with memory checking.

The Amiga libraries need a cross compiler, GCC 16.2. `tools/crosstools` runs a command in
AmigaPorts' `amigadev/crosstools` container, which has it, and needs Docker. The container
is fixed to one build of the compiler. The XPK headers and master library are needed once,
and getting them needs `lha`:

    tools/fetch-xpk.sh
    tools/crosstools cmake --preset amiga
    tools/crosstools cmake --build --preset amiga
    ctest --preset amiga -j 8

The second command fetches
[AmigaPorts' common CMake functions](https://github.com/AmigaPorts/cmake-amiga-common-library)
into `external`. The tests run outside the container. They need the host build above and
[volamos](https://github.com/sidick/volamos) 0.28 or later. With a toolchain of your own,
leave out `tools/crosstools`, put its `bin` in `PATH`, and give the second command
`--toolchain`, with a file from
[AmigaCMakeCrossToolchains](https://github.com/AmigaPorts/AmigaCMakeCrossToolchains).

The libraries end up in `build/amiga/68020`. They run on a 68020, 68030, 68040 and 68060,
and do not open on anything older. The build also makes one for the 68000, in
`build/amiga/68000`, which passes its tests, but there is no release of it.

This makes the release archive, `build/amiga/dist/lzma_library.lha`, and tests it:

    tools/crosstools cmake --build --preset dist
    tools/crosstools cmake -G Ninja -S tests/dist -B build/dist-test
    tools/crosstools cmake --build build/dist-test
    ctest --test-dir build/dist-test -j 8

The tests include the fixed files in `tests/corpus`: good and damaged files, some
from the `xz` command, and what packing must give.

A daily job, `tools/check_lzma.py`, opens an issue when there is a newer XZ Utils.

## Speed

See `docs/benchmarks.md`. Every figure is from an emulator.
**Results from real machines are welcome**, the PiStorm above all: the archive has a
benchmark that is ready to run. `release/BENCH.txt` says how, and how to send the
results.

## Licence

BSD 2-Clause: see `LICENSE`. liblzma is by Lasse Collin and others, under the BSD
Zero Clause License; its source is in `upstream/`, unmodified, with its own `COPYING`.

The benchmark data, `tests/bench.dat`, has parts of Zstandard, by Meta Platforms, Inc.
and affiliates, and of `zstd.library`. Zstandard's BSD licence is in
`tests/bench.dat.LICENSE`.
