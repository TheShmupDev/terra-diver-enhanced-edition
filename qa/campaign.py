"""Run a personal, test-assisted campaign. Normal game launches keep the original life counter."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

LAST_FRAME = 180000
CHECKPOINTS = (10000, 22000, 34000, 46000, 58000, 70000, 82000, 94000, 106000,
               *range(116000, 152001, 2000), 160000, 170000, LAST_FRAME)


def campaign_input(alternate_weapons=False, *, steady_fire=False):
    events = {1450: 'START', 1460: '', 1670: 'START', 1680: '', 1850: 'A', 1860: '',
              2050: 'A', 2060: '', 2290: 'A', 2300: ''}
    if steady_fire:
        if alternate_weapons:
            raise ValueError('Steady fire uses only the A button during combat.')
        return ','.join(f'{frame}:{buttons}' for frame, buttons in events.items()) + ',2980:A'
    last = ''
    for frame in range(2980, LAST_FRAME, 10):
        phase = (frame - 2980) % 300
        move = ''
        if phase < 65 or phase >= 235:
            move = 'RIGHT'
        elif 80 <= phase < 212:
            move = 'LEFT'
        pulse = (frame - 2980) % 200
        fire = 'A' if pulse < 120 or pulse % 30 < 10 else ''
        bomb = 'B' if frame in (3800, 5800, 8200) else ''
        vertical = switch = ''
        if alternate_weapons:
            y_phase = (frame - 2980) % 720
            if y_phase < 80:
                vertical = 'UP'
            elif 360 <= y_phase < 440:
                vertical = 'DOWN'
            switch = 'C' if (frame - 3120) % 1000 == 0 else ''
            if (frame - 5800) % 3200 == 0:
                bomb = 'B'
        buttons = '+'.join(k for k in (move, vertical, fire, switch, bomb) if k)
        if buttons != last:
            events[frame] = buttons
            last = buttons
    return ','.join(f'{frame}:{buttons}' for frame, buttons in events.items())


def run(binary, cue, out):
    out.mkdir(parents=True, exist_ok=True)
    replay = out / 'campaign.input'
    replay.write_text(campaign_input())
    settings = Path(__file__).with_name('original-video.ini').resolve()
    args = [str(binary), '--fast-drive', '--cue', str(cue), '--headless', '--settings', str(settings), '--save', '-',
            '--clock', '1997-01-28T12:00:00', '--input', '@' + str(replay), '--cheat', 'SOQ:060C55AC=03', '--vblanks', str(LAST_FRAME),
            '--out', str(out), '--shot', ','.join(map(str, CHECKPOINTS)), '--coverage', str(out / 'coverage.tsv')]
    with (out / 'log.txt').open('wb') as log:
        result = subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, timeout=1500)
    if result.returncode:
        raise SystemExit((out / 'log.txt').read_text(errors='replace')[-1600:])
    verify(out)


def verify(out):
    log = (out / 'log.txt').read_text(errors='replace')
    if 'FATAL' in log or f'after {LAST_FRAME} VBlanks' not in log:
        raise SystemExit(log[-1600:])
    modules = {line.split()[0] for line in (out / 'coverage.tsv').read_text().splitlines() if line.endswith(' 1')}
    expected = {'SOQ', 'STG_A', 'STG_B', 'STG_C', 'STG_E', 'STG_L', 'STG_O', 'STG_S'}
    if modules != expected:
        raise SystemExit(f'Missing campaign modules: {sorted(expected - modules)}')
    expected_shots = json.loads((Path(__file__).with_name('campaign-checkpoints.json')).read_text())
    for frame, digest in expected_shots.items():
        image = out / f'shot-{frame}.png'
        if hashlib.sha256(image.read_bytes()).hexdigest() != digest:
            raise SystemExit(f'Campaign checkpoint {frame} differs. Capture retained at {image}.')
    print(f'{LAST_FRAME} VBlanks, all {len(modules)} compiled modules and {len(expected_shots)} checkpoints passed.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('binary', 'cue', 'out'):
        parser.add_argument(option, type=Path)
    args = parser.parse_args()
    run(args.binary.resolve(), args.cue.resolve(), args.out.resolve())
