"""Measure the first visible response to Stage 1 movement and fire, in game fields."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PRESS = 3964
FIELDS = range(PRESS - 1, PRESS + 7)


def capture(binary, cue, out, action, original, ship=1):
    out.mkdir()
    # Start each pilot at rest. On this field all three ships are controllable
    # and both movement and fire are visible against an idle run.
    steps = [s for s in (HERE / 'stage1.input').read_text().strip().split(',')
             if int(s.split(':')[0]) < 2980]
    steps += {1: [], 2: ['2010:RIGHT', '2018:'],
              3: ['2008:RIGHT', '2015:', '2032:RIGHT', '2040:']}[ship]
    steps.extend(['2980:A', '2982:', f'{PRESS}:{action}', f'{PRESS + 3}:'])
    steps.sort(key=lambda s: int(s.partition(':')[0]))
    command = [str(binary), '--cue', str(cue), '--headless', '--save', '-',
               '--clock', '1997-01-28T12:00:00', '--input', ','.join(steps),
               '--watch', '060C55A0:060C55A1', '--watch-vblanks', f'{PRESS - 1}:{PRESS + 5}',
               '--peek', '060C5574', '--shot', ','.join(map(str, FIELDS)),
               '--vblanks', str(max(FIELDS)), '--out', str(out)]
    command.extend(['--settings', str(HERE / 'original-video.ini') if original else '-'])
    log = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
    text = log.stdout.decode(errors='replace')
    if log.returncode:
        raise RuntimeError(text[-1200:])
    selected = re.search(r'^\s*060C5574: ([0-9A-F]{8})', text, re.M)
    if not selected or int(selected[1], 16) >> 8 & 255 != ship:
        raise RuntimeError(f'The input replay did not select ship {ship}.')
    if action:
        marker = r'store16 060C55A0 = ([0-9A-F]{4}) in \S+ \(pr 06007F48, VBlank (\d+)'
        bit = {'RIGHT': 0x8000, 'A': 0x0400}[action]
        held = [int(field) for value, field in re.findall(marker, text) if int(value, 16) & bit]
        start = PRESS + int(original)
        if held != list(range(start, start + 3)):
            raise RuntimeError(f'Ship {ship}, {action}: unexpected press or release fields {held}')
    return [(out / f'shot-{f}.png').read_bytes() for f in FIELDS]


def verify(binary, cue, ships=(1,)):
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for ship in ships:
            for original in (True, False):
                mode = 'original' if original else 'responsive'
                idle = capture(binary, cue, work / f'{ship}-{mode}-idle', '', original, ship)
                for action in ('RIGHT', 'A'):
                    active = capture(binary, cue, work / f'{ship}-{mode}-{action}', action, original, ship)
                    first = next((f for f, a, b in zip(FIELDS, idle, active) if a != b), None)
                    if first != PRESS + (4 if original else 2):
                        raise RuntimeError(f'Ship {ship}, {mode}, {action}: input at {PRESS}, first difference at {first}')
                    print(f'Ship {ship}, {mode}, {action}: first visible change {first - PRESS} fields after input')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('cue', type=Path)
    parser.add_argument('--all-ships', action='store_true')
    args = parser.parse_args()
    verify(args.binary.resolve(), args.cue.resolve(), (1, 2, 3) if args.all_ships else (1,))
