"""Check both languages on the pilot screen and the English Stage 1 city caption."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

from PIL import Image


def check_region(png, rect, expected, colour=None):
    with Image.open(png) as frame:
        crop = frame.convert('RGB').crop(rect)
        pixels = crop.tobytes()
        if colour is not None:
            # Isolate the lettering from the scrolling background.
            pixels = bytes(crop.getpixel((x, y)) == colour
                           for y in range(crop.height) for x in range(crop.width))
    actual = sha256(pixels).hexdigest()[:16]
    if actual != expected:
        raise AssertionError(f'{png.parent.name}/{png.name} {rect}: expected {expected}, got {actual}')


def verify(saturn, cue, arcade, cartridge, root):
    route = '@' + str(Path(__file__).with_name('stage1.input').resolve())
    editions = [
        ('Saturn', [saturn, '--cue', cue, '--fast-drive'], route, 1960, 2630),
        ('ST-V', [arcade, '--cartridge', cartridge],
         '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:', 2200, 2880),
    ]
    settings = root / 'settings.ini'
    for language, profile in [('Japanese', '[display]\nvsync = off\n'),
                              ('English', '[game]\nlanguage = english\n')]:
        settings.write_text(profile, encoding='utf-8')
        for edition, program, inputs, pilot, city in editions:
            out = root / f'{edition}-{language}'
            out.mkdir()
            english = language == 'English'
            fields = [pilot]
            if english:
                fields.append(city)
                if edition == 'Saturn':
                    fields.insert(0, 1780)
            run = subprocess.run([*program, '--headless', '--settings', settings, '--save', '-',
                                  '--clock', '1997-01-28T12:00:00', '--input', inputs,
                                  '--vblanks', str(fields[-1]), '--shot', ','.join(map(str, fields)),
                                  '--out', out], capture_output=True, timeout=180)
            if run.returncode:
                raise RuntimeError(run.stderr.decode(errors='replace')[-1800:])
            check_region(out / f'shot-{pilot}.png', (10, 164, 245, 207),
                         'ca3d778651ec8c0c' if english else '86d011e37e9b6499')
            if english:
                check_region(out / f'shot-{city}.png', (170, 114, 310, 153),
                             '39e6ef05b340b048', (248, 0, 0))
                if edition == 'Saturn':
                    check_region(out / 'shot-1780.png', (80, 352, 275, 381),
                                 '26bc47bd871180e8', (248, 248, 248))
            print(f'{edition} {language} passed.', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn', 'cue', 'arcade', 'cartridge'):
        parser.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    with tempfile.TemporaryDirectory() as temp:
        verify(**vars(parser.parse_args()), root=Path(temp))
