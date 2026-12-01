"""Check one update per refresh across a six-stage route that exhibits original hardware slowdown."""
import argparse
from collections import Counter
from pathlib import Path
import subprocess
import tempfile

from campaign import campaign_input


def intervals(binary, medium, arcade, enabled, fields, enhanced=False):
    tick, scene = ('060bd9a8', '0608da80') if arcade else ('060c552c', '0608ffb8')
    script = campaign_input(alternate_weapons=True)
    if arcade:
        combat = [event for event in script.split(',') if int(event.split(':')[0]) >= 2980]
        script = ','.join(['1950:X', '1960:', '2050:START', '2060:', '2300:A', '2310:', *combat])
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / 'controls').write_text(script)
        key = 'enhanced_no_slowdown' if enhanced else 'no_slowdown'
        (work / 'settings.ini').write_text(f'[game]\n{key} = {str(enabled).lower()}\n')
        args = [binary, '--cartridge' if arcade else '--cue', medium, '--headless', '--save', '-',
                '--settings', 'settings.ini', '--out', '.', '--input', '@controls',
                '--clock', '1997-01-28T11:59:48', '--vblanks', str(fields),
                '--cheat', 'STV:060BDA28=03' if arcade else 'SOQ:060C55AC=03',
                '--progress', 'ticks', '--progress-keep', f'{tick}:4,{scene}:2']
        if enhanced:
            args.append('--enhanced')
        with (work / 'game.log').open('wb') as log:
            result = subprocess.run(args, cwd=work, stdout=log, stderr=log)
        if result.returncode:
            raise RuntimeError((work / 'game.log').read_text(errors='replace')[-1500:])
        previous = None
        gaps = Counter()
        for line in (work / 'ticks').read_text().splitlines():
            field, value, state = line.split()
            field, value = int(field), int(value, 16)
            if state == '0602' and previous and previous[2] == state and value == previous[1] + 1:
                gaps[field - previous[0]] += 1
            previous = field, value, state
        return gaps


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('saturn', 'cue', 'stv', 'cartridge'):
        parser.add_argument(arg, type=lambda s: Path(s).resolve(strict=True))
    parser.add_argument('--quick', action='store_true', help='stop during the second stage')
    options = parser.parse_args()
    for binary, medium, arcade, enhanced in ((options.saturn, options.cue, False, False),
                                             (options.stv, options.cartridge, True, False),
                                             (options.stv, options.cartridge, True, True)):
        original = intervals(binary, medium, arcade, False, 24000, enhanced)
        fast = intervals(binary, medium, arcade, True, 24000 if options.quick else 133000, enhanced)
        assert original[2] > 0, (binary.name, 'the route did not exercise original slowdown', original)
        assert fast[1] >= (20000 if options.quick else 110000) and set(fast) == {1}, (binary.name, fast)
        print(f'{"Enhanced" if enhanced else binary.name}: {fast[1]} consecutive combat intervals at one refresh per update', flush=True)
