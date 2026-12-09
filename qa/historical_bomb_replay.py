"""Compare an archived partial-rules tape through old/new native replay entry points."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("old", type=lambda value: Path(value).resolve(strict=True))
parser.add_argument("new", type=lambda value: Path(value).resolve(strict=True))
parser.add_argument("media", type=lambda value: Path(value).resolve(strict=True))
args = parser.parse_args()
old, new, media = args.old, args.new, args.media
changes='1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:RIGHT+A,3060:A'
with tempfile.TemporaryDirectory(prefix='terra-historical-bombs-') as d:
    root=Path(d)
    cfg=root/'legacy.ini'
    cfg.write_text('[game]\nscoring_fixes = true\nenhanced_bonus_step = false\nenhanced_bonus_cap = true\nenhanced_bomb_stock = true\n')
    tape=root/'legacy.tdr'
    cmd=[old,'--headless','--cartridge',media,'--enhanced','--settings',cfg,'--save','-','--input',changes,
         '--record-replay',tape,'--vblanks','6000','--out',root]
    sp=subprocess.run(cmd,cwd=root,capture_output=True,text=True,timeout=90)
    assert sp.returncode==0,sp.stderr[-1500:]
    b=tape.read_bytes()
    assert b[4]==2 and b[10]&7==6,(b[4],b[10])
    results=[]
    for i,(engine,setting) in enumerate([(old,False),(new,False),(new,True)]):
        target=root/str(i); target.mkdir()
        cfg.write_text(f'[game]\nscoring_fixes = {str(setting).lower()}\n')
        cmd=[engine,'--headless','--cartridge',media,'--enhanced','--settings',cfg,'--save','-',
             '--play-replay',tape,'--out',target,'--shot','6000','--peek','060BDA30:4']
        sp=subprocess.run(cmd,cwd=target,capture_output=True,text=True,timeout=90)
        assert sp.returncode==0,sp.stderr[-1500:]
        if engine==new: assert 'Bomb scoring rules: Legacy replay (partial) (6)' in sp.stderr,sp.stderr[-2400:]
        score=re.search(r'^  060BDA30: (.+)$',sp.stderr+'\n'+sp.stdout,re.M)
        assert score,sp.stderr[-2500:]
        results.append((score[1],(target/'shot-6000.png').read_bytes()))
    assert results[0]==results[1]==results[2]
    print('Historical Arcade mask 6 verified exact 6000-field frame and score across contrary settings')
