"""Play queued runs against the operator's private game files and submit the observed score."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time
from urllib.request import HTTPRedirectHandler, Request, build_opener

from gameplay import played_combat, single_credit_score
from replay_format import MAX_BYTES, validate_replay

BASE = os.environ.get("REPLAY_SERVER", "https://shmupdev.com")
MEDIA = Path(os.environ.get("REPLAY_MEDIA", "/media/game"))
BIN = Path(os.environ.get("REPLAY_BIN", "/opt/engines"))
# Set this to the first installed release supporting ST-V media tapes.
STV_MEDIA_VERSION = os.environ.get("REPLAY_STV_MEDIA_VERSION", "")
SATURN_FIXES_VERSION = os.environ.get("REPLAY_SATURN_FIXES_VERSION", "")
SATURN_TIMING_VERSION = os.environ.get("REPLAY_SATURN_TIMING_VERSION", "")
SATURN_DISC_VERSION = os.environ.get("REPLAY_SATURN_DISC_VERSION", "")
DIFFICULTY_VERSION = os.environ.get("REPLAY_DIFFICULTY_VERSION", "")
VERSION = r"[0-9]{1,5}(?:\.[0-9]{1,5}){2}"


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
        "X-Terra-Engine-Versions": installed_versions() if path == "/worker/next" else "",
        "X-Terra-STV-Media-Versions": stv_media_versions() if path == "/worker/next" else "",
        "X-Terra-Saturn-Fixes-Versions": capable_versions(SATURN_FIXES_VERSION, "TerraDiver") if path == "/worker/next" else "",
        "X-Terra-Saturn-Timing-Versions": capable_versions(SATURN_TIMING_VERSION, "TerraDiver") if path == "/worker/next" else "",
        "X-Terra-Saturn-Disc-Versions": capable_versions(SATURN_DISC_VERSION, "TerraDiver") if path == "/worker/next" else "",
        "X-Terra-Difficulty-Versions": difficulty_versions() if path == "/worker/next" else "",
        "X-Terra-Gameplay-Verification": "1", "X-Terra-Single-Credit": "1",
        "X-Terra-Stage-Verification": "1", "Content-Type": "application/octet-stream"})
    with build_opener(NoWorkerRedirect()).open(request, timeout=30) as response:
        return response.read(limit)


def replay_engine(arcade, enhanced, version):
    engine = "TerraDiverSTV" if arcade else "TerraDiver"
    if version:
        if re.fullmatch(VERSION, version):
            binary = BIN / "releases" / version / engine
            if binary.is_file():
                return binary
        raise FileNotFoundError("Matching verifier engine is not installed")
    return BIN / ("TerraDiverEnhanced" if enhanced else engine)


def version_key(version):
    return tuple(map(int, version.split(".")))


def installed_versions():
    releases = BIN / "releases"
    if not releases.is_dir():
        return ""
    versions = [p.name for p in releases.iterdir() if re.fullmatch(VERSION, p.name)
                and (p / "TerraDiverSTV").is_file() and (p / "TerraDiver").is_file()]
    return ",".join(sorted(versions, key=version_key))


def capable_engine(version, minimum, name):
    if not re.fullmatch(VERSION, version or "") or not re.fullmatch(VERSION, minimum or ""):
        return None
    if version_key(version) < version_key(minimum):
        return None
    binary = BIN / "releases" / version / name
    return binary if binary.is_file() else None


def capable_versions(minimum, name):
    if not capable_engine(minimum, minimum, name):
        return ""
    # Unversioned manual uploads use the installed baseline. Versioned
    # uploads are leased only to a worker with an exact engine available.
    versions = sorted((p.name for p in (BIN / "releases").iterdir()
                       if p.name != minimum and capable_engine(p.name, minimum, name)), key=version_key)
    return ",".join((minimum, *versions))


def stv_media_engine(version):
    return capable_engine(version, STV_MEDIA_VERSION, "TerraDiverSTV")


def stv_media_versions():
    return capable_versions(STV_MEDIA_VERSION, "TerraDiverSTV")


def difficulty_versions():
    # Only lease v5 runs when both editions of the exact version are ready.
    stv = capable_versions(DIFFICULTY_VERSION, "TerraDiverSTV").split(",")
    saturn = set(capable_versions(DIFFICULTY_VERSION, "TerraDiver").split(","))
    return ",".join(v for v in stv if v and v in saturn)


SHIP_LIBRARY_FILES = ("oubu.bin", "oubu-web.bin", "oubu-select.bin")


def ship_library(media, enhanced):
    # The modern roster loader is shared across editions. Use one current
    # import so an older ST-V copy cannot shadow the fixed selection asset.
    shared = media / "enhanced-oubu"
    if enhanced or all((shared / name).is_file() for name in SHIP_LIBRARY_FILES):
        return shared
    return media / "stv"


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
    tape = work / "run.tdr"
    tape.write_bytes(data)
    media = MEDIA / ("stv/cartridge.bin" if arcade else "saturn-oubu/game.cue" if oubu else "disc/game.cue")
    if data[4] == 3:
        binary = stv_media_engine(job.get("game_version") or STV_MEDIA_VERSION)
        if binary is None:
            raise FileNotFoundError("Matching ST-V media verifier engine is not installed")
    elif data[4] == 4:
        binary = capable_engine(job.get("game_version") or SATURN_FIXES_VERSION, SATURN_FIXES_VERSION, "TerraDiver")
        if binary is None:
            raise FileNotFoundError("Matching Saturn fixes verifier engine is not installed")
    elif data[4] in (6, 7):
        minimum = SATURN_DISC_VERSION if data[4] == 7 else SATURN_TIMING_VERSION
        binary = capable_engine(job.get("game_version") or minimum, minimum, "TerraDiver")
        if binary is None:
            raise FileNotFoundError("Matching Saturn timing verifier engine is not installed")
    elif data[4] == 5:
        binary = capable_engine(job.get("game_version") or DIFFICULTY_VERSION, DIFFICULTY_VERSION,
                                "TerraDiverSTV" if arcade else "TerraDiver")
        if binary is None:
            raise FileNotFoundError("Matching difficulty verifier engine is not installed")
    else:
        binary = replay_engine(arcade, enhanced, job.get("game_version"))
    command = [binary, "--cartridge" if arcade else "--cue", media]
    if not media.is_file():
        raise FileNotFoundError("Verifier game media unavailable")
    if enhanced:
        command.append("--enhanced")
    if data[4] in (2, 3, 5) and data[10] & 16:
        cue = MEDIA / "disc/game.cue"
        track = re.search(r'^\s*FILE "([^"]+)" BINARY', cue.read_text(), re.MULTILINE | re.IGNORECASE)
        if not track:
            raise FileNotFoundError("Saturn data track missing from verifier media")
        command.extend(["--saturn-data", cue.parent / track[1]])
    if oubu or job["flags"] & 16:
        command.extend(["--ship-library", ship_library(MEDIA, enhanced)])
    if oubu:
        command.append("--oubu")
        if not arcade:
            command.extend(["--cheat", (media.parent / "tables.txt").read_text().strip()])
    command.extend(["--headless", "--settings", "-", "--play-replay", tape, "--out", work])
    final_frame = work / f"shot-{fields}.png"
    engine_env = {k: v for k, v in os.environ.items() if not k.startswith("REPLAY_WORKER_TOKEN")}

    def playback(output, ranges, pass_fds=()):
        final_frame.unlink(missing_ok=True)
        subprocess.run([*command, "--shot", str(fields), "--progress", output, "--progress-keep", ranges],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=work, env=engine_env, check=True, timeout=3*3600,
                       pass_fds=pass_fds)
        if not final_frame.is_file():
            raise ValueError("Playback ended before the final field")

    scenes = work / "scenes.trace"
    scenes.touch()
    playback(scenes, "0608DA80:2,060BD9F6:2" if arcade else "0608FFB8:2,060C5576:2")
    played, windows = played_combat(data, scenes, fields, arcade)
    if not played:
        raise ValueError("No player-controlled gameplay observed")
    if not job["ranked"] or not windows:
        return 0, None, None, None

    # Watch the free-running SH-2 counter to capture every field, including
    # a continue that stays in the same combat scene and resets the score.
    ranges = ("0608DA80:2,0608DB98:4,060BDA30:4,060BD9A8:4,060BD9F6:2,060C1076:2,060BD9A1:1,060BD9C0:2,060BDA28:1,0608DBB8:4"
              if arcade else
              "0608FFB8:2,06090114:4,060C55B4:4,060C552C:4,060C5576:2,060C8BFA:2,060C5525:1,060C5540:2,060C55AC:1,060901A3:1")
    # Stream the full-field trace. A six-hour recording can exceed the
    # verifier container's temporary volume if the trace is stored there.
    read_fd, write_fd = os.pipe()
    def measure():
        with os.fdopen(read_fd, encoding="ascii") as rows:
            return single_credit_score(data, rows, fields, arcade)

    with ThreadPoolExecutor(max_workers=1) as pool:
        with os.fdopen(write_fd, "wb") as output:
            result = pool.submit(measure)
            playback(f"/dev/fd/{output.fileno()}", "FFFFFE12:2," + ranges, (output.fileno(),))
        return result.result()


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
            score, ship, difficulty, stage_reached = verify(job, data, Path(folder))
        result = b"played"
        if score:
            result = f"{score}:{ship}".encode()
            if stage_reached is not None:
                result += f":{difficulty or 0}:{stage_reached}".encode()
            elif difficulty is not None:
                result += f":{difficulty}".encode()
    except (ValueError, subprocess.CalledProcessError) as exc:
        print("Verification failed", job["id"], type(exc).__name__, flush=True)
        result = b"failed"
    post(result_path, result)
    if job.get("stage_backfill"):
        print("Stage backfill replay", job["id"], "processed", flush=True)
    return True


if __name__ == "__main__":
    while True:
        try:
            if not once():
                time.sleep(15)
        except Exception as exc:
            print("Verification service", type(exc).__name__, flush=True)
            time.sleep(30)
