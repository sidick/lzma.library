#!/usr/bin/env python3
"""Make the files in tests/corpus. They are committed and must
not change without a reason: this records where they came from.

usage: tools/make_corpus.py [--packed]

--packed makes only corpus/packed.txt again, for a new liblzma that packs to other
bytes. The other files stay: they check that it still reads the old data.

Needs the xz command (5.8.5 was used), volamos, and the 68000 build with its
tests (tools/amiga-make CPU=68000 all; third_party/xpk)."""
import lzma
import os
import shutil
import struct
import subprocess
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TESTS = f'{ROOT}/tests'
AMIGA = f'{ROOT}/build/amiga-68000'
WORDS = ('amiga copper blitter exec library chip ram guru workbench intuition the a of and to is '
         'screen window gadget signal task message port device interrupt disk sector track boot '
         'kickstart paula denise agnus sprite bitplane palette audio sample').split()

lines = []


def put(name, data):
    with open(f'{TESTS}/{name}', 'wb') as f:
        f.write(data)


def get(name):
    with open(f'{TESTS}/{name}', 'rb') as f:
        return f.read()


class Random:
    """A fixed generator: Python's own may change."""
    def __init__(self, seed):
        self.x = seed

    def __call__(self, n):
        self.x = (self.x * 1103515245 + 12345) & 0x7FFFFFFF
        return (self.x >> 8) % n


def text(n, r):
    out = ''
    while len(out) < n:
        # The square makes some words much more common than others.
        out += WORDS[r(len(WORDS)) * r(len(WORDS)) // len(WORDS)]
        out += '.\n' if r(12) == 0 else ', ' if r(9) == 0 else ' '
    return out[:n].encode()


def noise(n, r):
    return bytes(r(256) for _ in range(n))


def records(n, r):
    """Like a table of structures: big-endian longs, with small steps."""
    out, address, count = b'', 0x07E00000, 0
    while len(out) < n:
        address += 4 * r(64)
        count += 1
        out += struct.pack('>IHHI', address, count & 0xFFFF, r(5), 0)
    return out[:n]


def flip(data, at, bits=0x40):
    data = bytearray(data)
    data[at] ^= bits
    return bytes(data)


def xz(name, *args):
    return subprocess.run(['xz', '-c', '-T1', *args, f'{TESTS}/{name}'], check=True,
                          stdin=subprocess.DEVNULL, stdout=subprocess.PIPE).stdout


def amiga(*args):
    done = subprocess.run(['volamos', '--cpu', '68000', '--libs-dir', '.', '-V', 'WORK:.',
                           '-V', f'TESTS:{TESTS}', '--cwd', 'WORK:', 'test_corpus', 'TESTS:', *args],
                          cwd=AMIGA, stdout=subprocess.PIPE)
    if done.returncode:
        raise SystemExit(f'test_corpus {args}: {done.returncode}: {done.stdout}')
    return done.stdout


def packed():
    # A library left from before the update would give the old results.
    subprocess.run([f'{ROOT}/tools/amiga-make', 'CPU=68000', 'all'], check=True)
    shutil.copy(f'{ROOT}/third_party/xpk/xpkmaster.library', AMIGA)
    put('corpus/packed.txt', b'# What the 68000 build packs: file, setting, size, CRC-32.\n' + amiga('golden'))


def plains():
    r = Random(1)
    mixed = (text(30000, r) + noise(9000, r) + bytes(20000) + records(20000, r) +
             text(30000, r))                      # over 64 KB, so matches reach their limit
    for name, data in [('empty', b''), ('one', b'A'), ('short', b'amiga amiga amiga amiga!'),
                       ('zeros', bytes(70000)), ('noise', noise(3000, r)), ('text', text(40000, r)),
                       ('mixed', mixed)]:
        put(f'corpus/{name}.bin', data)
        lines.append(f'plain corpus/{name}.bin {len(data)} {zlib.crc32(data):08x}')


def bad(kind, name, data, room, error, ext='xz'):
    put(f'corpus/bad-{name}.{ext}', data)
    lines.append(f'{kind} corpus/bad-{name}.{ext} {room} {error}')


def file(name, data, plain):
    put(f'corpus/{name}', data)
    lines.append(f'file corpus/{name} corpus/{plain}.bin')
    return data


def lzip(data):
    """An .lz file, put together from the format description around raw LZMA."""
    body = lzma.compress(data, format=lzma.FORMAT_ALONE, filters=[
        {'id': lzma.FILTER_LZMA1, 'dict_size': 65536, 'lc': 3, 'lp': 0, 'pb': 2}])
    out = b'LZIP\x01' + bytes([16]) + body[13:]
    return out + struct.pack('<IQQ', zlib.crc32(data), len(data), len(out) + 20)


def files():
    for plain in ('empty', 'one', 'short', 'zeros', 'noise'):
        file(f'{plain}.xz', xz(f'corpus/{plain}.bin', '--lzma2=preset=6,dict=1MiB'), plain)
    for plain in ('text', 'mixed'):
        for preset in ('0', '3', '6', '9e'):
            file(f'{plain}-{preset}.xz', xz(f'corpus/{plain}.bin', f'--lzma2=preset={preset},dict=1MiB'), plain)
    for check in ('none', 'crc32', 'sha256'):
        file(f'text-{check}.xz', xz('corpus/text.bin', '-0', f'--check={check}'), 'text')
    file('mixed-options.xz', xz('corpus/mixed.bin', '--lzma2=preset=6,dict=64KiB,lc=0,lp=2,pb=0,mf=bt2,nice=273'), 'mixed')
    file('mixed-delta.xz', xz('corpus/mixed.bin', '--delta=dist=12', '--lzma2=preset=3,dict=64KiB'), 'mixed')
    for branch in ('x86', 'powerpc', 'ia64', 'arm', 'armthumb', 'arm64', 'sparc', 'riscv'):
        file(f'mixed-{branch}.xz', xz('corpus/mixed.bin', f'--{branch}', '--lzma2=preset=1,dict=64KiB'), 'mixed')
    file('mixed-blocks.xz', xz('corpus/mixed.bin', '-0', '--block-size=30000'), 'mixed')
    text = get('corpus/text.bin')
    put('corpus/half1.tmp', text[:15000])
    put('corpus/half2.tmp', text[15000:])
    file('text-streams.xz', xz('corpus/half1.tmp', '-1') + bytes(8) + xz('corpus/half2.tmp', '-0'), 'text')
    file('text.lzma', xz('corpus/text.bin', '--format=lzma', '--lzma1=preset=6,dict=64KiB'), 'text')
    # With the size in the header and no end marker, as the old LZMA SDK wrote it.
    sized = xz('corpus/short.bin', '--format=lzma', '--lzma1=preset=0,dict=64KiB')
    file('empty.lzma', xz('corpus/empty.bin', '--format=lzma', '--lzma1=preset=0,dict=64KiB'), 'empty')
    file('short-size.lzma', sized[:5] + struct.pack('<Q', 24) + sized[13:], 'short')
    file('text.lz', lzip(text), 'text')

    MEM, FORMAT, OPTIONS, DATA, BUF = 6, 7, 8, 9, 10
    f = xz('corpus/text.bin', '--lzma2=preset=6,dict=64KiB', '--check=crc64')
    room, size = 80000, len(text)
    block = 12 + (f[12] + 1) * 4                       # where the packed data starts
    index = len(f) - 12 - (struct.unpack('<I', f[-8:-4])[0] + 1) * 4
    bad('badfile', 'magic', flip(f, 0), room, FORMAT)
    bad('badfile', 'header-check', flip(f, 8), room, DATA)
    bad('badfile', 'check-type', f[:7] + b'\x14' + struct.pack('<I', zlib.crc32(b'\0\x14')) + f[12:], room, OPTIONS)
    bad('badfile', 'block-header', flip(f, 14), room, DATA)
    bad('badfile', 'block-data', flip(f, len(f) // 2), room, DATA)
    bad('badfile', 'content-check', flip(f, index - 1), room, DATA)
    bad('badfile', 'index', flip(f, index + 2), room, DATA)
    bad('badfile', 'footer', flip(f, len(f) - 1), room, DATA)
    bad('badfile', 'cut-header', f[:6], room, BUF)
    bad('badfile', 'cut-block', f[:len(f) // 2], room, BUF)
    bad('badfile', 'cut-end', f[:-3], room, BUF)
    bad('badfile', 'more-after-end', f + b'hello amiga!', room, DATA)
    bad('badfile', 'output-full', f, size - 1, BUF)
    head = bytearray(f[12:block])                      # a filter nobody knows
    head[2] = 0x7E
    head[-4:] = struct.pack('<I', zlib.crc32(bytes(head[:-4])))
    bad('badfile', 'filter', f[:12] + bytes(head) + f[block:], room, OPTIONS)
    head = bytearray(f[12:block])                      # a dictionary of 1.5 GB
    head[4] = 37
    head[-4:] = struct.pack('<I', zlib.crc32(bytes(head[:-4])))
    bad('badfile', 'dictionary-huge', f[:12] + bytes(head) + f[block:], room, MEM)
    z = get('corpus/text.lzma')
    bad('badfile', 'properties', b'\xff' + z[1:], room, FORMAT, 'lzma')
    z = get('corpus/text.lz')
    bad('badfile', 'crc', flip(z, len(z) - 20), room, DATA, 'lz')
    bad('badfile', 'version', z[:4] + b'\x07' + z[5:], room, OPTIONS, 'lz')


def xor16(data):
    data += bytes(len(data) & 1)
    x = 0
    for i in range(0, len(data), 2):
        x ^= data[i] << 8 | data[i + 1]
    return x


def xpkf(plain, chunks):
    """An XPK file by hand: chunks are (packed data, unpacked size)."""
    def close(b, at):                                  # a byte that makes the XOR 0
        for x in bytes(b):
            b[at] ^= x
        return b
    body = b''
    for data, size in chunks:
        padded = data + bytes(-len(data) % 4)
        body += close(bytearray(struct.pack('>BBHII', 1, 0, xor16(padded), len(data), size)), 1) + padded
    body += close(bytearray(struct.pack('>BBHII', 15, 0, 0, 0, 0)), 1)
    head = struct.pack('>4sI4sI16sBBBB', b'XPKF', len(body) + 28, b'L2XZ', len(plain),
                       plain[:16].ljust(16, b'\0'), 1, 0, 1, 2)
    return bytes(close(bytearray(head), 33)) + body


def xpk():
    def pack(name, plain, mode, chunk):
        amiga('xpk', str(mode), str(chunk), f'corpus/{plain}.bin', f'corpus/{name}.xpk')
        lines.append(f'xpk corpus/{name}.xpk corpus/{plain}.bin')
        return get(f'corpus/{name}.xpk')
    pack('mixed', 'mixed', 50, 0)
    pack('mixed-chunks', 'mixed', 100, 4096)      # the noise makes stored chunks
    pack('noise', 'noise', 50, 0)
    pack('text', 'text', 10, 0)

    # As the OS4 packer does it: lzma_easy_encoder() with its preset, up to 7, and
    # that preset's dictionary, or a filter before preset 5. Always a CRC-64. These
    # are not from an OS4 machine.
    mixed = get('corpus/mixed.bin')
    for name, args in [('os4-mode0', ['-0']), ('os4-mode70', ['-7']), ('os4-extreme', ['-7e']),
                       ('os4-delta4', ['--delta=dist=4', '--lzma2=preset=5']),
                       ('os4-powerpc', ['--powerpc', '--lzma2=preset=5'])]:
        chunks = []
        for at in range(0, len(mixed), 65536):
            put('corpus/chunk.tmp', mixed[at:at + 65536])
            chunks.append((xz('corpus/chunk.tmp', '--check=crc64', *args), len(mixed[at:at + 65536])))
        put(f'corpus/{name}.xpk', xpkf(mixed, chunks))
        lines.append(f'xpk corpus/{name}.xpk corpus/mixed.bin')

    CHECKSUM, CORRUPT = 5, 14
    text, room = get('corpus/text.bin'), 40000
    f = xz('corpus/text.bin', '-0')
    good = xpkf(text, [(f, len(text))])
    data = 48                                          # 36 for the file, 12 for the chunk
    bad('badxpk', 'file-header', flip(good, 12), room, CHECKSUM, 'xpk')
    bad('badxpk', 'chunk-header', flip(good, 41), room, CHECKSUM, 'xpk')
    bad('badxpk', 'data', flip(good, data + len(f) // 2), room, CHECKSUM, 'xpk')
    for name, broken in [('xz-magic', b'AMIG' + f[4:]), ('xz-block-header', flip(f, 14)),
                         ('xz-data', flip(f, len(f) // 2)), ('xz-cut', f[:len(f) // 2]),
                         ('xz-header-only', f[:12]), ('xz-long-header', f[:12] + b'\xff' + f[13:40])]:
        bad('badxpk', name, xpkf(text, [(broken, len(text))]), room, CORRUPT, 'xpk')
    bad('badxpk', 'xz-short', xpkf(text, [(xz('corpus/half1.tmp', '-0'), len(text))]), room, CORRUPT, 'xpk')


def main():
    shutil.copy(f'{ROOT}/third_party/xpk/xpkmaster.library', AMIGA)
    for name in os.listdir(f'{TESTS}/corpus'):
        if name.endswith(('.bin', '.xz', '.lzma', '.lz', '.xpk', '.tmp')):
            os.remove(f'{TESTS}/corpus/{name}')
    plains()
    files()
    xpk()
    for name in os.listdir(f'{TESTS}/corpus'):
        if name.endswith('.tmp'):
            os.remove(f'{TESTS}/corpus/{name}')
    put('corpus/packed.txt', b'')
    put('corpus/manifest.txt', ('# Made by tools/make_corpus.py. README.md describes the lines.\n' +
                                '\n'.join(lines) + '\n<corpus/packed.txt\n').encode())
    packed()


if sys.argv[1:] == ['--packed']:
    packed()
elif sys.argv[1:]:
    raise SystemExit('usage: tools/make_corpus.py [--packed]')
else:
    main()
