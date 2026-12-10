"""Validate launcher preferences in the original menus and persistent guest edits."""
import argparse
from configparser import ConfigParser
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from option_persistence import game, saturn


def check(root, engine, media, arcade, change):
    label = ("arcade" if arcade else "saturn") + ("-native" if change else "-control")
    folder = root / label
    folder.mkdir()
    before_arcade, before_saturn = 5, 7
    levels = f"arcade_difficulty = {before_arcade}\nsaturn_difficulty = {before_saturn}\n"
    ini = folder / "settings.ini"
    ini.write_text(f"[game]\n{levels}arcade_quick_boot = false\n[display]\nscale = 1\n")
    args = [engine, "--cartridge" if arcade else "--cue", media,
            "--settings", ini, "--save", "profile", "--clock", "1997-01-28T11:59:48"]
    if arcade:
        events, sample, _ = game(change)
        fields = 4200 if change else sample + 20
        trace_sections = "0608DA80:2,0608DBE8:1,0608DBB8:4"
    else:
        events, sample, _ = saturn("RIGHT" if change else None)
        fields = 2200 if change else sample + 20
        trace_sections = "0608FFB8:2,060901A3:1"
    trace = folder / "trace"
    env = {**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy"}
    result = subprocess.run([*args, "--input", ",".join(events), "--progress", trace, "--progress-keep", trace_sections,
                             "--vblanks", str(fields)], cwd=folder, capture_output=True, env=env, text=True, timeout=180)
    assert result.returncode == 0, result.stderr[-1600:]
    snapshots = [[int(field, 16 if i else 10) for i, field in enumerate(line.split())]
                 for line in trace.read_text().splitlines()]
    # The original options screen itself, not just the in-game pause value.
    options_scene = 0x09 if arcade else 0x10
    records = [row for row in snapshots if row[1] >> 8 == options_scene]
    assert records, (label, "did not reach native menu")
    read = (lambda row: (row[2] >> 5) + 1) if arcade else (lambda row: row[2] + 1)
    initial = before_arcade if arcade else before_saturn
    assert any(read(row) == initial for row in records), (label, records)
    if change:
        assert any(read(row) == initial + 1 for row in records), (label, records)
    settings = ConfigParser()
    settings.read(ini)
    assert settings.getint("game", "arcade_difficulty") == before_arcade + int(arcade and change), ini.read_text()
    assert settings.getint("game", "saturn_difficulty") == before_saturn + int(not arcade and change), ini.read_text()
    print(label, "native display and launcher settings match.", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("arcade", "cartridge", "saturn", "cue"):
        parser.add_argument(option, type=lambda p: Path(p).resolve(strict=True))
    args = parser.parse_args()
    with TemporaryDirectory() as temp, ThreadPoolExecutor() as pool:
        root = Path(temp)
        cases = [(args.arcade, args.cartridge, True, change) for change in (False, True)]
        cases += [(args.saturn, args.cue, False, change) for change in (False, True)]
        for test in [pool.submit(check, root, *case) for case in cases]:
            test.result()
