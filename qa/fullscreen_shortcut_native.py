"""Native SDL dummy game surfaces; model exclusive scanout or verify its rejection."""
import argparse
from pathlib import Path
import os
import re
import shlex
import subprocess
import tempfile
import time

ENTER, ESC, UP, KP_ENTER = 40, 41, 82, 88


def check(binary, media, arcade, work, initial, no_exclusive):
    settings, log, fifo = (work / name for name in ('settings.ini', 'game.log', 'keys'))
    settings.write_text('[display]\nvsync = off\nwindow_size = custom:865x575\n'
                        f"fullscreen = {'true' if initial else 'false'}\n"
                        f"exclusive_fullscreen = {'true' if initial == 2 else 'false'}\n")
    original = settings.read_bytes()
    os.mkfifo(fifo)
    flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
    probe = work / 'fullscreen.dylib'
    subprocess.run(['cc','-dynamiclib','-undefined','dynamic_lookup',*flags,
                    Path(__file__).with_name('fullscreen_shortcut_probe.c'),'-o',probe],check=True)
    args = (['--unified-arcade','--cartridge',media,'--input',
             '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:A']
            if arcade else ['--cue',media,'--fast-drive','--input',
                           '@'+str(Path(__file__).with_name('stage1.input').resolve())])
    env = {**os.environ,'HOME':str(work),'CFFIXED_USER_HOME':str(work),'SDL_VIDEO_DRIVER':'dummy',
           'SDL_AUDIO_DRIVER':'dummy','SDL_RENDER_DRIVER':'software','TERRA_ALT_ENTER_FIFO':str(fifo),
           'DYLD_INSERT_LIBRARIES':str(probe)}
    if not no_exclusive: env['TERRA_QA_EXCLUSIVE']='1'
    with fifo.open('r+b',buffering=0) as pad, log.open('wb') as file:
        # Pin the return command so the Switch Edition row is present regardless
        # of which games are installed alongside the binary under test.
        game = subprocess.Popen([binary,*args,'--settings',settings,'--save','-',
            '--clock','1997-01-28T12:00:00','--resume','3600','--out',work,
            '--return-game',binary,*args,'--settings',settings,'--save','-'],
            cwd=work,env=env,stderr=file,stdout=file)

        def command(code,k,mod=0): pad.write(bytes([ord(code),k,mod]))
        def press(k): command('d',k); command('u',k)
        def combo(k): command('d',k,1); command('u',k)
        def displays():
            return re.findall(r'QA display ([012]) (\d+x\d+) field=(\d+)',log.read_text(errors='replace'))
        def foreground():
            return re.findall(r'QA foreground ([012])',log.read_text(errors='replace'))
        def wait(predicate, description, seconds=12):
            until=time.monotonic()+seconds
            while not predicate():
                if game.poll() is not None or time.monotonic()>until:
                    raise AssertionError(f'{description}\n{log.read_text(errors="replace")[-4200:]}')
                time.sleep(.04)
        try:
            wait(lambda: 'resumed at VBlank' in log.read_text(errors='replace')
                 and displays() and displays()[-1][0]==str(initial),'expected cold mode',75)
            original_geometry=displays()[-1][1]
            assert foreground()==[str(initial)], 'expected one foreground request in the final startup mode'
            if not initial: assert original_geometry=='865x575'
            press(ESC); time.sleep(.2)
            if no_exclusive:
                combo(ENTER)
                wait(lambda: 'Window mode Full screen unavailable' in log.read_text(errors='replace'),
                     'real native unsupported-mode failure')
                assert displays()[-1][0]==str(initial) and displays()[-1][1]==original_geometry
            elif initial==2:
                combo(ENTER)
                wait(lambda: displays()[-1][0]=='0','cold fullscreen exits to Windowed')
            else:
                n=len(displays())
                command('d',ENTER,1)
                wait(lambda: displays()[-1][0]=='2','Alt+Enter entered modeled exclusive')
                field=displays()[-1][2]
                command('r',ENTER,1)
                command('r',ENTER,0)  # Alt released before Enter, still suppressed.
                command('u',ENTER)
                time.sleep(.3)
                assert len(displays())==n+1
                combo(KP_ENTER)
                wait(lambda: displays()[-1][0]==str(initial),'restored previous mode')
                assert displays()[-1][1]==original_geometry
                assert displays()[-1][2]==field, 'shortcut resumed the paused game'
            assert settings.read_bytes()==original, 'temporary shortcut changed saved display settings'
            press(ESC)
            time.sleep(.3)
            assert settings.read_bytes()==original
            assert foreground()==[str(initial)], 'normal mode changes or resume reclaimed focus'
            for key in (ESC, UP, UP, UP, ENTER):  # Wrap past Quit and Switch Edition to Restart.
                press(key)
                time.sleep(.09)
            wait(lambda: len(foreground())>=2, 'restart did not bring the new game window forward')
            assert foreground()==[str(initial)]*2, 'restart must restore the saved mode before raising'
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(timeout=10)
    print(binary.name, f'initial mode {initial}: launch and restart focus, exclusive shortcut and saved settings verified')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path)
    p.add_argument('media',type=Path)
    p.add_argument('--arcade',action='store_true')
    p.add_argument('--no-exclusive',action='store_true')
    p.add_argument('--initial',type=int,choices=(0,1,2),required=True)
    a=p.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-alt-enter-') as tmp:
        check(a.binary.resolve(),a.media.resolve(),a.arcade,Path(tmp),a.initial,a.no_exclusive)
