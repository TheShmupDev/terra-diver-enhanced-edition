"""Exercise the real pause choice and prove it does not change scoring until restart."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, LEFT, DOWN, R = 41, 40, 79, 80, 81, 21


def check(binary, media, arcade, root):
    copy = build_pad(root)
    for old_profile in (False, True):
        work = root / ('legacy' if old_profile else 'fresh')
        work.mkdir()
        fifo, log, settings = (work / key for key in ('keys', 'game.log', 'settings.ini'))
        os.mkfifo(fifo)
        ini = '[display]\nvsync = off\n'
        if old_profile:
            ini += '[game]\nenhanced_bonus_step = false\nenhanced_bonus_cap = true\n'
        settings.write_text(ini)
        old, new = ('Original (0)', 'Fixed (7)') if old_profile else ('Fixed (7)', 'Original (0)')
        flag = 'true' if old_profile else 'false'
        env = {**os.environ,'SDL_VIDEO_DRIVER':'dummy','SDL_AUDIO_DRIVER':'dummy','SDL_RENDER_DRIVER':'software',
               'TERRA_QA_CONTROLLERS':str(fifo),
               'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD':str(copy),
               'HOME':str(work),'CFFIXED_USER_HOME':str(work)}
        media_args = ['--unified-arcade','--cartridge',media,'--saturn-data',work/'no-optional-track.bin'] if arcade else ['--cue',media,'--fast-drive']
        command = [binary,*media_args,'--settings',settings,'--save',work/'backup','--out',work,
                   '--resume','1950','--input','1:']
        with fifo.open('r+b',buffering=0) as pad, log.open('wb') as out, subprocess.Popen(
                command,cwd=work,env=env,stderr=out,stdout=out) as game:
            def press(*buttons):
                for key in buttons:
                    pad.write(bytes([ord('k'),0,key]))
                    time.sleep(.12)
            def status():
                return log.read_text(errors='replace')
            def wait_for(condition,detail,timeout=18):
                until=time.monotonic()+timeout
                while not condition():
                    if game.poll() is not None or time.monotonic()>until:
                        raise AssertionError(f'{detail}:\n{status()[-1800:]}')
                    time.sleep(.04)
            try:
                wait_for(lambda:'resumed at VBlank' in status(),'native startup',75)
                assert f'Bomb scoring rules: {old}' in status()
                press(ESC,*([DOWN]*5),ENTER,*([DOWN]*(1 if arcade else 2)))
                assert settings.read_text()==ini # No write for opening the game page.
                press(RIGHT if old_profile else LEFT)
                wait_for(lambda:f'scoring_fixes = {flag}' in settings.read_text(),'serialized aggregate')
                if old_profile:
                    assert 'enhanced_bonus_step = false' in settings.read_text()
                assert status().count('Bomb scoring rules:')==1 and f'Bomb scoring rules: {new}' not in status()
                press(R) # Existing pause menu Restart to apply.
                wait_for(lambda:f'Bomb scoring rules: {new}' in status(),'applied only after restart')
            finally:
                if game.poll() is None:
                    game.terminate()
                    game.wait(timeout=10)
    print(binary.name,'aggregate scoring: legacy/fresh, no write on open, no mid-credit change, existing restart passed')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary',type=Path)
    cli.add_argument('media',type=Path)
    cli.add_argument('--arcade',action='store_true')
    args=cli.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-aggregate-score-') as temp:
        check(args.binary.resolve(),args.media.resolve(),args.arcade,Path(temp))
