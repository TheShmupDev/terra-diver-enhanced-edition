"""Replay a lost credit and check the rank HUD fade and Game Over music."""
import argparse
import math
import os
from pathlib import Path
import struct
import sys
import tempfile
import wave

from PIL import Image, ImageChops

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'vendor/saturn-recomp/src'))
from saturnrecomp import agent


def check_music(path, fade_field, last_field):
    with wave.open(str(path)) as wav:
        rate = wav.getframerate()
        assert (rate, wav.getsampwidth(), wav.getnchannels()) == (44100, 2, 2)
        wav.setpos(wav.getnframes() * (fade_field - 90) // last_field)
        samples = list(struct.iter_unpack('<hh', wav.readframes(4 * rate)))
    # Find the first chord after the silence between the countdown and Game Over.
    quiet = 0
    for onset, (left, right) in enumerate(samples):
        if max(abs(left), abs(right)) <= 2:
            quiet += 1
        elif quiet >= rate // 4:
            break
        else:
            quiet = 0
    else:
        raise AssertionError('Missing Game Over cue after the countdown')

    # Both retail recordings rise from under 1% of the 400 ms level in the
    # first 50 ms to about 12% at 150 ms. The linear attack began around 30%.
    chord = samples[onset:onset + rate // 2]
    assert len(chord) == rate // 2, 'Truncated Game Over cue'
    window = rate // 20
    for channel in zip(*chord, strict=True):
        early, middle, late = (math.sqrt(sum(v * v for v in channel[i * window:(i + 1) * window]) / window)
                               for i in (0, 3, 8))
        assert late > 200 and early < 0.02 * late and 0.05 * late < middle < 0.25 * late, (early, middle, late)


def check(binary, media, inputs, writes, fields):
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        settings = work / 'settings.ini'
        settings.write_text('[display]\nrank_hud = both\nvsync = off\n')
        args = [*media, '--settings', str(settings), '--save', '-', '--scale', '1',
                '--clock', '1997-01-28T12:00:00', '--input', inputs, '--write', writes,
                '--resume', str(fields[0]), '--shot', ','.join(map(str, fields)), '--wav', str(work / 'audio.wav')]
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
        check_music(work / 'audio.wav', fields[0], fields[-1])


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
    print('Both editions passed the rank HUD fade and Game Over music checks.')
