"""Drive a real SDL virtual pad through the Saturn title and a live stage."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

from pad_fixture import build_pad


def check(binary, cue, title):
    with tempfile.TemporaryDirectory(prefix='terra-native-hold-') as tmp:
        work = Path(tmp)
        fifo, trace, tape = (work / name for name in ('pad', 'progress', 'inputs'))
        os.mkfifo(fifo)
        trace.touch()
        probe = build_pad(work)
        env = dict(os.environ, SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy',
                   SDL_RENDER_DRIVER='software', HOME=tmp, CFFIXED_USER_HOME=tmp,
                   TERRA_QA_CONTROLLERS=str(fifo))
        env['DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'] = str(probe)
        inputs = '1450:START,1454:,1669:START,1673:' if title else '@' + str(Path(__file__).with_name('stage1.input').resolve())
        args = [binary, '--cue', cue, '--clock', '1997-01-28T11:59:48', '--save', '-',
                '--settings', work/'settings.ini', '--input', inputs, '--resume', '1794' if title else '3260',
                '--scale', '1', '--record-input', tape, '--out', work, '--progress', trace,
                '--progress-keep', '06094F68:1,0608FFB8:2']
        log = work/'game.log'
        with fifo.open('r+b', buffering=0) as pad, log.open('wb') as output, subprocess.Popen(
                args, env=env, cwd=work, stdout=output, stderr=output) as game:
            def wait_for(predicate):
                limit = time.monotonic() + 65
                while not predicate():
                    if game.poll() is not None or time.monotonic() > limit:
                        raise AssertionError(log.read_text(errors='replace')[-1800:])
                    time.sleep(.035)

            try:
                wait_for(lambda: 'resumed at VBlank' in log.read_text(errors='replace'))
                pad.write(bytes([ord('+'), 0, 0]))
                wait_for(lambda: 'player 1' in log.read_text(errors='replace'))
                offset = tape.stat().st_size if tape.exists() else 0
                button = 12 if title else 14
                pad.write(bytes([ord('b'), 0, button]))
                if title:
                    def choices():
                        return [int(row.split()[1], 16) for row in trace.read_text().splitlines()
                                if row.endswith('0203') and int(row.split()[0]) >= 1794]
                    wait_for(lambda: len(set(choices())) >= 3)
                else:
                    time.sleep(.9)
                pad.write(bytes([ord('u'), 0, button]))
                time.sleep(.42)
                if title:
                    stopped = choices()
                    time.sleep(.4)
                    assert choices() == stopped, 'title moved after release'
                else:
                    actions = re.findall(r'\d+:([^,]*),', tape.read_text()[offset:])
                    assert actions == ['RIGHT', ''], f'unexpected in-flight pad changes: {actions}'
            finally:
                game.terminate()
                game.wait(timeout=10)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=lambda p: Path(p).resolve(strict=True))
    parser.add_argument('cue', type=lambda p: Path(p).resolve(strict=True))
    args = parser.parse_args()
    for title in (True, False):
        check(args.binary, args.cue, title)
    print('Saturn title advances on hold and stops on release. Flight records one continuous direction.')
