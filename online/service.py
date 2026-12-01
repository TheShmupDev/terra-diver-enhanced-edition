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
from contextlib import closing
from pathlib import Path

DB = os.environ.get("REPLAY_DB", "replays.sqlite3")
MAX_FIELDS = 6 * 60 * 60 * 60
MAX_BYTES = 14 + 9 * (MAX_FIELDS + 1)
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
        db.execute("""CREATE TABLE IF NOT EXISTS runs(
            id TEXT PRIMARY KEY, tape BLOB NOT NULL, flags INTEGER NOT NULL, fields INTEGER NOT NULL,
            pilot TEXT NOT NULL, status TEXT NOT NULL, score INTEGER, lease TEXT, expires INTEGER,
            created INTEGER NOT NULL)""")
        db.execute("CREATE INDEX IF NOT EXISTS rankings ON runs(status,flags,score DESC)")


def validate(data):
    if len(data) < 14 or (len(data) - 14) % 9 or data[:5] != b"TDRP\x01":
        raise ValueError("Choose a version 1 Terra Diver replay.")
    flags, fields = struct.unpack_from("<BI", data, 5)
    if flags > 15 or not 1 <= fields <= MAX_FIELDS:
        raise ValueError("Invalid replay options or duration.")
    view = memoryview(data)
    checksum = 2166136261
    for byte in view[:-4]:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    if checksum != int.from_bytes(data[-4:], "little"):
        raise ValueError("This replay is incomplete or damaged.")
    previous = -1
    for field, p1, p2, connected in struct.iter_unpack("<IHHB", view[10:-4]):
        if not previous < field <= fields or (p1 | p2) & 7 or connected > 1:
            raise ValueError("Invalid controller data.")
        previous = field
    return flags, fields


def reply(start, status, body=b"", kind="text/plain; charset=utf-8", headers=()):
    if isinstance(body, str):
        body = body.encode()
    start(status, [("Content-Type", kind), ("Content-Length", str(len(body))),
                   ("X-Content-Type-Options", "nosniff"), ("Referrer-Policy", "no-referrer"),
                   ("Cache-Control", "no-store"), ("Content-Security-Policy",
                    "default-src 'none'; style-src 'self'; script-src 'self'; connect-src 'self'; "
                    "form-action 'self'; frame-ancestors 'none'; base-uri 'none'"), *headers])
    return [body]


def page(title, body):
    return ('<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" '
            'content="width=device-width,initial-scale=1"><title>' + title +
            ' · Terra Diver</title><link rel="stylesheet" href="/style.css">'
            '<main><header><a href="/">Terra Diver</a><nav><a href="/leaderboard">Leaderboard</a></nav></header>'
            '<h1>' + title + '</h1>' + body + '</main></html>')


def edition(flags):
    return ("ST-V Arcade" if flags & 1 else "Sega Saturn") + (" · Ōbu" if flags & 2 else "")


def store(data, pilot):
    flags, fields = validate(data)
    key = hashlib.sha256(data).hexdigest()[:32]
    with closing(connect()) as db, db:
        db.execute("BEGIN IMMEDIATE")
        row = db.execute("SELECT pilot FROM runs WHERE id=?", (key,)).fetchone()
        if not row:
            used = db.execute("SELECT coalesce(sum(length(tape)),0) FROM runs").fetchone()[0]
            if used + len(data) > DISK_BUDGET:
                raise OverflowError("Replay storage is full.")
            db.execute("INSERT INTO runs(id,tape,flags,fields,pilot,status,created) VALUES(?,?,?,?,?,?,?)",
                       (key, data, flags, fields, pilot, "queued" if pilot else "shared", int(time.time())))
        elif pilot and not row["pilot"]:
            db.execute("UPDATE runs SET pilot=?,status='queued' WHERE id=?", (pilot, key))
    return key


def board(db):
    sections = []
    for flags in (0, 1, 2, 3):
        rows = db.execute("SELECT id,pilot,score FROM runs WHERE (flags & 3)=? AND status='ranked' "
                          "ORDER BY score DESC, created, id LIMIT 100", (flags,))
        items = "".join(f'<li><a href="/r/{r["id"]}">{html.escape(r["pilot"])}</a> '
                        f'<strong>{r["score"]:,}</strong></li>' for r in rows)
        sections.append(f'<section><h2>{edition(flags)}</h2>' +
                        ('<ol>' + items + '</ol>' if items else '<p>No verified scores yet.</p>') + '</section>')
    return page("Leaderboard", "<p>Highest player-one score reached during normal combat in each replay. "
                "Each entry links to the run that earned it.</p>" + "".join(sections))


def worker(env, start, path):
    token = os.environ.get("REPLAY_WORKER_TOKEN", "")
    if not token or not hmac.compare_digest(env.get("HTTP_AUTHORIZATION", ""), "Bearer " + token):
        return reply(start, "403 Forbidden")
    now = int(time.time())
    with closing(connect()) as db, db:
        db.execute("BEGIN IMMEDIATE")
        if path == "/worker/next":
            job = db.execute("SELECT id,flags,fields FROM runs WHERE status='queued' OR "
                             "(status='checking' AND expires<?) ORDER BY created,id LIMIT 1", (now,)).fetchone()
            if not job:
                return reply(start, "204 No Content")
            lease = secrets.token_hex(16)
            db.execute("UPDATE runs SET status='checking',lease=?,expires=? WHERE id=?",
                       (lease, now + 4 * 3600, job["id"]))
            return reply(start, "200 OK", json.dumps(dict(job) | {"lease": lease}), "application/json")
        match = re.fullmatch(r"/worker/(" + ID + ")/(" + ID + ")", path)
        if not match:
            return reply(start, "404 Not Found")
        size = int(env.get("CONTENT_LENGTH") or 0)
        if not 1 <= size <= 32:
            raise ValueError("Invalid verification result.")
        result = env["wsgi.input"].read(size)
        if result == b"failed":
            score, status = None, "failed"
        elif re.fullmatch(rb"[0-9]{1,10}", result) and int(result) <= 0xffffffff:
            score = int(result)
            status = "ranked" if score else "unranked"
        else:
            raise ValueError("Invalid score.")
        changed = db.execute("UPDATE runs SET score=?,status=?,lease=NULL,expires=NULL WHERE id=? AND lease=? "
                             "AND status='checking'", (score, status, *match.groups())).rowcount
        return reply(start, "204 No Content" if changed else "409 Conflict")


def app(env, start):
    path, method = env["PATH_INFO"], env["REQUEST_METHOD"]
    try:
        if method == "POST" and path.startswith("/worker/"):
            return worker(env, start, path)
        if method == "POST" and path == "/api/replays":
            if env.get("CONTENT_TYPE") != "application/octet-stream":
                return reply(start, "415 Unsupported Media Type")
            size = int(env.get("CONTENT_LENGTH") or 0)
            if not 14 <= size <= MAX_BYTES:
                return reply(start, "413 Payload Too Large", "Choose a .tdr replay within the six-hour limit.")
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
        if path in ("/style.css", "/share.js"):
            return reply(start, "200 OK", (STATIC / path[1:]).read_bytes(),
                         "text/css" if path.endswith("css") else "text/javascript")
        if path == "/":
            return reply(start, "200 OK", page("Share a replay", (STATIC / "upload.html").read_text()), "text/html; charset=utf-8")
        with closing(connect()) as db:
            if path == "/leaderboard":
                return reply(start, "200 OK", board(db), "text/html; charset=utf-8")
            match = re.fullmatch(r"/r/(" + ID + r")(\.tdr)?", path)
            if match:
                key, download = match.groups()
                columns = "tape" if download else "flags,fields,pilot,status,score"
                row = db.execute(f"SELECT {columns} FROM runs WHERE id=?", (key,)).fetchone()
                if row and download:
                    return reply(start, "200 OK", row["tape"], "application/octet-stream",
                                 [("Content-Disposition", f'attachment; filename="Terra-Diver-{key}.tdr"')])
                if row:
                    seconds = round(row["fields"] / 60)
                    text = f'<p>{edition(row["flags"])} · {seconds // 60}m {seconds % 60}s</p>'
                    if row["pilot"]:
                        notes = {"queued": "Waiting for verification", "checking": "Verifying score",
                                 "unranked": "No eligible player-one score", "failed": "Verification could not finish"}
                        status = f'{row["score"]:,} points' if row["status"] == "ranked" else notes[row["status"]]
                        text += f'<p>{html.escape(row["pilot"])} · {status}</p>'
                    text += (f'<a class="action" href="/r/{key}.tdr">Download replay</a> '
                             '<button id="copy">Copy link</button><output></output>'
                             '<p>Open Replays in the Terra Diver launcher and import the downloaded file, '
                             'or use Import link in a sharing-enabled launcher.</p><script src="/share.js"></script>')
                    return reply(start, "200 OK", page("Replay", text), "text/html; charset=utf-8")
        return reply(start, "404 Not Found", "Replay or page not found.")
    except ValueError as exc:
        return reply(start, "400 Bad Request", str(exc))
    except OverflowError as exc:
        return reply(start, "507 Insufficient Storage", str(exc))
