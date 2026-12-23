"""Exercise the English Stage 6 messages after a Continue during Zodian."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import zlib


def route(engine, cue, language, work):
    settings = work / 'settings.ini'
    settings.write_text('[display]\ncrt_filter=off\nearly_sprites=false\n'
                        f'[game]\nlanguage={language}\nsaturn_difficulty=5\n'
                        'prevent_arcade_slowdown=true\nscoring_fixes=false\n')
    # Keep the ship supplied until the last death, then press Start on
    # Continue and destroy Zodian with the normal shot and bomb controls.
    inputs = ['1450:START', '1460:', '1670:START', '1680:', '1850:A', '1860:',
              '2050:A', '2060:', '2290:A', '2300:', '3100:A']
    inputs.extend(f'{f}:A+B,{f + 26}:A' for f in range(3360, 8500, 52))
    inputs.extend(['8500:', '8752:START', '8764:', '8776:A'])
    inputs.extend(f'{f}:A+B,{f + 24}:A' for f in range(8788, 12000, 48))
    tape = work / 'input'
    tape.write_text(','.join(inputs))
    lives = [f'{f}:060C55AC=03' for f in range(3400, 8485, 50)] + ['8500:060C55AC=00']
    # Both the Continue screen and the final result have their own font
    # changes. Checking only the result misses the entire transition.
    english = 0x478c5bd2
    expected = {8500: english, 8776: 0x2a049e29, 10036: english,
                10756: english, 11236: english, 11956: english}
    args = [engine, '--headless', '--accurate-drive', '--cue', cue, '--save', '-',
            '--settings', settings, '--clock', '1997-01-28T11:59:48.329069778',
            '--practise', '6 14 5 7 10 boss continue 1', '--input', '@' + str(tape),
            '--cheat', 'SOQ:060C55AE=07', '--cheat', 'SOQ:060C5572=05',
            '--write', ','.join(lives)]
    return args, expected


def check(engine, cue, language, work):
    args, expected = route(engine, cue, language, work)
    args += ['--out', work, '--vblanks', '11957',
             '--dump', ','.join(map(str, expected))]
    env = dict(os.environ, SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy')
    subprocess.run(args, cwd=work, env=env, check=True, timeout=480)
    for field, wanted in expected.items():
        dump = (work / f'dump-{field}.bin').read_bytes()
        # VDP2 VRAM is followed by colour RAM and registers.
        start = len(dump) - 0x1000 - 0x200 - 0x80000 + 0x78000
        actual = zlib.crc32(dump[start:start + 0x5800])
        if actual != wanted:
            raise AssertionError(f'{language} field {field}: font {actual:08x}, expected {wanted:08x}')
    print(f'Saturn {language} Stage 6 Continue, Zodian, warning, Gambiter 2 and result passed.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', type=Path)
    parser.add_argument('cue', type=Path)
    args = parser.parse_args()
    for language in ('english', 'raizing'):
        with tempfile.TemporaryDirectory() as directory:
            check(args.engine.resolve(), args.cue.resolve(), language, Path(directory))
