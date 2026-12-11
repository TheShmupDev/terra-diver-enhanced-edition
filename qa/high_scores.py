"""Enter a first-place score in each edition, interrupt both games and check their cold boots."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time


def enter_initials(first_field):
    # Move one letter right and confirm, three times, to enter BCD.
    taps = ((0, "RIGHT"), (15, "A"), (30, "RIGHT"), (45, "A"), (60, "RIGHT"), (75, "A"))
    return ",".join(f"{first_field + offset}:{button},{first_field + offset + 4}:"
                    for offset, button in taps)


def play(command, buttons, writes, folder, env):
    folder.mkdir()
    marker = folder / "shot-8000.png"
    with (folder / "play.log").open("wb") as log:
        # Seed only P1's current score and spare lives. The game handles death,
        # qualification, name entry, ranking and the backup-memory writes.
        proc = subprocess.Popen([*command, "--input", buttons, "--write", writes,
                                 "--shot", "8000", "--out", "."], cwd=folder,
                                env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 180
            while not marker.exists():
                if proc.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError((folder / "play.log").read_text(errors="replace")[-1800:])
                time.sleep(0.05)
        finally:
            # Bypass the shutdown flush. Committed rankings should already be on disk.
            proc.kill()
            proc.wait()


def check(command, table, hud, expected_score, folder, env):
    folder.mkdir()
    result = subprocess.run([*command, "--vblanks", "2600", "--peek", f"{table}:4,{hud}:1",
                             "--out", "."], cwd=folder, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=120, check=True)

    def peek(address):
        match = re.search(rf"^  {address}: ([0-9A-F ]+)$", result.stdout, re.MULTILINE)
        if not match:
            raise RuntimeError(result.stdout[-1800:])
        return bytes.fromhex(match[1])

    row = peek(table)
    score = int.from_bytes(row[4:8], "big")
    if (score != expected_score or row[10:13] != b"BCD"
            or int.from_bytes(peek(hud), "big") != score):
        raise AssertionError(f"Expected BCD {expected_score:,} on cold boot.\n{result.stdout[-1800:]}")
    print(f"{folder.name}: BCD {score:,} restored in first place and on the HUD.")


def verify(saturn, cue, arcade, cartridge):
    options = ["--headless", "--settings", "-", "--clock", "1997-01-28T12:00:00"]
    saturn = [saturn, "--cue", cue, *options]
    arcade = [arcade, "--cartridge", cartridge, *options]
    with tempfile.TemporaryDirectory() as scratch:
        root = Path(scratch)
        # Use the normal, edition-specific save locations in a disposable user profile.
        env = dict(os.environ, HOME=scratch, APPDATA=scratch, XDG_DATA_HOME=scratch)
        play([*saturn, "--fast-drive"], "1450:START,1460:,1670:START,1680:,1850:A,1860:,"
             "2050:A,2060:,2290:A,2300:," + enter_initials(6450),
             f"3250:060C55B4={8_888_000:08X},3250:060C55AC=00", root / "saturn-play", env)
        play(arcade, "1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,"
             "3000:RIGHT+A,3060:A,3250:LEFT+A,3290:," + enter_initials(6250),
             f"3350:060BDA30={7_777_000:08X},3350:060BDA28=00", root / "arcade-play", env)
        # Restart from different working directories after both editions have saved.
        # Saturn keeps ten 16-byte rows per difficulty. The default is level 5,
        # one table past the disc's level 4 rankings at 06090408.
        check(saturn, "060904A8", "060C55BC", 8_895_000, root / "Saturn", env)
        check(arcade, "0608DC30", "060BDA38", 7_778_000, root / "ST-V", env)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("saturn_binary", "cue", "arcade_binary", "cartridge"):
        cli.add_argument(name, type=lambda arg: Path(arg).resolve(strict=True))
    args = cli.parse_args()
    verify(args.saturn_binary, args.cue, args.arcade_binary, args.cartridge)
