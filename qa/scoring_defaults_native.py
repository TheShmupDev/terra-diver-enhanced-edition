"""Cold-boot actual guest engines in an isolated SDL dummy profile, then replay."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('binary', type=lambda p: Path(p).resolve(strict=True))
parser.add_argument('media', type=lambda p: Path(p).resolve(strict=True))
parser.add_argument('--arcade', action='store_true')
opts = parser.parse_args()
with tempfile.TemporaryDirectory(prefix='terra-cold-scoring-') as scratch:
    root = Path(scratch)
    env = {**os.environ, 'SDL_VIDEO_DRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy',
           'SDL_RENDER_DRIVER': 'software', 'HOME': scratch, 'CFFIXED_USER_HOME': scratch}
    media = (['--unified-arcade', '--cartridge', opts.media, '--saturn-data', root/'none.bin']
             if opts.arcade else ['--cue', opts.media])
    ini = root/'settings.ini'
    default_text = '[display]\nvsync = off\n'
    previous_auto = ('[game]\nscoring_fixes = auto\nenhanced_bonus_step = true\n'
                     'enhanced_bonus_cap = true\nenhanced_bomb_stock = true\n')
    fixed_replay = root/'fixed.tdr'
    original_replay = root/'original.tdr'

    def run(expected, *extra):
        args = [opts.binary,*media,'--settings',ini,'--save','-','--out',root,*extra]
        if '--play-replay' not in extra:
            args += ['--vblanks','120']
        game = subprocess.run(args, cwd=root, env=env, capture_output=True, text=True, timeout=45)
        report = game.stderr + game.stdout
        assert game.returncode == 0 and f'Bomb scoring rules: {expected}' in report, report[-4000:]

    run('Original (0)') # no profile yet
    generated = ini.read_text()
    assert 'scoring_fixes = auto' in generated and 'scoring_fixes = false' not in generated
    for profile, expected, options in (
            (default_text, 'Original (0)', ['--record-replay',original_replay]),
            (previous_auto, 'Original (0)', []),
            ('[game]\nscoring_fixes = false\n', 'Original (0)', []),
            ('[game]\nscoring_fixes = true\n', 'Fixed (7)', ['--record-replay',fixed_replay])):
        ini.write_text(profile)
        run(expected, *options)
        assert ini.read_text() == profile
    assert fixed_replay.is_file() and original_replay.is_file()
    ini.write_text(default_text)
    run('Fixed (7)', '--play-replay',fixed_replay)
    assert ini.read_text() == default_text
    fixed = '[game]\nscoring_fixes = true\n'
    ini.write_text(fixed)
    run('Original (0)', '--play-replay',original_replay)
    assert ini.read_text() == fixed
    print(f'PASS cold {opts.binary.name}: missing, unset and historical auto = Original; explicit choices untouched; replay rules override contrary preference.')
