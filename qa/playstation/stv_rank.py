"""Replay native ST-V rank operations against the original Special Mode MIPS results."""
import argparse
import io
from pathlib import Path
import subprocess
import tempfile

import rank
from tools.oubu import ship_assets

WORDS = {rank.STAGE: 0x608db98, rank.DIFFICULTY: 0x608dbb8, rank.COLUMN: 0x608db94,
         rank.TIMER: 0x608dbb0, rank.ACCUMULATED: 0x608dbac, rank.BASE: 0x608dba0,
         rank.POWER: 0x608dbb4, rank.FINAL: 0x608dba4, rank.USE_ADJUST: 0x608dba8,
         rank.USE_FLAGS: 0x608dbe4, 0x8011ccc0: 0x60cc264, 0x8011cf6c: 0x60cc268}
CALLS = {rank.SET_POWER: 0x6011ba4, rank.RESET: 0x6011c08, rank.SET_BASE: 0x6011c18,
         rank.INCREASE: 0x6011dd6, rank.DECREASE: 0x6011e0a, rank.COMBINE: 0x6011e50,
         rank.TICK: 0x6011db6}


def cases(cue):
    script = io.StringIO()
    oracle = rank.Original(cue, script)
    rank.make_cases(oracle)
    for row in script.getvalue().splitlines():
        op, a, v = row.split()
        a, v = int(a, 16), int(v, 16)
        if a in (rank.LEVELS, rank.ACTIVE):
            first = 0x60bd9f2 if a == rank.LEVELS else 0x60bd9c0
            yield 'B', first, v & 255
            yield 'B', first + 1, (v >> 8) & 255
        elif a in WORDS:
            yield op, WORDS[a], v
        elif a == rank.SCENE:
            yield 'B', 0x608da80, v
        elif a == rank.FLAGS:
            yield 'H', 0x60bd9a4, v
        elif rank.ADJUST <= a < rank.ADJUST + 7:
            yield 'B', 0x608dcd0 + a - rank.ADJUST, v
        elif op == 'C' and a in CALLS:
            yield 'C', CALLS[a], 0
        elif a == 0x801eb000:
            break  # The remaining cases exercise PlayStation-specific entity layouts.


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('binary', type=Path)
    args = parser.parse_args()
    script = ''.join(f'{op} {a:x} {v:x}\n' for op, a, v in cases(args.disc))
    with tempfile.TemporaryDirectory() as work:
        tables = Path(work) / 'special-rank.bin'
        tables.write_bytes(ship_assets(args.disc)[2][0x714:0x76b])
        subprocess.run([args.binary, tables], input=script, text=True, check=True)
