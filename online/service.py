"""Terra Diver replay sharing and score verification queue (WSGI)."""
import hashlib
import hmac
import html
import json
import os
import re
import secrets
import sqlite3
import struct
import time
from urllib.parse import parse_qs, urlencode
from contextlib import closing
from pathlib import Path

import frontend
import poll

DB = os.environ.get("REPLAY_DB", "replays.sqlite3")
MAX_FIELDS = 6 * 60 * 60 * 60
MAX_BYTES = 15 + 9 * (MAX_FIELDS + 1)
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
        # Earlier releases made link-only recordings immediately downloadable.
        # Keep their URLs and require a full playback before serving the bytes.
        if db.execute("PRAGMA user_version").fetchone()[0] == 0:
            db.execute("UPDATE runs SET status='queued',score=NULL,ship=NULL,lease=NULL,expires=NULL")
            db.execute("PRAGMA user_version=1")
        db.execute("CREATE INDEX IF NOT EXISTS rankings ON runs(status,flags,score DESC)")


def validate(data):
    if len(data) < 14 or data[:4] != b"TDRP" or data[4] not in (1, 2):
        raise ValueError("Choose a supported Terra Diver replay.")
    enhanced = data[4] == 2
    header = 11 if enhanced else 10
    if len(data) < header + 4 or (len(data) - header - 4) % 9:
        raise ValueError("Invalid replay length.")
    flags, fields = struct.unpack_from("<BI", data, 5)
    if ((enhanced and ((flags & 0xc3) != 0x41 or data[10] > 31)) or
            (not enhanced and flags > 63) or not 1 <= fields <= MAX_FIELDS):
        raise ValueError("Invalid replay options or duration.")
    view = memoryview(data)
    checksum = 2166136261
    for byte in view[:-4]:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    if checksum != int.from_bytes(data[-4:], "little"):
        raise ValueError("This replay is incomplete or damaged.")
    previous = -1
    held = (0, 0, 0)
    for field, p1, p2, connected in struct.iter_unpack("<IHHB", view[header:-4]):
        if not previous < field <= fields or (p1 | p2) & 7 or connected > 1:
            raise ValueError("Invalid controller data.")
        if (p1, p2, connected) == held:
            raise ValueError("Replay contains a redundant controller change.")
        previous, held = field, (p1, p2, connected)
    return flags, fields


def reply(start, status, body=b"", kind="text/plain; charset=utf-8", headers=()):
    if isinstance(body, str):
        body = body.encode()
    start(status, [("Content-Type", kind), ("Content-Length", str(len(body))),
                   ("X-Content-Type-Options", "nosniff"), ("Referrer-Policy", "no-referrer"),
                   ("Cache-Control", "no-store"), ("Content-Security-Policy",
                    "default-src 'none'; style-src 'self'; img-src 'self'; font-src 'self'; script-src 'self'; connect-src 'self'; "
                    "form-action 'self'; frame-ancestors 'none'; base-uri 'none'"), *headers])
    return [body]


class PilotConflict(Exception):
    pass


def store(data, pilot):
    flags, fields = validate(data)
    # Publishing a leaderboard entry must never change the visibility of a
    # link previously shared without a pilot name.
    digest = hashlib.sha256(b"ranked\0" if pilot else b"")
    digest.update(data)
    key = digest.hexdigest()[:32]
    with closing(connect()) as db, db:
        db.execute("BEGIN IMMEDIATE")
        row = db.execute("SELECT pilot FROM runs WHERE id=?", (key,)).fetchone()
        if not row:
            used = db.execute("SELECT coalesce(sum(length(tape)),0) FROM runs").fetchone()[0]
            if used + len(data) > DISK_BUDGET:
                raise OverflowError("Replay storage is full.")
            db.execute("INSERT INTO runs(id,tape,flags,fields,pilot,status,created) VALUES(?,?,?,?,?,?,?)",
                       (key, data, flags, fields, pilot, "queued", int(time.time())))
        elif pilot and row["pilot"] and pilot != row["pilot"]:
            raise PilotConflict("This replay already has a leaderboard submission under another name.")
    return key


def worker(env, start, path):
    token = os.environ.get("REPLAY_WORKER_TOKEN", "")
    if not token or not hmac.compare_digest(env.get("HTTP_AUTHORIZATION", "").encode("latin1"), ("Bearer " + token).encode()):
        return reply(start, "403 Forbidden")
    now = int(time.time())
    with closing(connect()) as db, db:
        db.execute("BEGIN IMMEDIATE")
        if path == "/worker/next":
            job = db.execute("SELECT id,flags,fields,pilot FROM runs WHERE ((flags & 64) = 0 OR ?) AND (status='queued' OR "
                             "(status='checking' AND expires<=?) OR (status='ranked' AND ship IS NULL AND "
                             "(lease IS NULL OR expires<=?))) ORDER BY created,id LIMIT 1",
                             (env.get("HTTP_X_TERRA_REPLAY_VERSION") == "2", now, now)).fetchone()
            if not job:
                return reply(start, "204 No Content")
            lease = secrets.token_hex(16)
            db.execute("UPDATE runs SET status=CASE WHEN status='ranked' THEN status ELSE 'checking' END,lease=?,expires=? WHERE id=?",
                       (lease, now + 4 * 3600, job["id"]))
            return reply(start, "200 OK", json.dumps({"id": job["id"], "flags": job["flags"], "fields": job["fields"],
                                                    "ranked": bool(job["pilot"]), "lease": lease}), "application/json")
        match = re.fullmatch(r"/worker/(" + ID + ")/(" + ID + ")(/tape)?", path)
        if not match:
            return reply(start, "404 Not Found")
        key, lease, download = match.groups()
        row = db.execute("SELECT pilot,status FROM runs WHERE id=? AND lease=? AND status IN ('checking','ranked') AND expires>?",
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
        ship = None
        if result == b"failed":
            score, status = None, "failed"
        elif result == b"0":
            score, status = (0, "unranked") if row["pilot"] else (None, "shared")
        else:
            ranked = re.fullmatch(rb"([1-9][0-9]{0,9}):([1-4])", result)
            if not ranked or not row["pilot"] or int(ranked[1]) > 0xffffffff:
                raise ValueError("Invalid score or ship.")
            score, ship, status = int(ranked[1]), int(ranked[2]), "ranked"
        # Existing verified rows stay public during backfill. If rechecking cannot
        # identify a ship, retain the prior verified result in the combined view.
        if row["status"] == "ranked" and status != "ranked":
            db.execute("UPDATE runs SET ship=0,lease=NULL,expires=NULL WHERE id=?", (key,))
            return reply(start, "204 No Content")
        changed = db.execute("UPDATE runs SET score=?,ship=?,status=?,lease=NULL,expires=NULL WHERE id=? AND lease=?",
                             (score, ship, status, key, lease)).rowcount
        return reply(start, "204 No Content" if changed else "409 Conflict")


def app(env, start):
    path, method = env["PATH_INFO"], env["REQUEST_METHOD"]
    try:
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
            key = store(data, pilot)
            return reply(start, "200 OK", key, headers=[("Location", "/r/" + key)])
        if method not in ("GET", "HEAD"):
            return reply(start, "405 Method Not Allowed")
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
            if path in ("/", "/games/terra-diver"):
                filters = {k: v[0] for k, v in parse_qs(query).items() if k in ("edition", "ship", "page")}
                if (path == "/" and filters) or "page" in filters:
                    route = "/leaderboard" if "page" in filters else "/games/terra-diver"
                    location = route + "?" + urlencode(filters) + "#rankings"
                    return reply(start, "302 Found", headers=[("Location", location)])
            if path in ("/", "/poll"):
                voter, headers = poll.ballot(db, env)
                body = frontend.homepage(db, voter) if path == "/" else frontend.page("Community poll", poll.section(db, voter))
                return reply(start, "200 OK", body, "text/html; charset=utf-8", headers)
            if path == "/games/terra-diver":
                return reply(start, "200 OK", frontend.terra_diver(db, query), "text/html; charset=utf-8")
            if path == "/leaderboard":
                return reply(start, "200 OK", frontend.page(f"{frontend.GAME_TITLE} leaderboard", frontend.rankings(db, query)),
                             "text/html; charset=utf-8")
            if path == "/api/leaderboard":
                filters = parse_qs(query)
                version = filters.get("edition", ["all"])[0]
                ship = filters.get("ship", ["all"])[0]
                if version not in frontend.EDITIONS or (ship != "all" and ship not in frontend.SHIPS):
                    raise ValueError("Unknown edition or ship.")
                # Pilot names are printable ASCII and cannot contain tabs or newlines.
                extended = filters.get("format") == ["2"] or version == "enhanced"
                if version == "all" and not extended:
                    version = "originals"
                lines = [f'{row["score"]}\t{2 if row["flags"] & 64 else row["flags"] & 1}\t{row["ship"] or 0}\t{row["pilot"]}\n'
                         for row in frontend.score_rows(db, version, ship, 10)]
                return reply(start, "200 OK", ("TDS2\n" if extended else "TDS1\n") + "".join(lines), "text/plain; charset=utf-8")
            match = re.fullmatch(r"/r/(" + ID + r")(\.tdr)?", path)
            if match:
                key, download = match.groups()
                columns = "status,tape" if download else "flags,fields,pilot,status,score,ship,substr(tape,11,1) AS rules"
                row = db.execute(f"SELECT {columns} FROM runs WHERE id=?", (key,)).fetchone()
                if row and download:
                    if row["status"] in ("queued", "checking"):
                        return reply(start, "409 Conflict", "Replay verification is pending. Try again shortly.")
                    if row["status"] == "failed":
                        return reply(start, "422 Unprocessable Entity", "Replay playback could not be verified.")
                    return reply(start, "200 OK", row["tape"], "application/octet-stream",
                                 [("Content-Disposition", f'attachment; filename="Terra-Diver-{key}.tdr"')])
                if row:
                    seconds = round(row["fields"] / 60)
                    text = f'<p>{frontend.edition(row["flags"])} · {seconds // 60}m {seconds % 60}s</p>'
                    if row["flags"] & 64:
                        text += f'<p>{frontend.rule_summary(row)}</p>'
                    status = row["status"]
                    if status in ("queued", "checking"):
                        text += '<p>Checking playback. Refresh this page for the result.</p>'
                    elif status == "failed":
                        text += '<p>Playback could not be verified. This recording is unavailable.</p>'
                    elif row["pilot"]:
                        points = f'{row["score"]:,} points' if status == "ranked" else "No eligible player-one score"
                        ship = frontend.ship_name(row["ship"]) if status == "ranked" else ""
                        text += f'<p>{html.escape(row["pilot"])} · {points}' + (f' · {ship}' if ship else '') + '</p>'
                    if status in ("shared", "unranked", "ranked"):
                        text += (f'<a class="action" href="/r/{key}.tdr">Download replay</a> '
                                 '<p>Use Import copied link in the launcher or import the downloaded replay file.</p>')
                    if status != "failed":
                        text += '<button id="copy">Copy link</button><output></output><script src="/share.js"></script>'
                    return reply(start, "200 OK", frontend.page("Replay", '<div class="panel">' + text + '</div>'), "text/html; charset=utf-8")
        return reply(start, "404 Not Found", "Replay or page not found.")
    except ValueError as exc:
        return reply(start, "400 Bad Request", str(exc))
    except PilotConflict as exc:
        return reply(start, "409 Conflict", str(exc))
    except OverflowError as exc:
        return reply(start, "507 Insufficient Storage", str(exc))
