"""Saturn replay mode, worker compatibility, and ruleset-specific score receipt tests."""
from contextlib import closing
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from online_replays import call, service, tape, worker
from replay_format import validate_replay


def check():
    legacy = tape(flags=0)
    fixed = tape(version=4, flags=0, rules=b"\x07")
    assert validate_replay(legacy) == (0, 6000)
    assert validate_replay(fixed) == (0, 6000)
    for flag, rules in ((1, 7), (64, 7), (65, 7), (128, 7), (0, 0), (0, 1), (0, 31)):
        try:
            validate_replay(tape(version=4, flags=flag, rules=bytes([rules])))
        except ValueError:
            continue
        raise AssertionError(f"Invalid v4 accepted: flags={flag}, rules={rules}")

    with (TemporaryDirectory() as root, patch.object(service, "DB", str(Path(root) / "replays.sqlite3")),
          patch.dict(os.environ, {"REPLAY_WORKER_TOKEN": "test-saturn-fixes"})):
        service.initialize()
        for data in (fixed, legacy):
            status, _ = call("/api/replays", data, pilot="Saturn Pilot", HTTP_X_TERRA_GAME_VERSION="0.4.21")
            assert status == 200
        auth = "Bearer test-saturn-fixes"
        status, b = call("/worker/next", b"", auth=auth, HTTP_X_TERRA_REPLAY_VERSION="2")
        assert status == 200
        stock_job = json.loads(b)
        path = "/worker/" + stock_job["id"] + "/" + stock_job["lease"]
        assert call(path + "/tape", b"", auth=auth) == (200, legacy)
        assert call(path, b"1000:1:5:1", auth=auth)[0] == 204
        for versions in ("", "0.4.20", "0.4.22"):
            assert call("/worker/next", b"", auth=auth, HTTP_X_TERRA_SATURN_FIXES_VERSIONS=versions)[0] == 204
        status, b = call("/worker/next", b"", auth=auth, HTTP_X_TERRA_SATURN_FIXES_VERSIONS="0.4.21")
        assert status == 200
        fixed_job = json.loads(b)
        path = "/worker/" + fixed_job["id"] + "/" + fixed_job["lease"]
        assert call(path + "/tape", b"", auth=auth) == (200, fixed)
        assert call(path, b"3000:1:5:2", auth=auth)[0] == 204
        for job in (stock_job, fixed_job):
            assert call("/api/replays/" + job["id"] + "/placement")[1] == b"ranked 1 0"
        prefix = "edition=saturn&format=single-credit&levels=1&pending=1&stages=1"
        status, b = call("/api/leaderboard", QUERY_STRING=prefix)
        assert status == 200 and b.startswith(b"TDC4\n") and b"1000\t" in b and b"3000\t" not in b
        for profile, expected in (("all", {b"1000": (b"1", b"0"), b"3000": (b"2", b"7")}),
                                  ("off", {b"1000": (b"1", b"0")}), ("on", {b"3000": (b"2", b"7")})):
            status, b = call("/api/leaderboard", QUERY_STRING=prefix + "&scoring_modes=1&scoring_fixes=" + profile)
            rows = b.splitlines()
            assert status == 200 and rows[0] == b"TDC5"
            parsed = [r.split(b"\t") for r in rows[1:]]
            assert {p[0]: (p[6], p[7]) for p in parsed} == expected
            assert all(p[3] == b"1" for p in parsed)
        with closing(service.connect()) as db:
            assert db.execute("SELECT count(*) FROM runs WHERE status='ranked'").fetchone()[0] == 2

    with TemporaryDirectory() as root:
        with patch.object(worker, "BIN", Path(root)), patch.object(worker, "SATURN_FIXES_VERSION", "0.4.21"):
            for version in ("0.4.20", "0.4.21", "0.4.22"):
                binary = Path(root) / "releases" / version / "TerraDiver"
                binary.parent.mkdir(parents=True)
                binary.touch()
            assert worker.capable_versions(worker.SATURN_FIXES_VERSION, "TerraDiver") == "0.4.21,0.4.22"
            assert worker.capable_engine("0.4.20", "0.4.21", "TerraDiver") is None
            assert worker.capable_engine("0.4.23", "0.4.21", "TerraDiver") is None
    print("Saturn original/fixed intake, exact-engine leasing, placement and opt-in board feeds passed.")


def check_arcade_merge():
    with (TemporaryDirectory() as root, patch.object(service, "DB", str(Path(root) / "replays.sqlite3")),
          patch.dict(os.environ, {"REPLAY_WORKER_TOKEN": "test-arcade-merge"})):
        service.initialize()
        auth = "Bearer test-arcade-merge"
        original = tape(flags=1)
        enhanced_off = tape(version=2, flags=65, rules=b"\x18")
        enhanced_partial = tape(version=2, flags=65, rules=b"\x01")
        enhanced_all = tape(version=2, flags=65, rules=b"\x07")
        for data, points in ((original, 1000), (enhanced_off, 2000), (enhanced_partial, 9000), (enhanced_all, 4000)):
            assert call("/api/replays", data, pilot="Arcade Pilot", HTTP_X_TERRA_GAME_VERSION="0.4.21")[0] == 200
            status, body = call("/worker/next", b"", auth=auth, HTTP_X_TERRA_REPLAY_VERSION="2")
            assert status == 200
            job = json.loads(body)
            path = "/worker/" + job["id"] + "/" + job["lease"]
            assert call(path + "/tape", b"", auth=auth) == (200, data)
            assert call(path, f"{points}:1:4:2".encode(), auth=auth)[0] == 204
        common = "format=single-credit&levels=1&pending=1&stages=1"
        for mode, mask, expected in (("off", "", {b"2000": b"0"}),
                                     ("on", "", {b"4000": b"7", b"9000": b"1"}),
                                     ("on", "&scoring_mask=7", {b"4000": b"7"})):
            status, body = call("/api/leaderboard", QUERY_STRING=common + "&edition=arcade&scoring_modes=1&scoring_fixes=" + mode + mask)
            rows = body.splitlines()
            assert status == 200 and rows[0] == b"TDC5", body
            parsed = [r.split(b"\t") for r in rows[1:]]
            assert {p[0]: p[7] for p in parsed} == expected, body
            assert all(p[3] == b"1" for p in parsed), body
        status, body = call("/api/leaderboard", QUERY_STRING=common + "&edition=stv")
        assert status == 200 and body.startswith(b"TDC4\n") and b"1000\t" in body and b"2000\t" not in body
        with closing(service.connect()) as db:
            assert db.execute("SELECT count(*) FROM runs WHERE status='ranked'").fetchone()[0] == 4
    print("Legacy original/Enhanced runs, merged stock, separate partial/internal Arcade ranks and old feed passed.")


if __name__ == "__main__":
    check()
    check_arcade_merge()

