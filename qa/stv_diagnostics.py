"""Check cold VDP1 RAM and the cabinet's two completed memory-test screens."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

from PIL import Image


def check(binary, cartridge, enhanced=False):
    inputs = '2100:L,2106:,2266:R,2272:,2292:L,2298:,20010:L,20016:'
    expected = {
        20000: 'd883b30a654775dc87295bee7d76476237b6feb1fd5143a898c12f58536ab7ee',
        32000: '8c28635b3f6ca43e292f130b03d1f49f6d3d88835c8c8da3316d4a6e1ad3d040',
    }
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        settings = Path(__file__).with_name('original-video.ini').resolve()
        if enhanced:
            # The ROM test includes the music table and projectile graphics.
            original = settings.read_text()
            settings = folder / 'cartridge-media.ini'
            settings.write_text(original + '\n[game]\nenhanced_saturn_music = false\nenhanced_saturn_bullets = false\n')
        run = subprocess.run(
            [binary, '--cartridge', cartridge, '--headless', '--save', '-', '--settings', settings,
             '--clock', '1997-01-28T12:00:00', '--input', inputs, '--shot', '20000,32000',
             '--dump', '1', '--vblanks', '32000', '--out', folder, *(['--enhanced'] if enhanced else [])],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if run.returncode:
            raise RuntimeError(run.stdout.decode(errors='replace')[-1600:])
        # Refresh one in JUET, in bus byte order. The draw buffer follows sprite VRAM.
        with (folder / 'dump-1.bin').open('rb') as dump:
            if sha256(dump.read(0x80000)).hexdigest() != 'b633b3f6d7e170519672268fa81bd088e224d600824731f498836a8e1480f280':
                raise AssertionError('Cold VDP1 RAM differs from the cartridge reference')
            if sha256(dump.read(0x40000)).hexdigest() != '3b874d3ba46c638fc3094f8e92fb744ca974893873f8885f54e23760f9b6311b':
                raise AssertionError('Cold sprite framebuffer differs from the cartridge reference')
        for field, digest in expected.items():
            with Image.open(folder / f'shot-{field}.png') as image:
                if sha256(image.convert('RGB').tobytes()).hexdigest() != digest:
                    raise AssertionError(f'Cabinet diagnostic result differs at field {field}')
        print('Cold sprite VRAM, the draw framebuffer and both completed cabinet memory-test screens matched.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cartridge'):
        parser.add_argument(name, type=lambda arg: Path(arg).resolve(strict=True))
    parser.add_argument('--enhanced', action='store_true', help='run Enhanced Edition with original cartridge media')
    check(**vars(parser.parse_args()))
