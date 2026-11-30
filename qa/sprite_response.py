"""Measure the first visible response to Stage 1 movement and fire, in game fields."""
import argparse
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PRESS = 4305
FIELDS = range(PRESS - 1, PRESS + 7)


def capture(binary, cue, out, action, original):
    out.mkdir()
    # Confirm the stage in the menu, then let the Saturn-speed load complete.
    steps = [s for s in (HERE / 'stage1.input').read_text().strip().split(',')
             if int(s.split(':')[0]) < 3200]
    steps.extend([f'{PRESS - 90}:', f'{PRESS}:{action}'])
    command = [str(binary), '--cue', str(cue), '--headless', '--save', '-',
               '--clock', '1997-01-28T12:00:00', '--input', ','.join(steps),
               '--shot', ','.join(map(str, FIELDS)), '--vblanks', str(max(FIELDS)), '--out', str(out)]
    settings = HERE / 'original-video.ini'
    if not original:
        settings = out / 'early.ini'
        settings.write_text('[display]\nearly_sprites = true\n')
    command.extend(['--settings', str(settings)])
    log = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
    if log.returncode:
        raise RuntimeError(log.stdout.decode(errors='replace')[-1200:])
    return [(out / f'shot-{f}.png').read_bytes() for f in FIELDS]


def verify(binary, cue):
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for original in (True, False):
            mode = 'original' if original else 'early'
            idle = capture(binary, cue, work / f'{mode}-idle', '', original)
            for action in ('RIGHT', 'A'):
                active = capture(binary, cue, work / f'{mode}-{action}', action, original)
                first = next((f for f, a, b in zip(FIELDS, idle, active) if a != b), None)
                if first != PRESS + (4 if original else 3):
                    raise RuntimeError(f'{mode}, {action}: input at {PRESS}, first difference at {first}')
                print(f'{mode}, {action}: first visible change {first - PRESS} fields after input')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('cue', type=Path)
    args = parser.parse_args()
    verify(args.binary.resolve(), args.cue.resolve())
