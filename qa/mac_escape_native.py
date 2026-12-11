"""Verify the visible Esc menu before and after SDL gets keyboard focus on macOS."""
import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent


def check(binary, media, arcade, work):
    probe = work / 'escape.dylib'
    flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
    subprocess.run(['cc', '-dynamiclib', '-undefined', 'dynamic_lookup', '-framework', 'AppKit',
                    *flags, HERE / 'mac_escape_probe.m', '-o', probe], check=True)
    env = dict(os.environ, SDL_MAC_BACKGROUND_APP='1', SDL_WINDOW_ACTIVATE_WHEN_SHOWN='0',
               SDL_WINDOW_ACTIVATE_WHEN_RAISED='0', SDL_VIDEO_DRIVER='cocoa', SDL_AUDIO_DRIVER='dummy',
               DYLD_INSERT_LIBRARIES=str(probe), HOME=str(work), CFFIXED_USER_HOME=str(work))
    settings = work / 'settings.ini'
    settings.write_text('[display]\nvsync = off\ncrt_filter = royale\nfullscreen = false\n')
    args = (['--unified-arcade', '--cartridge', media, '--input',
             '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:A']
            if arcade else ['--cue', media, '--fast-drive', '--input', '@' + str(HERE / 'stage1.input')])
    result = subprocess.run([binary, *args, '--resume', '3600', '--settings', settings, '--save', '-',
                             '--clock', '1997-01-28T12:00:00', '--out', work], cwd=work, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=90)
    log = result.stdout
    rows = re.findall(r'QA step (\d+) focus=(\d) field=(\d+)', log)
    assert result.returncode == 0 and [int(row[0]) for row in rows] == list(range(17)), log
    assert ''.join(row[1] for row in rows) == '0' * 8 + '1' * 9, log
    presses = ['Escape', 'Down', 'Up', 'Up', 'Return', 'Escape', 'Escape']
    assert re.findall(r'QA key (.+)', log) == presses * 2, log
    frames = {int(i): crc for i, crc in re.findall(r'QA frame (\d+) (\w+)', log)}
    for start in (0, 8):
        fields = [int(row[2]) for row in rows[start:start + 9]]
        # Gameplay stays paused through navigation and advances after Return and Esc.
        assert 0 <= fields[5] - fields[0] <= 1 and fields[6] - fields[5] > 2, log
        assert 0 <= fields[7] - fields[6] <= 1 and fields[8] - fields[7] > 2, log
        menu = [frames.get(start + i) for i in range(1, 6)]
        assert None not in menu and len(set(menu)) == 3 and menu == menu[::-1], log
    print(f'{binary.name} passed arrow taps, held Down, Enter and Esc before and after focus.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path)
    parser.add_argument('--arcade', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-escape-') as tmp:
        check(args.binary.resolve(), args.media.resolve(), args.arcade, Path(tmp))
