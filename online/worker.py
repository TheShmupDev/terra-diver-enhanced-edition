"""Play queued runs against the operator's private game files and submit the observed score."""
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time
from urllib.request import Request, urlopen

BASE = os.environ.get("REPLAY_SERVER", "https://shmupdev.com")
MEDIA = Path(os.environ.get("REPLAY_MEDIA", "/media/game"))
BIN = Path(os.environ.get("REPLAY_BIN", "/opt/engines"))
MAX_BYTES = 14 + 9 * (6 * 60 * 60 * 60 + 1)


def post(path, data=b""):
    request = Request(BASE + path, data=data, headers={
        "Authorization": "Bearer " + os.environ["REPLAY_WORKER_TOKEN"],
        "Content-Type": "application/octet-stream"})
    with urlopen(request, timeout=30) as response:
        return response.read(1024)


def verify(job, data, work):
    if len(data) > MAX_BYTES or hashlib.sha256(data).hexdigest()[:32] != job["id"]:
        raise ValueError("Downloaded replay differs from job")
    arcade, oubu = job["flags"] & 1, job["flags"] & 2
    # Cabinet service/test switches can change difficulty and scoring. Such
    # sessions can still be shared. Exclude them from competitive rankings.
    if arcade and any(pad & 0x88 for _, pad, _, _ in struct.iter_unpack("<IHHB", data[10:-4])):
        return 0
    if not any(pad & 0x800 for _, pad, _, _ in struct.iter_unpack("<IHHB", data[10:-4])):
        return 0
    tape, trace = work / "run.tdr", work / "score.trace"
    tape.write_bytes(data)
    media = MEDIA / ("stv/cartridge.bin" if arcade else "saturn-oubu/game.cue" if oubu else "disc/game.cue")
    command = [BIN / ("TerraDiverSTV" if arcade else "TerraDiver"), "--cartridge" if arcade else "--cue", media]
    if oubu:
        command.append("--oubu")
        if not arcade:
            command.extend(["--cheat", (media.parent / "tables.txt").read_text().strip()])
    keep = "060BDA30:4,0608DA80:2,060BD9A8:4" if arcade else "060C55B4:4,0608FFB8:2,060C552C:4"
    with (work / "engine.log").open("wb") as log:
        subprocess.run([*command, "--headless", "--settings", "-", "--play-replay", tape,
                        "--progress", trace, "--progress-keep", keep, "--out", work],
                       stdout=log, stderr=subprocess.STDOUT, cwd=work, check=True, timeout=3*3600)
    best = 0
    if trace.exists():
        with trace.open() as rows:
            for line in rows:
                _, score, scene, tick = line.split()
                if scene == "0602" and int(tick, 16):
                    best = max(best, int(score, 16))
    return best


def once():
    raw = post("/worker/next")
    if not raw:
        return False
    job = json.loads(raw)
    if not all(re.fullmatch("[0-9a-f]{32}", job[k]) for k in ("id", "lease")):
        raise ValueError("Unexpected job identifier")
    with urlopen(BASE + "/r/" + job["id"] + ".tdr", timeout=60) as response:
        data = response.read(MAX_BYTES + 1)
    try:
        with tempfile.TemporaryDirectory() as folder:
            score = verify(job, data, Path(folder))
        result = str(score).encode()
    except (ValueError, OSError, subprocess.SubprocessError) as exc:
        print("Verification failed", job["id"], type(exc).__name__, flush=True)
        result = b"failed"
    post("/worker/" + job["id"] + "/" + job["lease"], result)
    return True


if __name__ == "__main__":
    while True:
        try:
            if not once():
                time.sleep(15)
        except Exception as exc:
            print("Verification service", type(exc).__name__, flush=True)
            time.sleep(30)
