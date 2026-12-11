"""Use isolated SDL input and a private score queue to test save-state rules with recording on and off."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

from pad_fixture import build_pad


def check(binary, media, arcade, work, mode):
    keys, log = work / 'keys', work / 'game.log'
    os.mkfifo(keys)
    settings, queue = work / 'settings.ini', work / 'queue'
    settings.write_text('[display]\nvsync = off\n[gamepad]\nsave_state = leftstick\nload_state = righttrigger\nz =\n')
    queue.mkdir()
    env = {**os.environ, 'HOME': str(work), 'CFFIXED_USER_HOME': str(work),
           'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software',
           'TERRA_QA_CONTROLLERS': str(keys),
           'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(build_pad(work))}
    # Use the normal recording path. Scripted input and headless runs are ineligible.
    menu = [(1950, 9), (2050, 6), (2300, 2), (2700, 2)] if arcade else [
        (1450, 6), (1670, 6), (1850, 2), (2050, 2), (2290, 2)]
    # Saturn's original drive timing includes the stage briefing.
    save_at, finish_at = (3300, 4200) if arcade else (4200, 5100)
    fields = [field for field, _ in menu] + [save_at, finish_at]
    medium = ['--unified-arcade', '--cartridge', media] if arcade else ['--accurate-drive', '--cue', media]
    command = [binary, *medium, '--settings', settings, '--save', work / 'backup', '--out', work,
               '--scale', '1', '--shot', ','.join(map(str, fields))]
    if mode == 'ranked':
        command += ['--ranked-replays', queue]
    elif mode == 'local':
        command += ['--record-replay', work / 'local.tdr']
    with keys.open('r+b', buffering=0) as pad, log.open('wb') as output, subprocess.Popen(
            command, cwd=work, env=env, stdout=output, stderr=output) as game:
        def wait_for(condition, label):
            deadline = time.monotonic() + 75
            while not condition():
                if game.poll() is not None or time.monotonic() >= deadline:
                    raise AssertionError(f'{label}\n{log.read_text(errors="replace")[-1400:]}')
                time.sleep(.02)

        def send(op, value):
            pad.write(bytes([ord(op), 0, value]))
            time.sleep(.12)

        def frame(field):
            wait_for(lambda: (work / f'shot-{field}.png').exists(), f'field {field}')

        try:
            send('+', 0)
            for field, button in menu:
                frame(field)
                send('b', button)
                send('u', button)
            frame(save_at)
            send('b', 2)
            send('k', 64)  # F7 selects slot 2.
            send('k', 62)  # F5 saves.
            wait_for(lambda: 'Saved to slot 2' in log.read_text(), 'keyboard save')
            send('b', 7)
            send('u', 7)
            wait_for(lambda: log.read_text().count('Saved to slot 2') == 2, 'controller save')
            slots = work / 'backup.states' / ('stv' if arcade else 'saturn')
            assert (slots / 'slot-2.tds').is_file() and (slots / 'slot-2.previous.tds').is_file()
            def menu_action(row):
                send('k', 41)
                for _ in range(row):
                    send('k', 81)
                send('k', 40)

            menu_action(6)  # Save state outside Practise.
            wait_for(lambda: log.read_text().count('Saved to slot 2') == 3, 'pause menu save')
            menu_action(8)  # Load state, even with a previous save.
            if mode == 'off':
                wait_for(lambda: 'Loaded slot 2' in log.read_text(), 'ordinary menu load')
                assert not list(queue.iterdir()) and not (work / 'local.tdr').exists()
                print(f'{binary.name}: save and load outside Practise passed')
                return
            send('k', 41)  # Disabled Load left the pause menu open.
            send('k', 65)  # F8 and the remapped trigger both target a valid slot.
            send('t', 1)
            send('t', 0)
            wait_for(lambda: log.read_text().count('Live run is being recorded.') == 2, 'load guards')
            assert 'Loaded slot' not in log.read_text() and not list(queue.iterdir())
            frame(finish_at)
            send('u', 2)
            send('k', 59)  # F2, then Start explicitly leaves ranked play.
            send('b', 6)
            send('u', 6)
            wait_for(lambda: 'Practising stage 1' in log.read_text(), 'practise transition')
            if mode == 'local':
                replay = work / 'local.tdr'
                assert not list(queue.iterdir())
            else:
                replay, = queue.glob('*/run.tdr')
            recording = replay.read_bytes()
            assert not recording[5] & 128 and struct.unpack_from('<I', recording, 6)[0] >= finish_at
            send('k', 65)
            wait_for(lambda: 'Loaded slot 2' in log.read_text(), 'load in practise')
            send('k', 60)
            wait_for(lambda: 'Practise section restarted' in log.read_text(), 'retry the ranked save in practise')
            assert list(queue.glob('*/run.tdr')) == ([replay] if mode == 'ranked' else [])
            assert replay.read_bytes() == recording
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(timeout=10)

    playback = work / 'playback'
    playback.mkdir()
    result = subprocess.run([binary, *medium, '--headless', '--settings', settings, '--play-replay', replay,
                             '--shot', str(finish_at), '--out', playback],
                            cwd=work, env=env, capture_output=True, timeout=90)
    assert result.returncode == 0, result.stderr[-1400:]
    shot = f'shot-{finish_at}.png'
    assert (work / shot).read_bytes() == (playback / shot).read_bytes(), 'Replay diverged after saving'
    print(f'{binary.name}: {mode} saves, blocked loads, matching replay and unranked retry passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path)
    parser.add_argument('--arcade', action='store_true')
    parser.add_argument('--mode', choices=['off', 'local', 'ranked'], default='ranked')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-ranked-states-') as temp:
        check(args.binary.resolve(), args.media.resolve(), args.arcade, Path(temp), args.mode)
