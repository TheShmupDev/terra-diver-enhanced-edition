"""Verify actual pause HUD focus, back/re-entry, and captures at a constrained drawable."""
import argparse
import configparser
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, DOWN, UP, RIGHT = 41, 40, 81, 82, 79


def check(binary, media, arcade, size, work, slowdown=False, stock=False, practise=False):
    keys = work / 'keys'
    os.mkfifo(keys)
    ini = work / 'settings.ini'
    ini.write_text('[display]\nvsync = off\nrank_hud = number\nrank_units = absolute\n'
                   'rank_hud_location = bottom-left\nnext_extend_location = off\n'
                   'hitboxes = false\nhitboxes_style = wireframe\n')
    log, capture_request = work / 'game.log', work / 'capture'
    probe = work / 'hud.dylib'
    flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
    subprocess.run(['cc', '-dynamiclib', '-undefined', 'dynamic_lookup', *flags,
                    Path(__file__).with_name('hud_sections_probe.c'), '-o', probe], check=True)
    env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
           'SDL_RENDER_DRIVER': 'software', 'TERRA_QA_CONTROLLERS': str(keys),
           'TERRA_QA_HUD_SIZE': size, 'TERRA_QA_HUD_CAPTURE': str(capture_request),
           'DYLD_INSERT_LIBRARIES': f'{build_pad(work)}:{probe}', 'HOME': str(work),
           'CFFIXED_USER_HOME': str(work)}
    media_args = ['--unified-arcade', '--cartridge', media] if arcade else ['--cue', media, '--fast-drive']
    command = [binary, *media_args, '--settings', ini, '--save', work / 'backup', '--out', work,
               '--scale', '3', '--resume', '100' if practise else '1950', '--input', '1:']
    with keys.open('r+b', buffering=0) as pad, log.open('wb') as output, subprocess.Popen(
            command, cwd=work, env=env, stderr=output, stdout=output) as game:
        def wait_for(predicate, message, timeout=12):
            finish = time.monotonic() + timeout
            while not predicate():
                if game.poll() is not None or time.monotonic() > finish:
                    raise AssertionError(f'{message}:\n' + log.read_text(errors='replace')[-2200:])
                time.sleep(.04)

        def keyboard(*inputs):
            for value in inputs:
                pad.write(bytes([ord('k'), 0, value]))
                time.sleep(.095)

        def controller(value):
            pad.write(bytes([ord('b'), 0, value]))
            time.sleep(.13)
            pad.write(bytes([ord('u'), 0, value]))
            time.sleep(.11)

        def capture(name):
            path = work / (name + '.bmp')
            temp = work / 'capture.new'
            temp.write_text(str(path))
            temp.replace(capture_request)
            width, height = map(int, size.split('x'))
            wait_for(lambda: path.exists() and path.stat().st_size >= width * height * 3,
                     'missing complete screenshot: ' + name)

        def present(key, expected):
            def current():
                parsed = configparser.ConfigParser()
                parsed.read(ini)
                return parsed['display'].get(key) == expected
            wait_for(current, f'{key} not {expected}')

        try:
            wait_for(lambda: 'resumed at VBlank' in log.read_text(errors='replace'), 'game startup', 75)
            if practise:
                def logged(message, count=1):
                    wait_for(lambda: log.read_text(errors='replace').count(message) >= count, message, 60)

                keyboard(ESC)
                capture('normal-pause')
                keyboard(DOWN, DOWN, DOWN, ENTER, RIGHT, DOWN, RIGHT, DOWN, RIGHT, *([DOWN] * 5), RIGHT)
                capture('practise-setup')
                pad.write(bytes([ord('+'), 0, 0]))
                logged('player 1')
                controller(6)  # Start the selected boss directly from After clear.
                logged('Practising stage 2 boss')
                keyboard(ESC, *([DOWN] * 5), RIGHT)  # Switch Continue to Repeat during play.
                capture('practise-pause')
                keyboard(*([UP] * 4), ENTER)
                logged('Practise section restarted')
                keyboard(60)  # F3
                logged('Practise section restarted', 2)
                keyboard(ESC, *([DOWN] * 8), RIGHT, UP, ENTER)
                logged('Saved to slot 2')
                keyboard(ESC, *([DOWN] * 9), ENTER)
                logged('Loaded slot 2')
                keyboard(ESC, DOWN)
                capture('practise-loaded')
                keyboard(ENTER)
                logged('Practise section restarted', 3)
                keyboard(59, RIGHT, DOWN, RIGHT, UP, UP, ENTER)  # F2, stage 3, stage start.
                logged('Practising stage 3')
                print(f'{binary.name}: early Practise, controller start, boss retries, save/load and new stage passed')
                return
            if slowdown:
                # Gameplay is three rows above HUD. This native fixture has
                # another choice between Language and Bomb scoring bugs.
                keyboard(ESC, *([DOWN] * 2), ENTER, ENTER)
                capture('gameplay-none')
                keyboard(DOWN, DOWN, DOWN, DOWN, RIGHT)
                def saved():
                    p = configparser.ConfigParser()
                    p.read(ini)
                    return p.get('game', 'prevent_arcade_slowdown', fallback=None)
                wait_for(lambda: saved() == 'false', 'Original must persist')
                capture('gameplay-pending')
                keyboard(RIGHT)
                wait_for(lambda: saved() == 'true', 'None must persist')
                capture('gameplay-back-to-none')
                controller(1); controller(0)
                assert game.poll() is None, 'selecting must not restart the game'
                print(f'{binary.name}: actual Gameplay Slowdown saves None and Original without restarting')
                return
            keyboard(ESC, *([DOWN] * 2), ENTER, DOWN, DOWN, DOWN, ENTER)
            capture('hud-first')
            pad.write(bytes([ord('+'), 0, 0]))
            wait_for(lambda: 'player 1' in log.read_text(errors='replace'), 'virtual controller connected')
            # Hold well past the last row. It must stop there until a fresh press.
            pad.write(bytes([ord('b'), 0, 12]))
            time.sleep(2.1)
            pad.write(bytes([ord('u'), 0, 12]))
            time.sleep(.25)
            controller(14)
            present('p2_prompt_position', 'off')
            controller(14)
            present('p2_prompt_position', 'top-right')
            pad.write(bytes([ord('v'), 0, 256 - 120]))
            time.sleep(2.1)
            pad.write(bytes([ord('v'), 0, 0]))
            time.sleep(.25)
            # Sideways holds traverse longer choices and settle at the end.
            for button, expected in ((14, 'both'), (13, 'off')):
                pad.write(bytes([ord('b'), 0, button]))
                time.sleep(1)
                pad.write(bytes([ord('u'), 0, button]))
                present('rank_hud', expected)
            controller(14)
            present('rank_hud', 'number')
            if stock:
                # No other item owns top/right until the prompt is turned off.
                keyboard(*([DOWN]*13), RIGHT)
                present('credits_position', 'off')
                keyboard(RIGHT)
                present('credits_position', 'top-center')
                keyboard(DOWN, RIGHT)
                present('p2_prompt_position', 'off')
                keyboard(*([UP]*12))
                # Independently move Rank into newly available bottom centre.
                keyboard(RIGHT)
                present('rank_hud_location', 'bottom-right')
                keyboard(RIGHT)
                present('rank_hud_location', 'bottom-center')
                keyboard(RIGHT)
                present('rank_hud_location', 'top-right')
                capture('stock-hud-new-choices')
                assert game.poll() is None
                print(f'{binary.name}: Credits Off and moved, P2 Off, shared native bottom-centre/top-right through actual Esc menu')
                return

            keyboard(RIGHT)
            present('rank_hud', 'graph')
            keyboard(DOWN, RIGHT)
            present('rank_units', 'percentage')
            keyboard(DOWN, RIGHT)
            present('rank_hud_location', 'bottom-right')
            keyboard(DOWN, RIGHT)
            present('next_extend_location', 'top-center')
            capture('hud-middle')
            controller(12); controller(14)
            present('fps_position', 'bottom-left')  # Skip Top centre used by Next Extend.
            keyboard(UP, UP, RIGHT)
            present('rank_hud_location', 'bottom-right')  # Both alternative slots are occupied.
            keyboard(DOWN, RIGHT)
            present('next_extend_location', 'off')      # Skip FPS on the left and Rank on the right.
            keyboard(RIGHT, DOWN)
            present('next_extend_location', 'top-center')
            present('fps_position', 'bottom-left')
            controller(12); controller(14)
            present('hitboxes', 'true')
            controller(12); controller(14)
            present('hitboxes_style', 'thick-outline')
            # Move past the Hitboxes rows. Points are separate choices,
            # and can stay on with the actual hitbox overlay switched back off.
            controller(12); controller(14)
            present('show_enemy_base_points', 'true')
            controller(12); controller(14)
            present('show_enemy_awarded_points', 'true')
            controller(12); controller(14)
            present('show_pickup_points', 'true')
            controller(12); controller(14)
            present('show_lock_on_points', 'true')
            controller(12); controller(14)
            present('show_boss_health', 'true')
            controller(12); controller(14)
            present('show_enemy_health', 'true')
            capture('point-display-last')
            for _ in range(7):
                controller(11)
            controller(14)
            present('show_boss_health', 'true')
            present('show_enemy_health', 'true')
            present('show_pickup_points', 'true')
            present('hitboxes', 'false')
            present('show_enemy_base_points', 'true')
            present('show_enemy_awarded_points', 'true')
            controller(1); controller(0)
            capture('hud-reentered')
            controller(14)
            present('rank_hud', 'both')
            # The HUD is drawn in game pixels. Hit both arrows through the
            # default 4:3 picture, including any black bars in the drawable.
            w, h = map(int, size.split('x'))
            pw, ph = min(w, h*4//3), min(h, w*3//4)
            for x, expected in ((178, 'graph'), (311, 'both')):
                px = round(255*((w-pw)/2 + x*pw/352)/w)
                py = round(255*((h-ph)/2 + 40*ph/224)/h)
                pad.write(bytes([ord('m'), px, py]))
                present('rank_hud', expected)
            present('next_extend_location', 'top-center')
            present('hitboxes_style', 'thick-outline')
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(timeout=10)
    print(f'{binary.name} {size}: HUD navigation, pointer mapping, back/re-entry and frozen-state settings passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('media', type=Path)
    parser.add_argument('--arcade', action='store_true')
    parser.add_argument('--size', default='1920x1080')
    parser.add_argument('--out', type=Path)
    parser.add_argument('--slowdown', action='store_true')
    parser.add_argument('--stock', action='store_true')
    parser.add_argument('--practise', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-hud-sections-') as temp:
        work = args.out.resolve() if args.out else Path(temp)
        work.mkdir(exist_ok=True, parents=True)
        check(args.binary.resolve(), args.media.resolve(), args.arcade, args.size, work,
              args.slowdown, args.stock, args.practise)
