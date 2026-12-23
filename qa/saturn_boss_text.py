"""Verify Saturn boss results after using Continue in Stages 1–5."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import zlib


# Start on Continue, result field, font left behind by Continue,
# and the checked result screenshot (SHA-256 prefix).
CASES = [
    (3856, 4900, 0xa32b4bb8, '8ad4196f2c7cd949'),
    (3904, 5020, 0xad1e4c0e, '9a37d4ca671a9d0f'),
    (3952, 5380, 0x78f2df7c, 'c33d4c7a6af0fc11'),
    (3784, 5140, 0xd24f5c46, '1db549b33311a185'),
    (3928, 5260, 0xaa0e2300, 'd5f8b08d37e52abf'),
]


def route(engine, cue, stage, language, work):
    start, result, stale, _ = CASES[stage - 1]
    settings = work / 'settings.ini'
    settings.write_text('[display]\ncrt_filter=off\nearly_sprites=false\n'
                        f'[game]\nlanguage={language}\nsaturn_difficulty=5\n'
                        'prevent_arcade_slowdown=true\nscoring_fixes=false\n')
    inputs = ['1450:START', '1460:', '1670:START', '1680:', '1850:A', '1860:',
              '2050:A', '2060:', '2290:A', '2300:', f'{start}:START', f'{start+12}:']
    # Resume firing on the new credit, alternating bombs every 24 fields.
    for field in range(start + 24, result, 12):
        buttons = 'A+B' if (field - 3100) % 48 < 24 else 'A'
        inputs.append(f'{field}:{buttons}')
    tape = work / 'input'
    tape.write_text(','.join(inputs))
    lives = ['3700:060C55AC=00'] + [f'{f}:060C55AC=03' for f in range(start+36, result, 48)]
    expected = {3600: 0x478c5bd2, start+120: stale, result: 0x478c5bd2}
    args = [engine, '--headless', '--accurate-drive', '--cue', cue, '--save', '-',
            '--settings', settings, '--clock', '1997-01-28T11:59:48.329069778',
            '--practise', f'{stage} 14 5 7 10 boss continue 1', '--input', '@' + str(tape),
            '--cheat', 'SOQ:060C55AE=07', '--cheat', 'SOQ:060C5572=05',
            '--write', ','.join(lives)]
    return args, expected


def check(engine, cue, stage, language, work):
    args, expected = route(engine, cue, stage, language, work)
    _, result, _, picture = CASES[stage - 1]
    args += ['--out', work, '--vblanks', str(result+1),
             '--dump', ','.join(map(str, expected)), '--shot', str(result)]
    env = dict(os.environ, SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy')
    subprocess.run(args, cwd=work, env=env, check=True, timeout=360)
    for field, wanted in expected.items():
        dump = (work / f'dump-{field}.bin').read_bytes()
        offset = len(dump) - 0x1000 - 0x200 - 0x80000 + 0x78000
        actual = zlib.crc32(dump[offset:offset + 0x5800])
        if actual != wanted:
            raise AssertionError(f'{language} Stage {stage} field {field}: font {actual:08x}, expected {wanted:08x}')
    frame = (work / f'shot-{result}.png').read_bytes()
    if not hashlib.sha256(frame).hexdigest().startswith(picture):
        raise AssertionError(f'{language} Stage {stage} result picture changed')
    print(f'Saturn {language} Stage {stage} Continue and boss result passed.', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', type=Path)
    parser.add_argument('cue', type=Path)
    args = parser.parse_args()
    for mode in ('english', 'raizing'):
        for number in range(1, 6):
            with tempfile.TemporaryDirectory() as directory:
                check(args.engine.resolve(), args.cue.resolve(), number, mode, Path(directory))
