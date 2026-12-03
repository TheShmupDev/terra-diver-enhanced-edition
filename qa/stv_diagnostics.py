"""Check cold VDP1 memory, attract art and the completed cabinet memory tests."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

from PIL import Image


def check_pictures(folder, expected):
    for field, digest in expected.items():
        with Image.open(folder / f'shot-{field}.png') as image:
            if sha256(image.convert('RGB').tobytes()).hexdigest() != digest:
                raise AssertionError(f'Displayed picture differs at field {field}')


def check(binary, cartridge, enhanced=False):
    inputs = '2100:L,2106:,2266:R,2272:,2292:L,2298:,20010:L,20016:'
    startup_pictures = {
        1423: '25f902a4f1f786623e872744ab314f7b01a63dfc37de54c9402f6e7e28dfcded',
        1561: '5a208afdbc73ad800f2ad9cf08c242187db1ffc056249fc966b60b002c23cbe8',
        1766: '8a8923316f58d6d5bb93eac8a27acc0dadb8f5564161f9c38bcf273cfd4ea5dc',
    }
    expected = {
        **startup_pictures,
        1425: startup_pictures[1423],
        1566: '322c441ad4cb399fc4926b72759fee5c1d70f346f63f015463f3592cb328e121',
        1586: '249868142de68ec8be7afe4ab3080bed5bbda7b71cb3a3dbc2040248f6c4c429',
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
        game = [binary, '--cartridge', cartridge, '--headless', '--save', '-',
                '--clock', '1997-01-28T12:00:00', *(['--enhanced'] if enhanced else [])]
        run = subprocess.run(
            [*game, '--out', folder, '--settings', settings, '--input', inputs, '--shot', ','.join(map(str, expected)),
             '--dump', ','.join(map(str, framebuffers)), '--vblanks', '32000'],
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
        check_pictures(folder, expected)
        # On the moving-010 route JUET blanks the complete transition, then
        # draws the Stage 1 background partway through its first gameplay field.
        # Check the startup art and both transition pictures with the desktop
        # sprite preview enabled.
        preview_pictures = {
            **startup_pictures,
            2416: 'fcc0d7fc9295c54536093f374f7bef61cf7d6357390e98f8d64b27b01917b618',
            2802: '7c20c1e5f60371166527c3fd157138f01c6c499b3bd0e52f727d6b420055bda3',
        }
        route = '1950:X,1960:,2050:START,2060:,2180:RIGHT,2190:,2300:A,2310:,2700:A,2800:'
        preview_output = folder / 'preview'
        preview_output.mkdir()
        preview = preview_output / 'video.ini'
        preview.write_text(settings.read_text().replace('arcade_early_sprites = false', 'arcade_early_sprites = true'))
        subprocess.run([*game, '--out', preview_output, '--settings', preview, '--input', route,
                        '--shot', ','.join(map(str, preview_pictures)),
                        '--vblanks', '2802'], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        check_pictures(preview_output, preview_pictures)
        print('Cold sprite memory, attract pictures, cabinet memory tests and low-lag stage entry matched JUET.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cartridge'):
        parser.add_argument(name, type=lambda arg: Path(arg).resolve(strict=True))
    parser.add_argument('--enhanced', action='store_true', help='run Enhanced Edition with original cartridge media')
    check(**vars(parser.parse_args()))
