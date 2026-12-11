"""Terra Diver replay sharing and score verification queue (WSGI)."""
import hashlib
import hmac
import json
import os
import re
import secrets
import sqlite3
import time
from urllib.parse import parse_qs, urlencode
from contextlib import closing
from pathlib import Path

import pilots
import frontend
import poll
from replay_format import MAX_BYTES, validate_replay

DB = os.environ.get("REPLAY_DB", "replays.sqlite3")
# Bound the backlog by verification work as well as stored bytes. A ranked run
# can require two full playbacks. Existing submissions remain idempotent.
MAX_PENDING_RUNS = 256
QUEUE_FIELD_BUDGET = 24 * 60 * 60 * 60
DISK_BUDGET = 1024 * 1024 * 1024
ID = r"[0-9a-f]{32}"
STATIC = Path(__file__).parent


def connect():
    db = sqlite3.connect(DB, timeout=8)
    db.row_factory = sqlite3.Row
    return db


def initialize():
    with closing(connect()) as db, db:
        db.execute("PRAGMA journal_mode=WAL")
        poll.initialize(db)
        db.execute("""CREATE TABLE IF NOT EXISTS runs(
            id TEXT PRIMARY KEY, tape BLOB NOT NULL, flags INTEGER NOT NULL, fields INTEGER NOT NULL,
            pilot TEXT NOT NULL, status TEXT NOT NULL, score INTEGER, lease TEXT, expires INTEGER,
            created INTEGER NOT NULL)""")
        if "ship" not in {col["name"] for col in db.execute("PRAGMA table_info(runs)")}:
            db.execute("ALTER TABLE runs ADD COLUMN ship INTEGER CHECK(ship BETWEEN 0 AND 4)")
        if "difficulty" not in {col["name"] for col in db.execute("PRAGMA table_info(runs)")}:
            db.execute("ALTER TABLE runs ADD COLUMN difficulty INTEGER CHECK(difficulty BETWEEN 1 AND 8)")
        if "reported_score" not in {col["name"] for col in db.execute("PRAGMA table_info(runs)")}:
            db.execute("ALTER TABLE runs ADD COLUMN reported_score INTEGER CHECK(reported_score BETWEEN 1 AND 4294967295)")
        columns = {col["name"] for col in db.execute("PRAGMA table_info(runs)")}
        if "stage_reached" not in columns:
            db.execute("ALTER TABLE runs ADD COLUMN stage_reached INTEGER CHECK(stage_reached BETWEEN 1 AND 6)")
        if "stage_backfill_done" not in columns:
            db.execute("ALTER TABLE runs ADD COLUMN stage_backfill_done INTEGER NOT NULL DEFAULT 0")
        for column in ("game_version", "upload_version"):
            if column not in columns:
                db.execute(f"ALTER TABLE runs ADD COLUMN {column} TEXT")
        db.execute("""CREATE TABLE IF NOT EXISTS score_placements(
            run_id TEXT PRIMARY KEY, place INTEGER NOT NULL, previous_best INTEGER NOT NULL)""")
        # Existing links keep their IDs and files. Withdraw older verdicts until
        # the gameplay-aware worker has checked them, including private shares.
        if db.execute("PRAGMA user_version").fetchone()[0] < 2:
            db.execute("UPDATE runs SET status='queued',score=NULL,ship=NULL,difficulty=NULL,lease=NULL,expires=NULL WHERE status!='failed'")
            db.execute("PRAGMA user_version=2")
        if db.execute("PRAGMA user_version").fetchone()[0] < 3:
            db.execute("UPDATE runs SET status='queued',score=NULL,ship=NULL,difficulty=NULL,lease=NULL,expires=NULL "
                       "WHERE pilot!='' AND status!='failed'")
            db.execute("DELETE FROM score_placements")
            db.execute("PRAGMA user_version=3")
        pilots.initialize(db)
        if db.execute("PRAGMA user_version").fetchone()[0] < 4:
            # Award a stable receipt to existing category records that now enter the board.
            db.execute(frontend.score_positions() + """
                UPDATE score_placements SET place=positions.place, previous_best=-1
                FROM positions WHERE run_id=positions.id AND score_placements.place=0""")
            db.execute("PRAGMA user_version=4")
        db.execute("CREATE INDEX IF NOT EXISTS edition_rank ON runs((flags & 65),score DESC,created,id) WHERE status='ranked'")
        db.execute("CREATE INDEX IF NOT EXISTS rankings ON runs(status,flags,score DESC)")


def reply(start, status, body=b"", kind="text/plain; charset=utf-8", headers=()):
    if isinstance(body, str):
        body = body.encode()
    start(status, [("Content-Type", kind), ("Content-Length", str(len(body))),
                   ("X-Content-Type-Options", "nosniff"), ("Referrer-Policy", "no-referrer"),
                   ("Cache-Control", "no-store"), ("Content-Security-Policy",
                    "default-src 'none'; style-src 'self'; img-src 'self'; font-src 'self'; script-src 'self'; connect-src 'self'; "
                    "form-action 'self'; frame-ancestors 'none'; base-uri 'none'"), *headers])
    return [body]


class QueueFull(Exception):
    pass


class RejectedReplay(Exception):
    pass


class PilotConflict(Exception):
    pass


def store(data, pilot, reported_score=None, env=None, reported_ship=None):
    flags, fields = validate_replay(data)
    # Publishing a leaderboard entry must never change the visibility of a
    # link previously shared without a pilot name.
    digest = hashlib.sha256(b"ranked\0" if pilot else b"")
    digest.update(data)
    key = digest.hexdigest()[:32]
    with closing(connect()) as db, db:
        db.execute("BEGIN IMMEDIATE")
        owner = pilots.uploader(db, env) if pilot else None
        if owner:
            pilot = owner["name"]
        row = db.execute("SELECT pilot_id,status FROM runs WHERE id=?", (key,)).fetchone()
        if not row:
            count, pending = db.execute("SELECT count(*),coalesce(sum(fields * CASE WHEN pilot='' THEN 1 ELSE 2 END),0) "
                                        "FROM runs WHERE status IN ('queued','checking')").fetchone()
            if count >= MAX_PENDING_RUNS or pending + fields * (2 if pilot else 1) > QUEUE_FIELD_BUDGET:
                raise QueueFull("The verification queue is full. Try again later.")
            used = db.execute("SELECT coalesce(sum(length(tape)),0) FROM runs").fetchone()[0]
            if used + len(data) > DISK_BUDGET:
                raise OverflowError("Replay storage is full.")
            versions = [env.get(header) if owner else None
                        for header in ("HTTP_X_TERRA_GAME_VERSION", "HTTP_X_TERRA_UPLOAD_VERSION")]
            if any(v is not None and not re.fullmatch(r"[0-9]{1,5}(?:\.[0-9]{1,5}){2}", v) for v in versions):
                raise ValueError("Invalid release version.")
            db.execute("""INSERT INTO runs(id,tape,flags,fields,pilot,status,created,reported_score,pilot_id,ship,
                          game_version,upload_version) VALUES(?,?,?,?,?,?,?,?,?,?,?,?)""",
                       (key, data, flags, fields, pilot, "queued", int(time.time()), reported_score, owner["id"] if owner else None, reported_ship, *versions))
        elif row["status"] == "failed":
            raise RejectedReplay("Player-controlled gameplay could not be verified for this recording.")
        elif owner and row["pilot_id"] != owner["id"]:
            raise PilotConflict("This replay already has a leaderboard submission under another name.")
        elif reported_score is not None and row["status"] in ("queued", "checking"):
            db.execute("UPDATE runs SET reported_score=?,ship=? WHERE id=? AND reported_score IS NULL", (reported_score, reported_ship, key))
    return key


def category_placement(db, edition, owner, scoring_mask=0):
    board = "saturn" if edition == 0 else "arcade"
    query = frontend.score_positions(board=board, scoring_fixes="on" if scoring_mask else "off")
    return db.execute(query + " SELECT id,place FROM positions WHERE owner=?", (owner,)).fetchone()


def placement_receipt(db, key):
    row = db.execute(f"""SELECT r.status,coalesce(r.pilot_id,lower(r.pilot)) AS owner,(r.flags & 65) AS edition,p.place,p.previous_best,
        {frontend.SCORING_MASK_SQL} AS scoring_mask FROM runs r LEFT JOIN score_placements p ON p.run_id=r.id
        WHERE r.id=? AND r.pilot!=''""", (key,)).fetchone()
    if not row:
        return None
    if row["status"] in ("queued", "checking"):
        return "pending"
    if row["status"] != "ranked":
        return "unranked" if row["status"] == "unranked" else "failed"
    if row["place"] is None:  # A rank verified before placement receipts existed.
        best = category_placement(db, row["edition"], row["owner"], row["scoring_mask"])
        if not best or best["id"] != key:
            return "unranked"
        return f'ranked {best["place"]} -1'
    if row["place"] == 0:
        return "unranked"
    return f'ranked {row["place"]} {row["previous_best"]}'


def worker(env, start, path):
    token = os.environ.get("REPLAY_WORKER_TOKEN", "")
    if not token or not hmac.compare_digest(env.get("HTTP_AUTHORIZATION", "").encode("latin1"), ("Bearer " + token).encode()):
        return reply(start, "403 Forbidden")
    now = int(time.time())
    with closing(connect()) as db, db:
        db.execute("BEGIN IMMEDIATE")
        if path == "/worker/next":
            def capability(header, format_byte):
                versions = env.get(header, "").split(",")
                versions = [v for v in versions if re.fullmatch(r"[0-9]{1,5}(?:\.[0-9]{1,5}){2}", v)]
                predicate = f"substr(tape,5,1)!=X'{format_byte:02X}'"
                if versions:
                    placeholders = ",".join("?" for _ in versions)
                    predicate += f" OR game_version IS NULL OR game_version IN ({placeholders})"
                return predicate, versions

            media_eligible, media_versions = capability("HTTP_X_TERRA_STV_MEDIA_VERSIONS", 3)
            fixes_eligible, fixes_versions = capability("HTTP_X_TERRA_SATURN_FIXES_VERSIONS", 4)
            difficulty_eligible, difficulty_versions = capability("HTTP_X_TERRA_DIFFICULTY_VERSIONS", 5)
            timing_eligible, timing_versions = capability("HTTP_X_TERRA_SATURN_TIMING_VERSIONS", 6)
            disc_eligible, disc_versions = capability("HTTP_X_TERRA_SATURN_DISC_VERSIONS", 7)
            # Existing workers advertise exact ST-V and Saturn binaries separately.
            inventory = env.get("HTTP_X_TERRA_ENGINE_VERSIONS")
            arcade = env.get("HTTP_X_TERRA_STV_MEDIA_VERSIONS", "") if inventory is None else inventory
            saturn = env.get("HTTP_X_TERRA_SATURN_FIXES_VERSIONS", "") if inventory is None else inventory
            original_eligible = ("substr(tape,5,1) NOT IN (X'01',X'02') OR game_version IS NULL "
                                 "OR instr(CASE WHEN (flags & 1)=1 THEN ? ELSE ? END, ',' || game_version || ',') > 0")
            formats_eligible = f"({original_eligible}) AND ({media_eligible}) AND ({fixes_eligible}) AND ({difficulty_eligible}) AND ({timing_eligible}) AND ({disc_eligible})"
            lease_args = (env.get("HTTP_X_TERRA_REPLAY_VERSION") == "2", f",{arcade},", f",{saturn},", *media_versions, *fixes_versions, *difficulty_versions, *timing_versions, *disc_versions, now)
            if env.get("HTTP_X_TERRA_GAMEPLAY_VERIFICATION") != "1" or env.get("HTTP_X_TERRA_SINGLE_CREDIT") != "1":
                return reply(start, "204 No Content")
            job = db.execute("SELECT id,flags,fields,pilot,game_version FROM runs WHERE ((flags & 64) = 0 OR ?) "
                             f"AND {formats_eligible} AND (status='queued' OR "
                             "(status='checking' AND expires<=?)) ORDER BY created,id LIMIT 1",
                             lease_args).fetchone()
            backfill = False
            if not job and os.environ.get("REPLAY_STAGE_BACKFILL") == "1" and env.get("HTTP_X_TERRA_STAGE_VERIFICATION") == "1":
                job = db.execute(f"""SELECT id,flags,fields,pilot,game_version FROM runs
                    WHERE status='ranked' AND pilot!='' AND stage_reached IS NULL AND stage_backfill_done=0
                      AND ((flags & 64)=0 OR ?) AND {formats_eligible} AND (expires IS NULL OR expires<=?)
                    ORDER BY created,id LIMIT 1""", lease_args).fetchone()
                backfill = job is not None
            if not job:
                return reply(start, "204 No Content")
            lease = secrets.token_hex(16)
            db.execute("UPDATE runs SET status=?,lease=?,expires=? WHERE id=?",
                       ("ranked" if backfill else "checking", lease, now + 7 * 3600, job["id"]))
            return reply(start, "200 OK", json.dumps({"id": job["id"], "flags": job["flags"], "fields": job["fields"],
                                                    "ranked": bool(job["pilot"]), "lease": lease, "game_version": job["game_version"],
                                                    **({"stage_backfill": True} if backfill else {})}), "application/json")
        match = re.fullmatch(r"/worker/(" + ID + ")/(" + ID + ")(/tape)?", path)
        if not match:
            return reply(start, "404 Not Found")
        key, lease, download = match.groups()
        row = db.execute(f"SELECT pilot,coalesce(pilot_id,lower(pilot)) AS owner,(flags & 65) AS edition,status,score,ship,difficulty,"
                         f"{frontend.SCORING_MASK_SQL} AS scoring_mask FROM runs WHERE id=? AND lease=? AND status IN ('checking','ranked') AND expires>?",
                         (key, lease, now)).fetchone()
        if not row:
            return reply(start, "409 Conflict")
        if download:
            tape = db.execute("SELECT tape FROM runs WHERE id=?", (key,)).fetchone()[0]
            return reply(start, "200 OK", tape, "application/octet-stream")
        size = int(env.get("CONTENT_LENGTH") or 0)
        if not 1 <= size <= 32:
            raise ValueError("Invalid verification result.")
        result = env["wsgi.input"].read(size)
        ship = difficulty = stage_reached = None
        if result == b"failed":
            score, status = None, "failed"
        elif result == b"played":
            score, status = (0, "unranked") if row["pilot"] else (None, "shared")
        else:
            ranked = re.fullmatch(rb"([1-9][0-9]{0,9}):([1-4])(?::([1-8])|:([0-8]):([1-6]))?", result)
            if not ranked or not row["pilot"] or int(ranked[1]) > 0xffffffff:
                raise ValueError("Invalid score or ship.")
            difficulty = int(ranked[3] or ranked[4] or b"0") or None
            stage_reached = int(ranked[5]) if ranked[5] else None
            score, ship, status = int(ranked[1]), int(ranked[2]), "ranked"
        if row["status"] == "ranked":
            # Old scores stay ranked and replay links stay public during playback.
            # Do not associate a stage with a different scoring result.
            agree = (score == row["score"] and ship == row["ship"]
                     and (row["difficulty"] is None or difficulty == row["difficulty"]))
            db.execute("UPDATE runs SET stage_reached=?,stage_backfill_done=1,lease=NULL,expires=NULL WHERE id=? AND lease=?",
                       (stage_reached if agree else None, key, lease))
            return reply(start, "204 No Content")
        if status == "ranked":
            slot = (row["edition"], row["owner"], row["scoring_mask"])
            previous = category_placement(db, *slot)
        changed = db.execute("UPDATE runs SET score=?,ship=?,difficulty=?,stage_reached=?,status=?,lease=NULL,expires=NULL WHERE id=? AND lease=?",
                             (score, ship, difficulty, stage_reached, status, key, lease)).rowcount
        if changed and status == "ranked":
            current = category_placement(db, *slot)
            place = current["place"] if current["id"] == key else 0
            db.execute("INSERT OR REPLACE INTO score_placements VALUES(?,?,?)",
                       (key, place, previous["place"] if previous else 0))
        return reply(start, "204 No Content" if changed else "409 Conflict")


def app(env, start):
    path, method = env["PATH_INFO"], env["REQUEST_METHOD"]
    try:
        if path.startswith("/api/pilot/"):
            with closing(connect()) as db, db:
                payload, headers = pilots.endpoint(db, env, path.removeprefix("/api/pilot/"))
                if isinstance(payload, str):
                    return reply(start, "200 OK", payload, headers=headers)
                return reply(start, "200 OK", json.dumps(payload), "application/json", headers)
        if path == "/pilot" and method in ("GET", "HEAD"):
            return reply(start, "200 OK", frontend.page("Your pilot", (STATIC / "pilot.html").read_text()),
                         "text/html; charset=utf-8")
        if method == "POST" and path in (poll.PATH, poll.CONFIRM_PATH):
            if env.get("HTTP_SEC_FETCH_SITE") == "cross-site":
                return reply(start, "403 Forbidden")
            if env.get("CONTENT_TYPE", "").split(";", 1)[0] != "application/x-www-form-urlencoded":
                return reply(start, "415 Unsupported Media Type")
            size = int(env.get("CONTENT_LENGTH") or 0)
            if not 0 < size <= 128:
                return reply(start, "400 Bad Request", "Choose a game on the ballot.")
            form = parse_qs(env["wsgi.input"].read(size).decode("ascii"), max_num_fields=1, strict_parsing=True)
            choice = form.get("choice", [""])[0]
            if choice not in poll.CHOICES:
                raise ValueError("Choose one of the games on the ballot.")
            with closing(connect()) as db, db:
                voter, headers = poll.ballot(db, env, issue=(path == poll.PATH))
                if headers:
                    # Preserve the submitted choice and count it only after the browser returns the cookie.
                    return reply(start, "307 Temporary Redirect", headers=[("Location", poll.CONFIRM_PATH), *headers])
                if not voter:
                    body = frontend.page("Vote for the next recomp", '<p>Allow cookies for this site, then '
                                         '<a href="/#vote">return to the poll</a> to cast your vote.</p>')
                    return reply(start, "403 Forbidden", body, "text/html; charset=utf-8")
                poll.record(db, voter, choice)
            return reply(start, "303 See Other", headers=[("Location", "/#vote")])
        if method == "POST" and path.startswith("/worker/"):
            return worker(env, start, path)
        if method == "POST" and path == "/api/replays":
            if env.get("CONTENT_TYPE") != "application/octet-stream":
                return reply(start, "415 Unsupported Media Type")
            size = int(env.get("CONTENT_LENGTH") or 0)
            if not 14 <= size <= MAX_BYTES:
                return reply(start, "413 Payload Too Large", "Choose a .tdr replay within the six-hour limit.")
            if "HTTP_X_TERRA_SCORE" in env:
                raise ValueError("Upload the replay file. Playback determines the score.")
            pilot = env.get("HTTP_X_TERRA_PILOT", "").strip()
            if not re.fullmatch(r"[A-Za-z0-9 _.-]{0,20}", pilot):
                raise ValueError("Use up to 20 letters, numbers, spaces, dots, underscores or hyphens for your pilot name.")
            data = env["wsgi.input"].read(size)
            if len(data) != size:
                raise ValueError("Incomplete upload.")
            reported = env.get("HTTP_X_TERRA_REPORTED_SCORE")
            if reported is not None and (not pilot or not re.fullmatch(r"[1-9][0-9]{0,9}", reported)
                                         or int(reported) > 0xffffffff):
                raise ValueError("A reported score needs a pilot name and a positive 32-bit point total.")
            ship = env.get("HTTP_X_TERRA_REPORTED_SHIP")
            if ship is not None and (reported is None or not re.fullmatch(r"[1-4]", ship)):
                raise ValueError("A reported ship needs a reported score and a ship number from 1 to 4.")
            key = store(data, pilot, int(reported) if reported else None, env, int(ship) if ship else None)
            return reply(start, "200 OK", key, headers=[("Location", "/r/" + key)])
        if method not in ("GET", "HEAD"):
            return reply(start, "405 Method Not Allowed")
        if path == "/games/terra-diver":
            query = env.get("QUERY_STRING", "")
            location = "/games/terra-diver-enhanced-edition" + ("?" + query if query else "")
            return reply(start, "308 Permanent Redirect", headers=[("Location", location)])
        if path in frontend.ASSETS:
            return reply(start, "200 OK", (STATIC / path[1:]).read_bytes(), frontend.ASSETS[path])
        if path in ("/privacy", "/accessibility"):
            title = "Privacy and cookies" if path == "/privacy" else "Accessibility"
            return reply(start, "200 OK", frontend.page(title, (STATIC / (path[1:] + ".html")).read_text()),
                         "text/html; charset=utf-8")
        if path == "/share":
            return reply(start, "200 OK", frontend.page("Share a replay", '<div class="panel">' +
                         (STATIC / "upload.html").read_text() + '</div>'), "text/html; charset=utf-8")
        with closing(connect()) as db:
            query = env.get("QUERY_STRING", "")
            profile = re.fullmatch(r"/pilots/(" + ID + ")", path)
            if profile:
                pilot = db.execute("SELECT id,name FROM pilots WHERE id=?", (profile[1],)).fetchone()
                if not pilot:
                    return reply(start, "404 Not Found", "Pilot not found.")
                return reply(start, "200 OK", frontend.pilot_history(db, pilot, query), "text/html; charset=utf-8")
            if path in ("/", "/games/terra-diver-enhanced-edition"):
                filters = {k: v for k, v in parse_qs(query).items() if k in ("edition", "ship", "settings", "difficulty", "verification", "scoring_fixes", "saturn_fixes", "page")}
                if (path == "/" and filters) or "page" in filters:
                    route = "/leaderboard" if "page" in filters else "/games/terra-diver-enhanced-edition"
                    location = route + "?" + urlencode(filters, doseq=True) + "#rankings"
                    return reply(start, "302 Found", headers=[("Location", location)])
            if path in ("/", "/poll"):
                voter, headers = poll.ballot(db, env)
                body = frontend.homepage(db, voter) if path == "/" else frontend.page("Community poll", poll.section(db, voter))
                return reply(start, "200 OK", body, "text/html; charset=utf-8", headers)
            if path == "/games/terra-diver-enhanced-edition":
                return reply(start, "200 OK", frontend.terra_diver(db, query), "text/html; charset=utf-8")
            if path == "/leaderboard":
                if parse_qs(query).get("format") in (["launcher"], ["single-credit"]):
                    return reply(start, "200 OK", frontend.launcher_rankings(db, query))
                return reply(start, "200 OK", frontend.page(f"{frontend.GAME_TITLE} leaderboard", frontend.rankings(db, query)),
                             "text/html; charset=utf-8")
            receipt = re.fullmatch(r"/api/replays/(" + ID + r")/placement", path)
            if receipt:
                status = placement_receipt(db, receipt[1])
                return reply(start, "200 OK", status) if status else reply(start, "404 Not Found")
            if path == "/api/leaderboard":
                filters = parse_qs(query)
                version = frontend.board_edition(filters)
                ship = filters.get("ship", ["all"])[0]
                if version not in frontend.EDITIONS or (ship != "all" and ship not in frontend.SHIPS):
                    raise ValueError("Unknown edition or ship.")
                # Pilot names are printable ASCII and cannot contain tabs or newlines.
                extended = filters.get("format") == ["2"] or version == "enhanced"
                pending = filters.get("format") == ["single-credit"] and filters.get("levels") == ["1"] and filters.get("pending") == ["1"]
                unified = version in ("arcade", "saturn")
                profile = filters.get("scoring_fixes", filters.get("saturn_fixes", ["off"]))[0] if unified else "all"
                mask = filters.get("scoring_mask", [""])[0] if version == "arcade" else ""
                if mask and not re.fullmatch(r"[0-7]", mask):
                    raise ValueError("Unknown Arcade scoring rules.")
                rows = frontend.score_rows(db, version, ship, 10, settings=filters.get("settings", []),
                                           difficulty=filters.get("difficulty", ["all"])[0], include_pending=pending,
                                           scoring_fixes=profile, arcade_mask=int(mask) if mask else None)
                if filters.get("format") == ["single-credit"]:
                    levels = filters.get("levels") == ["1"]
                    stages = pending and filters.get("stages") == ["1"]
                    scoring_modes = stages and unified and (filters.get("scoring_modes") == ["1"]
                                   or (version == "saturn" and filters.get("saturn_modes") == ["1"]))
                    lines = [f'{r["score"]}\t{r["ship"] or 0}\t{int(not (r["flags"] & 32))}\t{r["place"]}\t'
                             + (f'{r["difficulty"] or 0}\t' if levels else "") + (f'{int(r["status"] != "ranked")}\t' if pending else "")
                             + (f'{r["stage_reached"] or 0}\t' if stages else "")
                             + (f'{r["scoring_mask"]}\t' if scoring_modes else "") + r["pilot"] + "\n" for r in rows]
                    return reply(start, "200 OK", ("TDC5\n" if scoring_modes else "TDC4\n" if stages else "TDC3\n" if pending else "TDC2\n" if levels else "TDC1\n") + "".join(lines))
                lines = [f'{r["score"]}\t{2 if r["flags"] & 64 else r["flags"] & 1}\t{r["ship"] or 0}\t{r["pilot"]}\n'
                         for r in rows]
                return reply(start, "200 OK", ("TDS2\n" if extended else "TDS1\n") + "".join(lines))
            match = re.fullmatch(r"/r/(" + ID + r")(\.tdr)?", path)
            if match:
                key, download = match.groups()
                columns = "status,tape" if download else f"flags,fields,pilot,pilot_id,status,score,reported_score,ship,difficulty,CASE WHEN substr(tape,5,1) IN (X'02',X'03',X'04',X'05',X'06',X'07') THEN substr(tape,11,1) END AS rules, {frontend.SCORING_MASK_SQL} AS scoring_mask"
                row = db.execute(f"SELECT {columns} FROM runs WHERE id=?", (key,)).fetchone()
                if row and download:
                    if row["status"] in ("queued", "checking"):
                        return reply(start, "409 Conflict", "Replay verification is pending. Try again shortly.")
                    if row["status"] not in ("ranked", "unranked", "shared"):
                        return reply(start, "422 Unprocessable Entity", "Player-controlled gameplay could not be verified.")
                    return reply(start, "200 OK", row["tape"], "application/octet-stream",
                                 [("Content-Disposition", f'attachment; filename="Terra-Diver-{key}.tdr"')])
                if row:
                    return reply(start, "200 OK", frontend.replay_details(key, row), "text/html; charset=utf-8")
        return reply(start, "404 Not Found", "Replay or page not found.")
    except pilots.Problem as exc:
        return reply(start, exc.status, str(exc))
    except ValueError as exc:
        return reply(start, "400 Bad Request", str(exc))
    except RejectedReplay as exc:
        return reply(start, "422 Unprocessable Entity", str(exc))
    except QueueFull as exc:
        return reply(start, "503 Service Unavailable", str(exc), headers=[("Retry-After", "300")])
    except PilotConflict as exc:
        return reply(start, "409 Conflict", str(exc))
    except OverflowError as exc:
        return reply(start, "507 Insufficient Storage", str(exc))
