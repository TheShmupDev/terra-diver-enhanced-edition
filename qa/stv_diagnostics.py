"""Run the cabinet's two memory-test pages and compare their completed result screens."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

from PIL import Image


def check(binary, cartridge):
    inputs = '2100:L,2106:,2266:R,2272:,2292:L,2298:,20010:L,20016:'
    expected = {
        20000: 'd883b30a654775dc87295bee7d76476237b6feb1fd5143a898c12f58536ab7ee',
        32000: '8c28635b3f6ca43e292f130b03d1f49f6d3d88835c8c8da3316d4a6e1ad3d040',
    }
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        settings = Path(__file__).with_name('original-video.ini').resolve()
        run = subprocess.run(
            [binary, '--cartridge', cartridge, '--headless', '--save', '-', '--settings', settings,
             '--clock', '1997-01-28T12:00:00', '--input', inputs, '--shot', '20000,32000',
             '--vblanks', '32000', '--out', folder],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if run.returncode:
            raise RuntimeError(run.stdout.decode(errors='replace')[-1600:])
        for field, digest in expected.items():
            with Image.open(folder / f'shot-{field}.png') as image:
                if sha256(image.convert('RGB').tobytes()).hexdigest() != digest:
                    raise AssertionError(f'Cabinet diagnostic result differs at field {field}')
        print('The completed cabinet RAM and cartridge ROM test screens matched.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cartridge'):
        parser.add_argument(name, type=lambda arg: Path(arg).resolve(strict=True))
    check(**vars(parser.parse_args()))
