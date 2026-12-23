# Test corpus

Fixed files for `test_corpus`, which runs them through the codec on the host and,
with `lzma.library` and XPK, on the Amiga. A later backend must give the same
results. `tools/make_corpus.py` made them and records how; don't regenerate them
without a reason.

Lines in `manifest.txt` (paths are relative to `tests/`):

| Line | Meaning |
|---|---|
| `plain FILE SIZE CRC32` | Unpacked data |
| `file FILE PLAIN` | An .xz, .lzma or .lz file that decodes to PLAIN |
| `xpk FILE PLAIN` | An XPK file that unpacks to PLAIN |
| `badfile FILE ROOM ERROR` | Must give this `lzma_ret`, with ROOM bytes for the output |
| `badxpk FILE ROOM ERROR` | Must give XPK error -ERROR |
| `pack PLAIN SETTING SIZE CRC32` | What packing PLAIN must produce, to the byte |
| `<FILE` | Read more lines from FILE |

The `pack` lines, in `packed.txt`, are from the 68000 build. liblzma packs to the
same bytes on every CPU, so they hold for the 68020 build and for the host too. A
new liblzma can change them. The host skips only the XPK lines.

The good .xz and .lzma files are from the `xz` 5.8.5 command. The .lz file is put
together from the format description, and so are the `os4-*.xpk` files: they have
the settings of the L2XZ packer for AmigaOS 4, but **are not from that packer**.
The plain data is all generated.
