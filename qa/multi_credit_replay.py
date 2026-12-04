"""Record three Enhanced credits in one process and measure each on independent playback."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "online"))
from gameplay import single_credit_score

# Toryu, Shiden, then Hoga from the rankings after a two-ship attract demo.
PADS = ("1950:X,1960:,2050:START,2060:,2300:A,2310:,2770:A,5200:,"
        "6900:X,6910:,6960:START,6970:,7090:RIGHT,7100:,7170:A,7180:,7590:A,10100:,"
        "14000:X,14010:,14100:START,14110:,14200:RIGHT,14210:,14230:RIGHT,14240:,"
        "14310:A,14320:,14710:A,17400:")
SEGMENTS = ((3000, 5000), (7800, 9800), (15000, 17000))
ENDS = (6600, 11450, 18900)
RANGES = ("FFFFFE12:2,0608DA80:2,0608DB98:4,060BDA30:4,060BD9A8:4,060BD9F6:2,"
          "060C1076:2,060BD9A1:1,060BD9C0:2,060BDA28:1,0608DBB8:4")


def check(engine, cartridge):
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        tape = root / "session.tdr"
        settings = root / "fast.ini"
        settings.write_text("[game]\nenhanced_no_slowdown=true\n")
        fields = [field for pair in SEGMENTS for field in pair]
        command = [engine, "--headless", "--enhanced", "--cartridge", cartridge, "--save", "-",
                   "--shot", ",".join(map(str, fields))]
        for action in ("record", "play"):
            folder = root / action
            folder.mkdir()
            options = (["--settings", settings, "--input", PADS, "--vblanks", str(ENDS[-1])] if action == "record"
                       else ["--settings", "-", "--progress", folder / "credit.trace", "--progress-keep", RANGES])
            with (folder / "engine.log").open("wb") as log:
                subprocess.run([*command, "--out", folder, f"--{action}-replay", tape, *options], cwd=folder,
                               stdout=log, stderr=log, timeout=240, check=True)
            if action == "record":
                # File timestamps give wall time for identical field counts inside each credit.
                seconds = [(os.stat(folder / f"shot-{end}.png").st_mtime_ns -
                            os.stat(folder / f"shot-{start}.png").st_mtime_ns) / 1e9 for start, end in SEGMENTS]
                print("Wall seconds per 2,000 gameplay fields:", *(round(t, 2) for t in seconds), flush=True)
        data = tape.read_bytes()
        assert data[5] & 32 and data[5] & 128
        for field in fields:
            name = f"shot-{field}.png"
            assert (root / "record" / name).read_bytes() == (root / "play" / name).read_bytes(), name
        trace = (root / "play/credit.trace").read_text().splitlines()
        for ship, (end, points) in enumerate(zip(ENDS, (6000, 7000, 4000)), 1):
            observed = single_credit_score(data, (row for row in trace if int(row.split()[0]) <= end), end, True)
            assert observed == (points, ship, 4, 1), (end, observed)
            print(f"Ship {ship}: {points:,} points, exact playback pictures, difficulty 4.", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("engine", "cartridge"):
        parser.add_argument(name, type=lambda s: Path(s).resolve(strict=True))
    args = parser.parse_args()
    check(args.engine, args.cartridge)
