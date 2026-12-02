"""Play queued runs against the operator's private game files and submit the observed score."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time
from urllib.request import HTTPRedirectHandler, Request, build_opener

from gameplay import played_combat
from replay_format import MAX_BYTES, validate_replay

BASE = os.environ.get("REPLAY_SERVER", "https://shmupdev.com")
MEDIA = Path(os.environ.get("REPLAY_MEDIA", "/media/game"))
BIN = Path(os.environ.get("REPLAY_BIN", "/opt/engines"))


class NoWorkerRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def post(path, data=b"", limit=1024):
    if not BASE.startswith("https://"):
        raise ValueError("The verification service requires HTTPS")
    token_file = os.environ.get("REPLAY_WORKER_TOKEN_FILE")
    token = Path(token_file).read_text().strip() if token_file else os.environ["REPLAY_WORKER_TOKEN"]
    request = Request(BASE + path, data=data, headers={
        "Authorization": "Bearer " + token, "X-Terra-Replay-Version": "2",
        "X-Terra-Gameplay-Verification": "1", "Content-Type": "application/octet-stream"})
    with build_opener(NoWorkerRedirect()).open(request, timeout=30) as response:
        return response.read(limit)


def verify(job, data, work):
    digest = hashlib.sha256(b"ranked\0" if job["ranked"] else b"")
    digest.update(data)
    if len(data) > MAX_BYTES or digest.hexdigest()[:32] != job["id"]:
        raise ValueError("Downloaded replay differs from job")
    arcade, oubu = job["flags"] & 1, job["flags"] & 2
    flags, fields = validate_replay(data)
    if fields != job["fields"] or flags != job["flags"]:
        raise ValueError("Replay metadata differs from job")
    enhanced = bool(flags & 64)
    tape, trace = work / "run.tdr", work / "score.trace"
    tape.write_bytes(data)
    media = MEDIA / ("stv/cartridge.bin" if arcade else "saturn-oubu/game.cue" if oubu else "disc/game.cue")
    command = [BIN / ("TerraDiverSTV" if arcade else "TerraDiver"), "--cartridge" if arcade else "--cue", media]
    if not media.is_file():
        raise FileNotFoundError("Verifier game media unavailable")
    if enhanced:
        # Keep the original verifier binaries for recordings made by the public v1 builds.
        command[0] = BIN / "TerraDiverEnhanced"
        command.append("--enhanced")
        if data[10] & 16:
            cue = MEDIA / "disc/game.cue"
            track = re.search(r'^\s*FILE "([^"]+)" BINARY', cue.read_text(), re.MULTILINE | re.IGNORECASE)
            if not track:
                raise ValueError("Saturn data track missing from verifier media")
            command.extend(["--saturn-data", cue.parent / track[1]])
    if oubu or job["flags"] & 16:
        command.extend(["--ship-library", MEDIA / ("enhanced-oubu" if enhanced else "stv")])
    if oubu:
        command.append("--oubu")
        if not arcade:
            command.extend(["--cheat", (media.parent / "tables.txt").read_text().strip()])
    # Sample the P1 ship selector and P1 lock capacity alongside each score change.
    # Fourth-pilot Ōbu uses Shiden's internal slot with nine locks.
    keep = ("060BDA30:4,0608DA80:2,060BD9A8:4,060BD9F6:1,060C1076:2" if arcade else
            "060C55B4:4,0608FFB8:2,060C552C:4,060C5576:1,060C8BFA:2")
    command.extend(["--headless", "--settings", "-", "--play-replay", tape, "--out", work])
    final_frame = work / f"shot-{fields}.png"
    engine_env = {k: v for k, v in os.environ.items() if not k.startswith("REPLAY_WORKER_TOKEN")}

    def playback(output, ranges):
        final_frame.unlink(missing_ok=True)
        subprocess.run([*command, "--shot", str(fields), "--progress", output, "--progress-keep", ranges],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=work, env=engine_env, check=True, timeout=3*3600)
        if not final_frame.is_file():
            raise ValueError("Playback ended before the final field")

    scenes = work / "scenes.trace"
    scenes.touch()
    playback(scenes, "0608DA80:2,060BD9F6:2" if arcade else "0608FFB8:2,060C5576:2")
    played, windows = played_combat(data, scenes, fields, arcade)
    if not played:
        raise ValueError("No player-controlled gameplay observed")
    if not job["ranked"] or not windows:
        return 0, None

    # The reference engines trace on changes to the first watched register.
    # A second pass captures score changes in exactly the confirmed play intervals.
    trace.touch()
    playback(trace, keep)
    best, ship = 0, None
    periods = iter(windows)
    period = next(periods)
    with trace.open() as rows:
        for line in rows:
            field, score, scene, tick, slot, locks = line.split()
            field, points = int(field), int(score, 16)
            while period and field >= period[1]:
                period = next(periods, None)
            if not period:
                break
            if field >= period[0] and scene == "0602" and int(tick, 16) and points > best:
                best, ship = points, int(slot, 16)
                if ship == 2 and (oubu or (flags & 16 and int(locks, 16) == 9)):
                    ship = 4
    if best and ship not in (1, 2, 3, 4):
        raise ValueError("Unknown player-one ship at the highest score")
    return best, ship


def once():
    raw = post("/worker/next")
    if not raw:
        return False
    job = json.loads(raw)
    if not all(re.fullmatch("[0-9a-f]{32}", job[k]) for k in ("id", "lease")):
        raise ValueError("Unexpected job identifier")
    result_path = "/worker/" + job["id"] + "/" + job["lease"]
    data = post(result_path + "/tape", limit=MAX_BYTES + 1)
    try:
        with tempfile.TemporaryDirectory() as folder:
            score, ship = verify(job, data, Path(folder))
        result = f"{score}:{ship}".encode() if score else b"played"
    except (ValueError, subprocess.CalledProcessError) as exc:
        print("Verification failed", job["id"], type(exc).__name__, flush=True)
        result = b"failed"
    post(result_path, result)
    return True


if __name__ == "__main__":
    while True:
        try:
            if not once():
                time.sleep(15)
        except Exception as exc:
            print("Verification service", type(exc).__name__, flush=True)
            time.sleep(30)
