"""Measure XTest events at the Saturn pad latch and the Stage 1 player's input word on Xvfb."""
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
                '--record-input', str(record), '--watch', '060C55A0:060C55A1',
                '--watch-vblanks', '2980:99999', '--scale', '1', '--out', str(work)]
        with log.open('wb') as stream, subprocess.Popen(args, stdout=stream, stderr=stream,
                env={**os.environ, 'SDL_AUDIODRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software'}) as game:
            try:
                wait_for(lambda: 'resumed at VBlank' in log.read_text(errors='replace'), game, 45)
                win = next(w for w in screen.screen().root.query_tree().children if w.get_wm_name() == 'Terra Diver')
                win.set_input_focus(X.RevertToParent, X.CurrentTime)
                screen.sync()
                with record.open() as data, log.open() as game_log:
                    data.seek(0, 2)
                    latch_delays, player_delays = [], []
                    for i in range(2 * count):
                        time.sleep(rng.uniform(0.015, 0.052))
                        down = i % 2 == 0
                        game_log.seek(0, 2)
                        start = time.perf_counter_ns()
                        xtest.fake_input(screen, X.KeyPress if down else X.KeyRelease, key)
                        screen.flush()
                        expected = re.compile(r'\d+:' + ('A' if down else '') + ',')
                        wait_for(lambda: expected.search(data.read()), game, 2)
                        latch_delays.append((time.perf_counter_ns() - start) / 1e6)
                        # SOQ:0601BA40 copies the game-resolved controls for the
                        # current player here, before movement and firing.
                        value = '0400' if down else '0000'
                        marker = re.compile(rf'store16 060C55A0 = {value} in \S+ \(pr 06007F48,')
                        wait_for(lambda: marker.search(game_log.read()), game, 2)
                        player_delays.append((time.perf_counter_ns() - start) / 1e6)
            finally:
                game.terminate()
                game.wait(timeout=5)
                screen.close()
    for label, delays in [('pad latch', latch_delays), ('player update', player_delays)]:
        ordered = sorted(delays)
        print(f'{label}, {len(delays)} edges, median {statistics.median(delays):.2f} ms, '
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
