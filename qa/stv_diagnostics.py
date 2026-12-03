"""Check cold VDP1 memory, attract art and the completed cabinet memory tests."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

from PIL import Image


def check(binary, cartridge, enhanced=False):
    inputs = '2100:L,2106:,2266:R,2272:,2292:L,2298:,20010:L,20016:'
    expected = {
        1425: '25f902a4f1f786623e872744ab314f7b01a63dfc37de54c9402f6e7e28dfcded',
        20000: 'd883b30a654775dc87295bee7d76476237b6feb1fd5143a898c12f58536ab7ee',
        32000: '8c28635b3f6ca43e292f130b03d1f49f6d3d88835c8c8da3316d4a6e1ad3d040',
    }
    # At refreshes 3 and 32, the empty erase window has cleared its minimum
    # two words. The next window requests 225 rows during a 224-line field.
    two_words_cleared = '01e37cb4abd1513496c761ee4dda256c0bdc350877b8a9d38f55c8096b73e647'
    framebuffers = {
        1: '3b874d3ba46c638fc3094f8e92fb744ca974893873f8885f54e23760f9b6311b',
        3: two_words_cleared,
        32: two_words_cleared,
        36: 'af71f464e82c46a5ad615d172c9d81bf446fcf0a19afa5956c7c440742ec0b10',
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
             '--clock', '1997-01-28T12:00:00', '--input', inputs, '--shot', ','.join(map(str, expected)),
             '--dump', ','.join(map(str, framebuffers)), '--vblanks', '32000', '--out', folder, *(['--enhanced'] if enhanced else [])],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if run.returncode:
            raise RuntimeError(run.stdout.decode(errors='replace')[-1600:])
        # Refresh one in JUET, in bus byte order. The draw buffer follows sprite VRAM.
        with (folder / 'dump-1.bin').open('rb') as dump:
            if sha256(dump.read(0x80000)).hexdigest() != 'b633b3f6d7e170519672268fa81bd088e224d600824731f498836a8e1480f280':
                raise AssertionError('Cold VDP1 RAM differs from the cartridge reference')
        for field, digest in framebuffers.items():
            with (folder / f'dump-{field}.bin').open('rb') as dump:
                dump.seek(0x80000)
                if sha256(dump.read(0x40000)).hexdigest() != digest:
                    raise AssertionError(f'Sprite draw framebuffer differs at field {field}')
        for field, digest in expected.items():
            with Image.open(folder / f'shot-{field}.png') as image:
                if sha256(image.convert('RGB').tobytes()).hexdigest() != digest:
                    raise AssertionError(f'Displayed picture differs at field {field}')
        print('Cold sprite VRAM, four draw framebuffers, the attract picture and both cabinet memory-test screens matched.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cartridge'):
        parser.add_argument(name, type=lambda arg: Path(arg).resolve(strict=True))
    parser.add_argument('--enhanced', action='store_true', help='run Enhanced Edition with original cartridge media')
    check(**vars(parser.parse_args()))
