"""Build two offline QA probes or compare their completed-update enemy records."""
import argparse
import json
import os
import shlex
import struct
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STAGES = ('STG_B', 'STG_O', 'STG_C', 'STG_A', 'STG_S', 'STG_L')
ROW = struct.Struct('<32sI32s')


def commands(args, cwd):
    output = subprocess.check_output(args, cwd=cwd, text=True)
    return [shlex.split(line) for line in output.replace('\\\n', ' ').splitlines()]


def probe(source, marker, observation, work):
    text = source.read_text()
    if text.count(marker) != 1:
        raise ValueError(f'Unexpected observation point in {source.name}.')
    target = work / source.name
    target.write_text('#include "behavior_trace.h"\n' + text.replace(marker, observation + marker))
    return target


def build(native, core, out):
    """Use the same compilation flags, generated code and link inputs as the two existing builds."""
    if out in (native, core):
        raise ValueError('Use a separate output directory for the diagnostic builds.')
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as temp:
        work = Path(temp)
        includes = ['-I', str(Path(__file__).parent.resolve()), '-I', str(core),
                    '-I', str(core / 'libretro-common/include')]
        native_cmds = commands(['ninja', '-t', 'commands', 'TerraDiver'], native)
        cc = next(c for c in native_cmds if '-c' in c and Path(c[c.index('-c') + 1]).name == 'p_soq_003.cpp')
        src = (native / cc[cc.index('-c') + 1]).resolve()
        patched = probe(src, 'st32(c.r[5], c.r[3]);  // 06013E82',
                        'terra_capture_enemy_update(c.r[3], g_wram_h, 0); ', work)
        obj = work / 'native.o'
        cc[cc.index('-c') + 1] = str(patched)
        cc[cc.index('-o') + 1] = str(obj)
        cc[cc.index('-MF') + 1] = str(work / 'native.d')
        subprocess.run(cc + includes + ['-I', str(src.parent)], cwd=native, check=True)

        link = next(c for c in native_cmds if '-o' in c and c[c.index('-o') + 1] == 'TerraDiver')
        # CMake wraps the link with shell commands. Execute only the linker.
        chunks = [[]]
        for word in link:
            if word == '&&':
                chunks.append([])
            else:
                chunks[-1].append(word)
        link = next(c for c in chunks if '-o' in c)
        lib = next(i for i, arg in enumerate(link) if Path(arg).name == 'librecomp.a')
        link[lib:lib] = [str(obj), str(core / 'mednafen/hash/sha256.o')]
        link[link.index('-o') + 1] = str(work / 'TerraDiver')
        subprocess.run(link, cwd=native, check=True)

        source_name, object_name = 'mednafen/ss/ss.c', 'mednafen/ss/ss.o'
        src = core / source_name
        patched = probe(src, 'WorkRAMH[idx_ + 0] = *DB >> 16;',
                        'if ((A & 0xffffc) == 0xc552c) '
                        'terra_capture_enemy_update(*DB, (const uint8_t*)WorkRAMH, 1);\n   ', work)
        cc = next(c for c in commands(['make', '-nB', object_name], core) if source_name in c and '-c' in c)
        cc[cc.index(source_name)] = str(patched)
        obj = work / 'reference.o'
        cc[cc.index('-o' + object_name)] = '-o' + str(obj)
        subprocess.run(cc + includes + ['-I', str(src.parent)], cwd=core, check=True)
        link = next(c for c in commands(['make', '-n', '-W', object_name], core) if object_name in c and '-o' in c)
        link[link.index(object_name)] = str(obj)
        index = link.index('-o') + 1
        core_name = Path(link[index]).name
        link[index] = str(work / core_name)
        subprocess.run(link, cwd=core, check=True)
        os.replace(work / 'TerraDiver', out / 'TerraDiver')
        os.replace(work / core_name, out / core_name)


def load(path, overlays):
    stages = {s: {} for s in STAGES}
    with path.open('rb') as rows:
        while record := rows.read(ROW.size):
            if len(record) != ROW.size:
                raise ValueError(f'Truncated record in {path}.')
            tag, tick, digest = ROW.unpack(record)
            stage = overlays.get(tag)
            if stage is None:
                continue
            if tick in stages[stage]:
                raise ValueError(f'{path}: repeated {stage} update {tick}.')
            stages[stage][tick] = digest
    return stages


def compare(native, reference):
    overlays = {(ROOT / 'private/modules' / (s + '.BIN')).read_bytes()[:32]: s for s in STAGES}
    game, disc = load(native, overlays), load(reference, overlays)
    report = {}
    for stage in STAGES:
        a, b = game[stage], disc[stage]
        if not b or set(b) != set(range(1, max(b) + 1)):
            raise ValueError(f'Incomplete original {stage} trace.')
        shared = a.keys() & b.keys()
        different = [tick for tick in shared if a[tick] != b[tick]]
        report[stage] = dict(compared=len(shared), missing=len(b.keys() - a.keys()),
                             extra=len(a.keys() - b.keys()), different=len(different),
                             first_difference=min(different, default=None))
    return report


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    modes = cli.add_subparsers(dest='mode', required=True)
    builder = modes.add_parser('build', help='use an existing Ninja game build and built Beetle Saturn checkout')
    for arg in ('native_build', 'reference_checkout', 'out'):
        builder.add_argument(arg, type=Path)
    check = modes.add_parser('compare')
    for arg in ('native_trace', 'reference_trace'):
        check.add_argument(arg, type=Path)
    args = cli.parse_args()
    if args.mode == 'build':
        build(args.native_build.resolve(), args.reference_checkout.resolve(), args.out.resolve())
    else:
        result = compare(args.native_trace, args.reference_trace)
        print(json.dumps(result, indent=2))
        raise SystemExit(int(any(r['missing'] or r['extra'] or r['different'] for r in result.values())))
