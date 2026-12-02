"""Build the virtual SDL input fixture for desktop game tests."""
import shlex
import shutil
import subprocess
import sys
from pathlib import Path


def build_pad(work):
    lib = work / ('pad.dylib' if sys.platform == 'darwin' else 'pad.so')
    flags = []
    if shutil.which('pkg-config'):
        flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
    if sys.platform == 'darwin':
        # Resolve SDL against the game, including builds with their own bundled library.
        flags += ['-dynamiclib', '-undefined', 'dynamic_lookup']
    else:
        flags += ['-shared', '-lSDL3', '-ldl']
        if shutil.which('pkg-config'):
            flags += shlex.split(subprocess.check_output(['pkg-config', '--libs-only-L', 'sdl3'], text=True))
    subprocess.run(['cc', '-fPIC', Path(__file__).with_name('controls_pad.c'), '-o', lib, *flags], check=True)
    return lib
