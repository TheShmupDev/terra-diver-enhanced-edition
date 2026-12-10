"""Rebuild the embedded launcher subset from the pinned, licensed Noto Sans JP source.

Pass the original NotoSansCJKjp-Regular.otf path. Requires fontTools.
"""
from pathlib import Path
from fontTools import subset
from fontTools.ttLib import TTFont
import sys
root = Path(__file__).resolve().parents[1]
source = Path(sys.argv[1])
font = TTFont(source, recalcTimestamp=False)
localized = {ord(c) for p in (root / "setup").glob("*.cpp") for c in p.read_text() if ord(c) > 0x3000}
common = set()
for first in range(0x81, 0x99):
    for second in range(0x40, 0xfd):
        try:
            c = bytes([first, second]).decode("shift_jis")
        except UnicodeDecodeError:
            continue
        if ord(c) >= 0x3000:
            common.add(ord(c))
options = subset.Options()
options.name_IDs = ['*']
options.name_legacy = True
s = subset.Subsetter(options=options)
s.populate(unicodes=localized | common)
s.subset(font)
names = {1: "Terra Launcher Japanese", 2: "Regular", 3: "Terra Launcher Japanese Regular 1.0",
         4: "Terra Launcher Japanese Regular", 6: "TerraLauncherJapanese-Regular",
         16: "Terra Launcher Japanese", 17: "Regular"}
for entry in font["name"].names:
    if entry.nameID in names:
        entry.string = names[entry.nameID]
cff = font["CFF "].cff
cff.fontNames = ["TerraLauncherJapanese-Regular"]
f = cff.topDictIndex[0]
f.FullName = "Terra Launcher Japanese Regular"
f.FamilyName = "Terra Launcher Japanese"
out = root / "setup/launcher-jp.otf"
font.save(out)
missing = localized - TTFont(out).getBestCmap().keys()
assert not missing, sorted(missing)
print(f"{len(localized)} Japanese UI code points covered; {len(TTFont(out).getBestCmap())} total; {out.stat().st_size} bytes")
