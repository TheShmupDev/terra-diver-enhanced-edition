"""Verify genuine native cold-boot, fresh tape and legacy tape difficulty."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


def verify(opts, root):
    points = '060901A0'
    env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
           'SDL_RENDER_DRIVER': 'software', 'HOME': str(root), 'CFFIXED_USER_HOME': str(root)}

    def run(binary, parent, path, level, *args, headless=True, arcade=False):
        command = [binary, '--cartridge' if arcade else '--cue', opts.stv_media if arcade else opts.saturn_media,
                   '--settings', path, '--out', parent, '--save', '-']
        if headless:
            command += ['--headless']
        if not arcade:
            command += ['--peek', points]
        else:
            command += ['--peek', '0608DBB8']
        if '--play-replay' not in args:
            command += ['--vblanks', '2100' if not arcade else '3200']
        result = subprocess.run([*command, *args], env=env, cwd=parent,
                                capture_output=True, text=True, timeout=105)
        message = result.stderr + result.stdout
        assert result.returncode == 0, message[-2800:]
        addr = '0608DBB8' if arcade else points
        raw = re.search(rf'^  {addr}: ([0-9A-F]{{8}})', message, re.M)
        assert raw and (int(raw[1], 16) & 255) + 1 == level, (level, message[-2800:])

    variants = [('absent', None, 5), ('unset', '[game]\n', 5),
                ('historical-auto', '[game]\nsaturn_difficulty = 0\n', 5),
                ('invalid', '[game]\nsaturn_difficulty = 9\n', 5),
                ('native-normal', '[game]\nsaturn_difficulty = 4\n', 4),
                ('explicit-8', '[game]\nsaturn_difficulty = 8\n', 8)]

    def cold(case):
        name, contents, level = case
        home = root / name
        home.mkdir()
        path = home / 'settings.ini'
        if contents is not None:
            path.write_text(contents)
        run(opts.saturn, home, path, level, headless=name != 'absent')
        if contents is None:
            assert 'saturn_difficulty = 0' in path.read_text(), 'New profile should retain its default sentinel'
        else:
            assert path.read_text() == contents
        print('PASS Saturn', name, level, flush=True)

    def replay(recorded, source, expected_header):
        folder = root / ('tape-' + expected_header)
        folder.mkdir()
        source_cfg, viewer_cfg = folder / 'source.ini', folder / 'viewer.ini'
        source_cfg.write_text(f'[game]\nscoring_fixes = false\nsaturn_difficulty = {0 if recorded == 5 else recorded}\n')
        viewer = '[game]\nsaturn_difficulty = 8\n'
        viewer_cfg.write_text(viewer)
        tape = folder / 'run.tdr'
        run(source, folder, source_cfg, recorded, '--record-replay', tape)
        raw = tape.read_bytes()
        if expected_header == 'legacy':
            assert raw[4] == 1, raw[:14].hex()
        else:
            assert raw[4] == 5 and raw[11] == recorded, raw[:14].hex()
        run(opts.saturn, folder, viewer_cfg, recorded, '--play-replay', tape)
        assert viewer_cfg.read_text() == viewer
        print('PASS playback', expected_header, recorded, flush=True)

    def arcade():
        path = root / 'arcade.ini'
        path.write_text('[game]\n')
        run(opts.stv, root, path, 4, arcade=True)

    with ThreadPoolExecutor(max_workers=5) as pool:
        jobs = [pool.submit(cold, case) for case in variants]
        jobs.extend([pool.submit(replay, 4, opts.old_saturn, 'legacy'),
                     pool.submit(replay, 4, opts.saturn, 'explicit-4'),
                     pool.submit(replay, 5, opts.saturn, 'default-5'),
                     pool.submit(arcade)])
        for job in jobs:
            job.result()


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('old_saturn', 'saturn', 'saturn_media', 'stv', 'stv_media'):
        p.add_argument(name, type=lambda p: Path(p).resolve(strict=True))
    with TemporaryDirectory(prefix='terra-default-level-') as td:
        verify(p.parse_args(), Path(td))
