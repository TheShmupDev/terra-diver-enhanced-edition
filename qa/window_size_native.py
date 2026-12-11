"""Exercise actual pause Window Size and manual Custom in native dummy SDL."""
import argparse
import configparser
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, LEFT, DOWN, UP, F11 = 41, 40, 79, 80, 81, 82, 68


def check(binary, media, arcade, work):
    fifo = work / 'keys'
    os.mkfifo(fifo)
    ini, log, drag = (work / name for name in ('settings.ini', 'game.log', 'drag'))
    ini.write_text('[display]\nvsync = off\nscale = 2\nfullscreen = false\n')
    flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
    probe = work / 'window.dylib'
    subprocess.run(['cc','-dynamiclib','-undefined','dynamic_lookup',*flags,
                    Path(__file__).with_name('window_size_probe.c'),'-o',probe],check=True)
    env = {**os.environ,'SDL_VIDEO_DRIVER':'dummy','SDL_AUDIO_DRIVER':'dummy','SDL_RENDER_DRIVER':'software',
           'TERRA_QA_CONTROLLERS':str(fifo),'TERRA_QA_WINDOW_RESIZE':str(drag),'TERRA_QA_WINDOW_WORK':'1920x1040',
           'TERRA_QA_WINDOW_DPI':'2.25','HOME':str(work),'CFFIXED_USER_HOME':str(work),
           'DYLD_INSERT_LIBRARIES':f'{build_pad(work)}:{probe}'}
    args = ['--unified-arcade','--cartridge',media] if arcade else ['--cue',media,'--fast-drive']
    args = [binary,*args,'--settings',ini,'--save',work/'backup','--out',work,'--resume','1950','--input','1:']
    with fifo.open('r+b',buffering=0) as pad:
        def press(*buttons):
            for key in buttons:
                pad.write(bytes([ord('k'),0,key]))
                time.sleep(.095)

        def read(key):
            config=configparser.ConfigParser()
            config.read(ini)
            return config.get('display',key,fallback='')

        def logs():
            return log.read_text(errors='replace')

        def wait_for(condition,message,timeout=12):
            end=time.monotonic()+timeout
            while not condition():
                if game.poll() is not None or time.monotonic()>end:
                    raise AssertionError(f'{message}:\n{logs()[-2400:]}')
                time.sleep(.04)

        with log.open('wb') as out:
            game = subprocess.Popen(args,cwd=work,env=env,stderr=out,stdout=out)
            try:
                wait_for(lambda:'resumed at VBlank' in logs(),'startup',75)
                assert 'QA create 640x480' in logs() and not read('window_size')
                press(ESC,*([DOWN]*4),ENTER,DOWN,ENTER,DOWN,ENTER)
                press(RIGHT,ENTER) # 9x is larger than the active display and must be disabled.
                time.sleep(.25)
                assert 'QA request' not in logs() and not read('window_size')
                press(LEFT,DOWN,ENTER) # 3x is 960x720, in logical SDL units despite DPI=2.25.
                wait_for(lambda:read('window_size')=='3x','3x persist')
                assert 'QA request 960x720' in logs() and 'QA fullscreen' not in logs()
                time.sleep(.45)
                temp=work/'drag.new'
                temp.write_text('865x575')
                temp.replace(drag)
                wait_for(lambda:read('window_size')=='custom:865x575','debounced manual geometry')
                assert 'QA drag 865x575' in logs()
                press(ESC,UP,F11)
                wait_for(lambda:read('fullscreen')=='true','borderless entry')
                assert 'QA fullscreen 1' in logs()
                old_count=logs().count('QA request')
                press(DOWN,DOWN,RIGHT) # Fullscreen resolution follows Window, then Picture size.
                wait_for(lambda:read('picture_scale')=='integer-4x3','no Window size row while fullscreen')
                assert logs().count('QA request')==old_count and 'QA exclusive 1' not in logs()
                press(F11)
                wait_for(lambda:read('fullscreen')=='false','windowed return')
                assert read('window_size')=='custom:865x575'
                press(UP,ENTER) # In Windowed the row after Window Mode is Window Size again.
                press(ENTER) # confirm the unmodified Custom entry.
                assert read('window_size')=='custom:865x575'
            finally:
                if game.poll() is None:
                    game.terminate()
                    game.wait(timeout=10)

        ini.write_text('[display]\nvsync = off\nscale = 3\nwindow_size = 10x\n')
        with log.open('wb') as out:
            game = subprocess.Popen(args,cwd=work,env={**env,'TERRA_QA_WINDOW_WORK':'640x480'},
                                    stderr=out,stdout=out)
            try:
                wait_for(lambda:'resumed at VBlank' in logs(),'safe small-display startup',75)
                assert 'QA create 320x240' in logs(),logs()
                assert read('window_size')=='10x' and 'QA request 3200x2400' not in logs()
            finally:
                if game.poll() is None:
                    game.terminate()
                    game.wait(timeout=10)
    print(binary.name,'native window client size, manual Custom, fullscreen isolation and monitor fallback passed')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary',type=Path)
    cli.add_argument('media',type=Path)
    cli.add_argument('--arcade',action='store_true')
    opts=cli.parse_args()
    with tempfile.TemporaryDirectory(prefix='terra-window-size-') as temp:
        check(opts.binary.resolve(),opts.media.resolve(),opts.arcade,Path(temp))
