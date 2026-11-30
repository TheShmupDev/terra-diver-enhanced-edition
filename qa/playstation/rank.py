"""Compare the compiled SLPS-01172 rank routines with MIPS execution of the original disc bytes."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'vendor/saturn-recomp/src'))
from saturnrecomp.disc import ISO9660
from tools.oubu import PlayStationTrack

STAGE, DIFFICULTY, COLUMN = 0x8004e180, 0x8004e2c8, 0x8004e1a4
SCENE, TIMER, ACCUMULATED = 0x8004e178, 0x8004e19c, 0x8004e1e0
BASE, POWER, FINAL = 0x8004e268, 0x8004e0e0, 0x8004e26c
LEVELS, ACTIVE = 0x8004e018, 0x8004e038
USE_ADJUST, ADJUST = 0x8004e060, 0x8011d0c4
USE_FLAGS, FLAGS = 0x8004df98, 0x8004e238
RESET, SET_POWER, SET_BASE = 0x800d6e64, 0x800d6dcc, 0x800d6e84
INCREASE, DECREASE, COMBINE, TICK = 0x800d7024, 0x800d715c, 0x800d7194, 0x800d9f2c
ENTITY_HALF_8, ENTITY_HALF_16, ENTITY_BYTE_8 = 0x800f240c, 0x800f2438, 0x800f2464


def qa_executable(binary, work):
    # The runtime also writes controller settings and mod state beside the
    # executable. Give every replay its own clean copy of the QA runtime.
    binary = binary.resolve(strict=True)
    folder = work / 'runtime'
    folder.mkdir()
    shutil.copy2(binary, folder)
    for name in ('bios', 'assets', 'mods/bundled'):
        shutil.copytree(binary.parent / name, folder / name)
    for pattern in ('*.execution.json', '*.dll', '*.dylib', '*.so*'):
        for library in binary.parent.glob(pattern):
            if library.is_file():
                shutil.copy2(library, folder)
    return folder / binary.name


class Original:
    """Record identical inputs for the native dispatcher and expected values from the disc."""
    def __init__(self, cue, output):
        from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN
        from unicorn import mips_const

        track = PlayStationTrack(cue)
        iso = ISO9660(track)
        file = iso.find('BIN/AC.BIN')
        code = track.read(file.lba, file.size)
        if hashlib.sha1(code).hexdigest() != '573d8d99b9cc0f207eee47c94ae446c13767cf90':
            raise ValueError('Expected the gameplay overlay from SLPS-01172.')
        file = iso.find('BIN/AC7.BIN')
        stage = track.read(file.lba, file.size)
        if hashlib.sha1(stage).hexdigest() != '654a5574eb7ae50fe83c794a4e3d230f35675677':
            raise ValueError('Expected the AC7 overlay from SLPS-01172.')
        # AC7 reads its rank-indexed halfword and byte tables at guest
        # 0x80155154 and 0x80155174, relative to load address 0x80155060.
        self.entity_tables = stage[0xf4:0x11c]
        self.cpu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
        self.cpu.mem_map(0, 0x200000)
        self.cpu.mem_write(0xc66c0, code)
        self.reg = mips_const
        self.out = output
        self.cases = self.checks = 0

    def case(self):
        self.cases += 1
        print('T 0 0', file=self.out)

    def write(self, addr, value, size=4):
        value &= (1 << (8 * size)) - 1
        self.cpu.mem_write(addr & 0x1fffff, value.to_bytes(size, 'little'))
        print('B' if size == 1 else 'W', f'{addr:x} {value:x}', file=self.out)

    def call(self, pc, *results, args=()):
        for i, value in enumerate(args):
            self.cpu.reg_write(self.reg.UC_MIPS_REG_A0 + i, value)
            print(f'A {i:x} {value:x}', file=self.out)
        self.cpu.reg_write(self.reg.UC_MIPS_REG_RA, 0x801fd000)
        self.cpu.reg_write(self.reg.UC_MIPS_REG_SP, 0x801fe000)
        self.cpu.emu_start(pc, 0x801fd000, count=500)
        if self.cpu.reg_read(self.reg.UC_MIPS_REG_PC) != 0x801fd000:
            raise RuntimeError(f'Original routine {pc:08x} did not return.')
        print(f'C {pc:x} 0', file=self.out)
        for addr in results:
            value = int.from_bytes(self.cpu.mem_read(addr & 0x1fffff, 4), 'little')
            print(f'R {addr:x} {value:x}', file=self.out)
            self.checks += 1


def make_cases(original):
    o = original
    # The lookup stride is seven. Exercise each cell and both adjacent-column
    # table values with nonzero contributions, including a saturating total.
    o.write(SCENE, 6)
    o.write(USE_ADJUST, 0)
    o.write(USE_FLAGS, 0)
    for stage in range(7):
        for difficulty in range(8):
            for column in (0, 1):
                o.case()
                for addr, value in ((STAGE, stage), (DIFFICULTY, difficulty), (COLUMN, column),
                                    (ACCUMULATED, 3), (POWER, 8)):
                    o.write(addr, value)
                o.call(SET_BASE, BASE, FINAL)
    o.write(USE_ADJUST, 1)
    o.write(USE_FLAGS, 1)
    for stage in range(7):
        for delta, flags in ((-128, 0), (-1, 3), (0, 12), (1, 48), (127, 0x300), (127, 0x33f)):
            o.case()
            o.write(STAGE, stage)
            o.write(DIFFICULTY, 0 if delta < 0 else 3)
            o.write(COLUMN, 0 if delta < 127 else 1)
            o.write(ADJUST + stage, delta, 1)
            o.write(FLAGS, flags)
            o.call(SET_BASE, BASE, FINAL)
    for active in (0, 1, 256, 257):
        for first, second in ((0, 0), (1, 2), (2, 5), (5, 4), (6, 9)):
            o.case()
            o.write(ACTIVE, active)
            o.write(LEVELS, first | (second << 8))
            o.call(SET_POWER, POWER)
            o.call(COMBINE, FINAL)
    for stage in range(7):
        for threshold, current, accumulated in ((0, 0, 3), (10, 9, 6), (10, 10, 124),
                                               (10, 11, 127), (10, 11, 0)):
            o.case()
            o.write(STAGE, stage)
            o.write(0x8011ccc0, threshold)
            o.write(0x8011cf6c, current)
            o.write(ACCUMULATED, accumulated)
            o.call(INCREASE, ACCUMULATED)
            o.call(DECREASE, ACCUMULATED)
    for timer in (0, 1022, 1023, 1024, 1025):
        o.case()
        o.write(ACCUMULATED, 2)
        o.write(TIMER, timer)
        o.call(TICK, TIMER, ACCUMULATED)
    for scene in (6, 14):
        for total in (0, 16, 254, 255, 256, 400):
            o.case()
            o.write(SCENE, scene)
            o.write(BASE, total)
            o.write(POWER, 0)
            o.write(ACCUMULATED, 0)
            o.call(COMBINE, FINAL)
    o.case()
    o.write(TIMER, 123)
    o.write(ACCUMULATED, 45)
    o.write(POWER, 24)
    o.call(RESET, TIMER, ACCUMULATED, POWER)
    # Exercise the shared routines that apply rank to entity parameters at
    # every rank value, including both sides of every 16- and 32-point band.
    entity, tables = 0x801ea000, 0x801eb000
    for offset in range(0, len(o.entity_tables), 4):
        o.write(tables + offset, int.from_bytes(o.entity_tables[offset:offset + 4], 'little'))
    o.write(entity + 0xd0, 0xaabbccdd)
    o.write(entity + 0xd4, 0x11223344)
    for rank in range(256):
        o.case()
        o.write(FINAL, rank)
        o.call(ENTITY_HALF_8, entity + 0xd0, entity + 0xd4, args=(entity, tables))
        o.call(ENTITY_HALF_16, entity + 0xd0, entity + 0xd4, args=(entity, tables))
        o.call(ENTITY_BYTE_8, entity + 0xd4, args=(entity, tables + 32))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path, help='QA binary configured with rank.cmake')
    parser.add_argument('--project', type=Path, default=ROOT / 'private/psx-special/TerraDiverSpecial')
    args = parser.parse_args()
    project = args.project.resolve()
    config = project / 'game.toml'
    cue = project / tomllib.loads(config.read_text(encoding='utf-8'))['game']['disc']
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        cases = work / 'cases.txt'
        with cases.open('w', encoding='ascii') as output:
            oracle = Original(cue, output)
            make_cases(oracle)
        # From a clean boot, join Special Mode and let the shared gameplay
        # overlay load before running the cases on this disposable process.
        pads = work / 'pad.txt'
        pads.write_text('280 START\n284 NONE\n480 START\n484 NONE\n680 START\n684 NONE\n'
                        '1160 START\n1164 NONE\n1650 LEFT\n1654 NONE\n1710 CIRCLE\n1714 NONE\n')
        run = subprocess.run([qa_executable(args.binary, work), '--game', config, '--no-launcher', '--disc', cue,
                              '--hidden-window', '--renderer', 'software', '--capture-size', '320x240',
                              '--memcard-dir', work / 'saves', '--input-script', pads,
                              '--exit-at-frame', '2450'], cwd=work, capture_output=True, text=True,
                             env={**os.environ, 'SDL_AUDIODRIVER': 'dummy', 'TERRA_RANK_CASES': str(cases)})
        expected = f'PlayStation rank: {oracle.cases} cases, {oracle.checks} matching reads'
        if run.returncode or expected not in run.stdout.splitlines():
            raise SystemExit(f'QA process exited {run.returncode}.\n{run.stdout[-2000:]}\n{run.stderr[-2000:]}\nMissing rank check.')
        print(expected)


if __name__ == '__main__':
    main()
