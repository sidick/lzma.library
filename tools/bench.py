#!/usr/bin/env python3
"""Time lzma.library on emulated Amigas and print a Markdown table.

usage: tools/bench.py [-j JOBS] [-o DIR] [MACHINE...]

Needs the library and test programs (see "Building" in README.md),
copperline and volamos. The data is tests/bench.dat: two chunks of 128 KB, each
after its length. It is the file zstd.library is timed with: the first is 64 KB of zstd.h and
64 KB of zstd.doc, the second the start of a 68000 zstd.library. Keep it as it is, or
speeds can't be compared. For a real Amiga see release/BENCH.txt."""
import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# name: (label, emulator arguments, builds). The volamos memory times are those
# of real cards, measured by Copperline's timing-test/accelprobe.asm.
C, V = 'copperline', 'volamos'
MACHINES = {
    # Not one with only chip RAM: AROS hangs when an AllocMem() of that size fails.
    'a1200f':   ('A1200, 68EC020 14 MHz, 8 MB fast', C,
                 '--model A1200 --fast 8M', ['68020']),
    '030':      ('A3000, 68030 25 MHz, 16 MB fast', C, '--model A3000 --motherboard 16M', ['68020']),
    '040':      ('A4000, 68040 25 MHz, 16 MB fast', C, '--model A4000 --motherboard 16M', ['68020']),
    '060':      ('A4000, 68060 50 MHz, 16 MB fast', C,
                 '--model A4000 --motherboard 16M --cpu 68060 --cpu-clock 50',
                 ['68020']),
    '040-v':    ('68040 25 MHz, A3640 memory times', V,
                 '--cpu 68040 --clock-mhz 25 --cache --mem-wait a3640', ['68020']),
    '060-v':    ('68060 50 MHz, BFG9060 memory times', V,
                 '--cpu 68060 --clock-mhz 50 --cache --mem-wait 263ns,182ns', ['68020']),
}


def run(out, name, build):
    label, emulator, args, _ = MACHINES[name]
    d = os.path.join(out, f'{name}-{build}')
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    shutil.copy(f'{ROOT}/build/amiga/68000/bench', d)
    shutil.copy(f'{ROOT}/build/amiga/{build}/lzma.library', d)
    shutil.copy(f'{ROOT}/tests/bench.dat', d)
    if emulator == C:
        # AROS leaves the data cache of a 68030 and up off; SetPatch would turn it on.
        cmd = [C, '--factory', *args.split(), '--run', f'{d}/bench',
               '--run-args', '>out.txt lzma.library caches',
               '--exit-on-return', '--noaudio']
        with open(f'{d}/log.txt', 'w') as log:
            code = subprocess.run(cmd, stdout=log, stderr=log, cwd=d).returncode
    else:
        cmd = [V, *args.split(), '--libs-dir', '.', '-V', 'WORK:.', '--cwd', 'WORK:', 'bench']
        with open(f'{d}/log.txt', 'w') as log, open(f'{d}/out.txt', 'w') as f:
            code = subprocess.run(cmd, stdout=f, stderr=log, cwd=d).returncode
    text = open(f'{d}/out.txt', encoding='latin-1').read()
    if code or 'WRONG' in text:
        raise RuntimeError(f'{name}-{build}: exit {code}: {text}')
    if name[0] == '0' and 'data cache on' not in text:
        raise RuntimeError(f'{name}-{build}: the data cache is off')
    rows = re.findall(r'^preset (\d+): saves ([\d.]+)%, packs ([\d.]+) KB/s, unpacks ([\d.]+)', text, re.M)
    result = {level: [float(x) for x in rest] for level, *rest in rows}
    print(f'{name}-{build} done', flush=True)
    return result


def main():
    p = argparse.ArgumentParser()
    p.add_argument('-j', type=int, default=4)
    p.add_argument('-o', default=f'{ROOT}/build/bench')
    p.add_argument('machines', nargs='*', default=list(MACHINES))
    a = p.parse_args()
    out = os.path.abspath(a.o)
    os.makedirs(out, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(a.j) as pool:
        jobs = {(m, b): pool.submit(run, out, m, b) for m in a.machines for b in MACHINES[m][3]}
    sets = ['0', '3', '4', '6']
    lines = ['Speeds in KB/s: packing at each preset, then unpacking (preset 3).', '',
             '| Machine | Build | ' + ' | '.join(sets) + ' | Unpack |',
             '|---|---|' + '---:|' * (len(sets) + 1)]
    for (m, b), job in jobs.items():
        r = job.result()
        cells = ['-' if s not in r else f'{r[s][1]:.0f}' if r[s][1] >= 10 else f'{r[s][1]:.1f}' for s in sets]
        lines.append(f'| {MACHINES[m][0]} ({MACHINES[m][1]}) | {b} | ' + ' | '.join(cells) +
                     (f' | {r["3"][2]:.0f} |' if '3' in r else ' | - |'))
    ratio = max((j.result() for j in jobs.values()), key=len)
    lines.append('| Space saved | | ' + ' | '.join(f'{ratio[s][0]:.1f}%' if s in ratio else '-' for s in sets) + ' | |')
    print('\n'.join(lines))
    with open(f'{out}/results.md', 'w') as f:
        f.write('\n'.join(lines) + '\n')


main()
