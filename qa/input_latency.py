"""Time XTest keyboard events through the game's real Saturn pad latch on a private Xvfb display."""
import argparse
import os
from pathlib import Path
import random
import re
import statistics
import subprocess
import tempfile
import time

from Xlib import X, XK, display
from Xlib.ext import xtest


def wait_for(check, game, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = check()
        if result:
            return result
        if game.poll() is not None:
            raise RuntimeError('Game exited before the expected input.')
        time.sleep(0.0002)
    raise RuntimeError('Timed out waiting for game input.')


def measure(binary, cue, count):
    screen = display.Display()
    key = screen.keysym_to_keycode(XK.string_to_keysym('z'))
    rng = random.Random(10616)
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        record, log = work / 'input.txt', work / 'run.log'
        replay = Path(__file__).with_name('stage1.input').resolve()
        args = [str(binary.resolve()), '--fast-drive', '--cue', str(cue.resolve()), '--save', '-', '--settings', '-',
                '--clock', '1997-01-28T12:00:00', '--input', '@' + str(replay), '--resume', '2980',
                '--record-input', str(record), '--scale', '1', '--out', str(work)]
        with log.open('wb') as stream, subprocess.Popen(args, stdout=stream, stderr=stream,
                env={**os.environ, 'SDL_AUDIODRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software'}) as game:
            try:
                wait_for(lambda: 'resumed at VBlank' in log.read_text(errors='replace'), game, 45)
                win = next(w for w in screen.screen().root.query_tree().children if w.get_wm_name() == 'saturn-recomp')
                win.set_input_focus(X.RevertToParent, X.CurrentTime)
                screen.sync()
                with record.open() as data:
                    data.seek(0, 2)
                    delays = []
                    for i in range(2 * count):
                        time.sleep(rng.uniform(0.015, 0.052))
                        down = i % 2 == 0
                        start = time.perf_counter_ns()
                        xtest.fake_input(screen, X.KeyPress if down else X.KeyRelease, key)
                        screen.flush()
                        expected = re.compile(r'\d+:' + ('A' if down else '') + ',')
                        wait_for(lambda: expected.search(data.read()), game, 2)
                        delays.append((time.perf_counter_ns() - start) / 1e6)
            finally:
                game.terminate()
                game.wait(timeout=5)
                screen.close()
    ordered = sorted(delays)
    print(f'{len(delays)} edges, median {statistics.median(delays):.2f} ms, '
          f'p95 {ordered[(95 * len(delays) + 99) // 100 - 1]:.2f} ms, max {ordered[-1]:.2f} ms')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('cue', type=Path)
    cli.add_argument('--pairs', type=int, default=80)
    options = cli.parse_args()
    if options.pairs < 1:
        cli.error('--pairs must be positive')
    measure(options.binary, options.cue, options.pairs)
