"""Actual Arcade/Saturn SDL software games; simulate focus with an offscreen probe."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, DOWN, F11 = 41, 40, 81, 68


def check(binary, media, arcade, work):
    fifo, context, settings, log = (work / s for s in ('keys','context','settings.ini','game.log'))
    os.mkfifo(fifo)
    settings.write_text('[display]\nvsync = off\nfullscreen = true\nexclusive_fullscreen = false\n')
    flags = shlex.split(subprocess.check_output(['pkg-config','--cflags','sdl3'],text=True))
    probe = work/'cursor.dylib'
    subprocess.run(['cc','-dynamiclib','-undefined','dynamic_lookup',*flags,
        Path(__file__).with_name('fullscreen_cursor_probe.c'),'-o',probe],check=True)
    game_args = (['--unified-arcade','--cartridge',media,'--input',
                  '1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:A']
                 if arcade else ['--cue',media,'--fast-drive','--input',
                    '@'+str(Path(__file__).with_name('stage1.input').resolve())])
    env = {**os.environ,'HOME':str(work),'CFFIXED_USER_HOME':str(work),
           'SDL_VIDEO_DRIVER':'dummy','SDL_AUDIO_DRIVER':'dummy','SDL_RENDER_DRIVER':'software',
           'TERRA_QA_CONTROLLERS':str(fifo),'TERRA_QA_CURSOR_CONTEXT':str(context),
           'DYLD_INSERT_LIBRARIES':f'{build_pad(work)}:{probe}'}
    with fifo.open('r+b',buffering=0) as pad, log.open('wb') as file:
        def key(*codes):
            for k in codes:
                pad.write(bytes([ord('k'),0,k]))
                time.sleep(.10)

        def logs(): return log.read_text(errors='replace')

        def wait(condition, desc, seconds=12):
            deadline=time.monotonic()+seconds
            while not condition():
                if time.monotonic()>deadline or game.poll() is not None:
                    raise AssertionError(f'{desc}\n{logs()[-3400:]}')
                time.sleep(.04)

        def count(state): return logs().count(f'QA cursor {state}')

        game = subprocess.Popen([binary,*game_args,'--settings',settings,'--save','-',
            '--clock','1997-01-28T12:00:00','--resume','3600','--out',work],
            cwd=work,env=env,stderr=file,stdout=file)
        try:
            wait(lambda: 'resumed at VBlank' in logs() and count('hidden')==1,'hide from fullscreen launch',75)
            boot = logs()
            assert boot.index('QA cursor hidden') < boot.index('boot:'), boot
            assert count('restored') == 0  # Title/attract has no pointer-driven menu.
            def marker(ch):
                context.write_text(ch)
                time.sleep(.19)
                context.unlink()
                time.sleep(.15)

            key(ESC)
            for source in ('s', 'w', 'o', 't'):
                marker(source)
                assert count('restored') == 0, (source, logs()[-1800:])
            marker('x')
            wait(lambda: count('restored')==1,'reveal after genuine in-window motion')
            key(*([DOWN]*4),ENTER,DOWN,ENTER)
            assert count('hidden')==1  # Nested menu and keyboard keep the latch.
            key(ESC,ESC,ESC)
            wait(lambda: count('hidden')==2,'hide when closing the pause')
            key(ESC)
            assert count('restored')==1  # A new pause resets the latch.
            marker('x')
            wait(lambda: count('restored')==2,'reveal in a new pause')
            key(ENTER)
            wait(lambda: count('hidden')==3,'resume with keyboard activation')
            pad.write(bytes([ord('+'),0,0])); time.sleep(.35)
            def controller(button):
                pad.write(bytes([ord('b'),0,button])); time.sleep(.15)
                pad.write(bytes([ord('u'),0,button])); time.sleep(.15)
            controller(4)
            assert count('restored')==2, 'controller pause must not reveal the cursor'
            marker('x')
            wait(lambda: count('restored')==3,'mouse reveals after controller pause')
            controller(0)
            wait(lambda: count('hidden')==4,'controller resume')
            for i,ch in enumerate(('f','m','l'),start=4):
                context.write_text(ch)
                wait(lambda: count('restored')==i,'restore on simulated focus/minimize/mouse-leave')
                context.unlink()
                wait(lambda: count('hidden')==i+1,'hide after returning')
            key(F11)
            wait(lambda: count('restored')==7 and 'fullscreen = false' in settings.read_text(),'restore leaving fullscreen')
            key(ESC)
            wait(lambda: count('hidden')==8,'hide while opening windowed pause')
            marker('x')
            wait(lambda: count('restored')==8,'windowed cursor reveals on motion')
            key(ESC)
            assert count('hidden')==8  # Ordinary windowed play has no hide policy.
            key(ESC)
            wait(lambda: count('hidden')==9,'next windowed pause is hidden again')
            key(ESC)
            wait(lambda: count('restored')==9,'closing windowed pause restores OS cursor behavior')
            key(F11)
            wait(lambda: count('hidden')==10,'hide on reenter')
            controller(4)
            marker('x')
            wait(lambda: count('restored') == 10, 'reveal with pause open')
            controller(12)  # D-pad down, without leaving the pause.
            wait(lambda: count('hidden') == 11, 'controller navigation re-hides the pointer')
            for source in ('s', 'w', 'o', 't'):
                marker(source)
                assert count('restored') == 10
            marker('x')
            wait(lambda: count('restored') == 11, 'physical motion wins again')
            pad.write(bytes([ord('v'), 0, 12]))  # Neutral stick jitter.
            time.sleep(.18)
            assert count('hidden') == 11
            pad.write(bytes([ord('v'), 0, 120]))
            wait(lambda: count('hidden') == 12, 'deliberate stick tilt hides cursor')
            marker('x')
            wait(lambda: count('restored') == 12, 'mouse takes over during a hold')
            pad.write(bytes([ord('v'), 0, 119]))  # Same tilt, no fresh controller intent.
            time.sleep(.42)
            pad.write(bytes([ord('v'), 0, 0]))
            assert count('hidden') == 12
            key(ESC)
            wait(lambda: count('hidden') == 13, 'return to fullscreen play')
            context.write_text('q')
            game.wait(timeout=12)
            assert game.returncode==0 and count('restored')==13, logs()[-3400:]
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(timeout=10)
    print(binary.name,'cursor hides before fullscreen guest boot; pause, focus, minimize, windowed and exit validated')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path)
    parser.add_argument('media',type=Path)
    parser.add_argument('--arcade',action='store_true')
    arg=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-cursor-') as tmp:
        check(arg.binary.resolve(),arg.media.resolve(),arg.arcade,Path(tmp))
