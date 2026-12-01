"""Replay a lost credit and compare the presented rank HUD with the raw game frames."""
import argparse
import os
from pathlib import Path
import sys
import tempfile

from PIL import Image, ImageChops

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'vendor/saturn-recomp/src'))
from saturnrecomp import agent


def check(binary, media, inputs, writes, fields):
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        settings = work / 'settings.ini'
        settings.write_text('[display]\nrank_hud = both\nvsync = off\n')
        args = [*media, '--settings', str(settings), '--save', '-', '--scale', '1',
                '--clock', '1997-01-28T12:00:00', '--input', inputs, '--write', writes,
                '--resume', str(fields[0]), '--shot', ','.join(map(str, fields))]
        with agent.start(str(binary), args, folder) as game:
            game.step(fields[0] - game.vblank - 1)
            game._ask('sample-phase field-end-video')
            # The original subtracts 7 from each colour channel per fade step.
            # These fields sample full brightness, steps 13 and 25, then the
            # GAME OVER screen, initials and rankings.
            for field, peak in zip(fields, (248, 157, 73, None, None, None), strict=True):
                game.step(field - game.vblank)
                frame = game.frame()
                shown = Image.frombytes('RGB', (frame.width, frame.height), frame.rgb)
                with Image.open(work / f'shot-{field}.png') as shot:
                    delta = ImageChops.difference(shown, shot.convert('RGB'))
                if peak is None:
                    assert delta.getbbox() is None, (field, delta.getbbox())
                    continue
                for region in ((24, 208, 88, 216), (89, 208, 128, 216)):  # number, graph
                    x0, y0, x1, y1 = region
                    blue = [shown.getpixel((x, y))[2] for y in range(y0, y1) for x in range(x0, x1)
                            if delta.getpixel((x, y)) != (0, 0, 0)]
                    assert max(blue, default=None) == peak, (field, region, peak)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn_binary', 'cue', 'arcade_binary', 'cartridge'):
        cli.add_argument(name, type=lambda arg: Path(arg).resolve(strict=True))
    args = cli.parse_args()
    os.environ.update(SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy', SDL_RENDER_DRIVER='software')
    check(args.saturn_binary, ['--cue', str(args.cue), '--fast-drive'],
          '1450:START,1460:,1670:START,1680:,1850:A,1860:,2050:A,2060:,2290:A,2300:',
          '3250:060C55B4=00879E40,3250:060C55AC=00', (5580, 5618, 5630, 5900, 6500, 7500))
    check(args.arcade_binary, ['--cartridge', str(args.cartridge)],
          '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:RIGHT+A,3060:A,3250:LEFT+A,3290:',
          '3350:060BDA30=0076AC48,3350:060BDA28=00', (5280, 5310, 5322, 5550, 6150, 6900))
    print('The rank number and graph faded with both games and stayed hidden through ranking.')
