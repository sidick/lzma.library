# Benchmarks

`lzma.library` 1.0 (liblzma 5.8.5) on emulated Amigas, December 2026.

Speeds are in KB/s of unpacked data. The data is `tests/bench.dat`: two chunks of
128 KB, one of text and C source and one of 68k program code. The columns are the
liblzma presets of the four XPK modes, all with a dictionary of 128 KB. "Unpack" is
for data packed at preset 3; the others are within 8% of it.

## Real machines

**None yet. Yours could be the first**, and a PiStorm would be especially useful:
no emulator can tell how fast that is. The release archive has the benchmark
ready to run, in `Bench`. `BENCH.txt` there (`release/BENCH.txt` in the source)
says how, and how to send the results. It takes a few minutes.

## Copperline

| Machine | 0 | 3 | 4 | 6 | Unpack |
|---|---:|---:|---:|---:|---:|
| A1200, 68EC020 14 MHz, 8 MB fast | 4.7 | 4.6 | 1.8 | 1.2 | 22 |
| A3000, 68030 25 MHz, 16 MB fast | 8.7 | 8.5 | 3.3 | 2.2 | 37 |
| A4000, 68040 25 MHz, 16 MB fast | 17 | 16 | 6.7 | 4.6 | 90 |
| A4000, 68060 50 MHz, 16 MB fast | 21 | 22 | 9.2 | 6.5 | 177 |
| Space saved | 65.8% | 67.3% | 68.5% | 69.1% | |

These run Copperline's AROS ROM. The A1200 with the Kickstart 3.2 ROM is within 2% of
it at presets 0 and 3.

## volamos, with the memory times of real cards

| Machine | 0 | 3 | 4 | 6 | Unpack |
|---|---:|---:|---:|---:|---:|
| 68040 25 MHz, A3640 | 21 | 18 | 6.9 | 5.0 | 89 |
| 68060 50 MHz, BFG9060 | 83 | 74 | 31 | 21 | 441 |

## Against Zstandard

On the same data and the 68040 with an A3640 above:

| | Space saved | Packing, KB/s | Unpacking, KB/s |
|---|---:|---:|---:|
| `zstd.library`, level 3 | 61.6% | 70 | 434 |
| `lzma.library`, preset 0 | 65.8% | 21 | 84 |
| `lzma.library`, preset 6 | 69.1% | 5.0 | 89 |

zstd's level 19 comes to 66.4%, but packs at 2.9 KB/s. So LZMA is the better choice
for the smallest size, and zstd wherever unpacking speed counts.

## Memory

Packing needs 1.8 MB at preset 0, 2.0 MB at preset 3 and 2.5 MB at presets 4 and 6,
besides the library (0.15 MB) and the data. Unpacking needs 0.2 MB. This is with the
128 KB dictionary: liblzma's own presets have larger ones, and need 3 to 673 MB.

## How far to trust them

- **68020:** Copperline's timing is checked against test vectors and a real A1200,
  so this should be the closest.
- **68030:** Copperline uses the 68020's tables and is close to a real 25 MHz
  board in its own tests.
- **68040:** the two emulators are within a factor of 1.3 of each other.
- **68060:** volamos is 2.5 to 3.9 times faster than Copperline. They model caches and
  memory differently, which may be why. Only a real 68060 can settle it.

The CPU's caches are on in every run, as they are after `SetPatch`.

## Running them in the emulators

    tools/crosstools cmake --preset amiga
    tools/crosstools cmake --build --preset amiga
    tools/bench.py
