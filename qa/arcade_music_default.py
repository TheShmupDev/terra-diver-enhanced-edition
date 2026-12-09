"""Check ST-V music preference/default and replay parity without any Saturn media."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

FIELDS = 3950
PADS = ('1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,'
        '3000:RIGHT+A,3060:A,3950:')
MUSIC_ONLY = 8


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main(engine, imported_cart, root):
    media = root / 'media' / 'arcade'
    media.mkdir(parents=True)
    for name in ('cartridge.bin', 'firmware.bin', 'cabinet.bin'):
        src = imported_cart if name == 'cartridge.bin' else imported_cart.with_name(name)
        if src.is_file():
            try:
                (media / name).hardlink_to(src)
            except OSError:
                shutil.copyfile(src, media / name)
    assert not (root / 'disc-location.txt').exists()
    assert not (media.parent / 'disc').exists()

    def run(name, setting, tape, play=False):
        folder = root / name
        folder.mkdir()
        config = folder / 'settings.ini'
        base = '[game]\nscoring_fixes = false\narcade_saturn_bullets = false\n'
        if setting is not None:
            base += f'arcade_saturn_music = {str(setting).lower()}\n'
        config.write_text(base)
        command = [engine, '--cartridge', media / 'cartridge.bin', '--unified-arcade',
                   '--headless', '--settings', config, '--save', '-', '--out', folder,
                   '--shot', str(FIELDS), '--peek', '060BDA30:4,06061CA8:16']
        if play:
            command += ['--play-replay', tape]
        else:
            command += ['--vblanks', str(FIELDS),
                        '--input', PADS, '--record-replay', tape]
        result = subprocess.run(command, cwd=folder, capture_output=True, text=True, timeout=100)
        assert result.returncode == 0, result.stderr[-3500:]
        score = re.search(r'^  060BDA30: ([0-9A-F ]+)$', result.stdout+result.stderr, re.MULTILINE)
        assert score and int(score[1].split()[0],16) > 0, result.stderr[-2000:]
        assert config.read_text() == base, f'{name} rewrote the existing preference'
        balance = re.search(r'^  06061CA8: ([0-9A-F ]+)$', result.stdout+result.stderr, re.MULTILINE)
        assert balance, result.stderr[-2000:]
        return score[1],digest(folder/f'shot-{FIELDS}.png'),balance[1]

    tapes=[root / f'{name}.tdr' for name in ['default','on','off']]
    missing, on, off = (run(name, setting, tape)
                        for name,setting,tape in zip(('default','on','off'),(None,True,False),tapes))
    assert missing == on
    assert off[:2] == on[:2] and off[2] != on[2], 'Only cue balance should change'
    for tape, expected in zip(tapes,(MUSIC_ONLY,MUSIC_ONLY,0)):
        data=tape.read_bytes()
        assert data[4]==(3 if expected else 1) and not data[5]&64
        assert (0 if data[4]==1 else data[10])==expected
    assert run('play-old-original',None,tapes[2],True)==off
    assert run('play-saturn-mix',False,tapes[0],True)==on
    print('Arcade-only: unset = On; Off has identical scored frame and a different cue balance; '
          'old v1 and music-only v3 take their mix from the tape, not current preferences.')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('engine','cartridge'):
        parser.add_argument(key,type=lambda p:Path(p).resolve(strict=True))
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as d:
        main(args.engine,args.cartridge,Path(d))
