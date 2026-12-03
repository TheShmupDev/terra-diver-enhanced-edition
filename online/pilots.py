"""Passkey accounts and individually revocable leaderboard devices."""
import hashlib
import json
import os
import re
import secrets
import sqlite3
import time
from http.cookies import CookieError, SimpleCookie
from urllib.parse import urlsplit

from webauthn import (generate_authentication_options, generate_registration_options, options_to_json,
                      verify_authentication_response, verify_registration_response)
from webauthn.helpers.exceptions import WebAuthnException
from webauthn.helpers.structs import AuthenticatorSelectionCriteria, ResidentKeyRequirement, UserVerificationRequirement

ORIGIN = os.environ.get("PILOT_ORIGIN", "https://shmupdev.com")
RP = urlsplit(ORIGIN).hostname
SESSION = "__Host-terra-pilot"
FLOW = "__Host-terra-passkey"
NAME = re.compile(r"[A-Za-z0-9 ._-]{1,20}")
TOKEN = re.compile(r"[0-9a-f]{64}")
ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"


class Problem(Exception):
    def __init__(self, status, message):
        super().__init__(message)
        self.status = status


def digest(value):
    return hashlib.sha256(value.encode("ascii")).hexdigest()


def initialize(db):
    db.execute("""CREATE TABLE IF NOT EXISTS pilots(
        id TEXT PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE,
        credential BLOB UNIQUE, public_key BLOB, counter INTEGER DEFAULT 0, recovery TEXT UNIQUE)""")
    db.execute("CREATE TABLE IF NOT EXISTS pilot_sessions(token TEXT PRIMARY KEY, pilot TEXT NOT NULL, expires INTEGER NOT NULL)")
    db.execute("""CREATE TABLE IF NOT EXISTS pilot_devices(
        id INTEGER PRIMARY KEY AUTOINCREMENT, token TEXT NOT NULL UNIQUE, code TEXT UNIQUE, pilot TEXT, expires INTEGER, linked INTEGER,
        label TEXT NOT NULL)""")
    db.execute("""CREATE TABLE IF NOT EXISTS pilot_flows(
        token TEXT PRIMARY KEY, kind TEXT NOT NULL, pilot TEXT NOT NULL, name TEXT NOT NULL,
        challenge BLOB NOT NULL, recovery TEXT, expires INTEGER NOT NULL)""")
    if "pilot_id" not in {c[1] for c in db.execute("PRAGMA table_info(runs)")}:
        db.execute("ALTER TABLE runs ADD COLUMN pilot_id TEXT")
        db.execute("""INSERT INTO pilots(id,name) SELECT lower(hex(randomblob(16))),min(pilot)
                      FROM runs WHERE pilot!='' GROUP BY pilot COLLATE NOCASE""")
        db.execute("""UPDATE runs SET pilot_id=(SELECT id FROM pilots WHERE name=runs.pilot)
                      WHERE pilot!=''""")
    db.execute("CREATE INDEX IF NOT EXISTS runs_by_pilot ON runs(pilot_id)")
    db.execute("CREATE TABLE IF NOT EXISTS pilot_reviews(pilot TEXT, reviewed INTEGER, run_ids TEXT, reason TEXT)")


def cookie(name, token, seconds):
    return ("Set-Cookie", f"{name}={token}; Path=/; Max-Age={seconds}; Secure; HttpOnly; SameSite=Strict")


def cookie_token(env, name):
    raw = SimpleCookie()
    try:
        raw.load(env.get("HTTP_COOKIE", ""))
    except CookieError:
        return ""
    value = raw[name].value if name in raw else ""
    return digest(value) if TOKEN.fullmatch(value) else ""


def session(db, env):
    return db.execute("""SELECT p.* FROM pilot_sessions s JOIN pilots p ON p.id=s.pilot
                      WHERE s.token=? AND s.expires>?""", (cookie_token(env, SESSION), int(time.time()))).fetchone()


def require_session(db, env):
    pilot = session(db, env)
    if not pilot:
        raise Problem("401 Unauthorized", "Sign in with your passkey.")
    return pilot


def device_secret(env):
    value = env.get("HTTP_AUTHORIZATION", "").removeprefix("Bearer ")
    return digest(value) if TOKEN.fullmatch(value) else ""


def uploader(db, env):
    if env.get("HTTP_AUTHORIZATION"):
        pilot = db.execute("""SELECT p.* FROM pilot_devices d JOIN pilots p ON p.id=d.pilot
                           WHERE d.token=?""", (device_secret(env),)).fetchone()
    else:
        pilot = session(db, env) if env.get("HTTP_ORIGIN") == ORIGIN else None
    if not pilot:
        # Released launchers retain queued files on 503. A permanent 4xx deletes them.
        modern = env.get("HTTP_X_TERRA_ACCOUNT") == "1"
        raise Problem("401 Unauthorized" if modern else "503 Service Unavailable",
                      "Score saved locally. Link your pilot in the updated launcher to upload.")
    expected = env.get("HTTP_X_TERRA_OWNER")
    if expected and expected != pilot["id"]:
        raise Problem("401 Unauthorized", "Link the pilot that owns these scores.")
    return pilot


def clean_name(value):
    if not isinstance(value, str) or not NAME.fullmatch(value) or value.strip() != value:
        raise ValueError("Use 1–20 letters, numbers, spaces, dots, underscores or hyphens.")
    return value


def free_name(db, name, owner=""):
    if db.execute("SELECT 1 FROM pilots WHERE name=? AND id!=?", (name, owner)).fetchone():
        raise Problem("409 Conflict", "That name is reserved. Sign in to your pilot or choose another name.")


def limited(db, table):
    # Only pending challenges and pairings have a finite expiry in these tables.
    db.execute(f"DELETE FROM {table} WHERE expires<=?", (int(time.time()),))
    if db.execute(f"SELECT count(*) FROM {table} WHERE expires IS NOT NULL").fetchone()[0] >= 4096:
        raise Problem("429 Too Many Requests", "Please try again in a few minutes.")


def new_session(db, pilot):
    token = secrets.token_hex(32)
    ttl = 30 * 86400
    db.execute("DELETE FROM pilot_sessions WHERE expires<=?", (int(time.time()),))
    db.execute("INSERT INTO pilot_sessions VALUES(?,?,?)", (digest(token), pilot, int(time.time()) + ttl))
    return cookie(SESSION, token, ttl)


def start_flow(db, body):
    limited(db, "pilot_flows")
    kind = body.get("kind")
    name, recovery, pilot = "", None, ""
    if kind == "login":
        options = generate_authentication_options(rp_id=RP, user_verification=UserVerificationRequirement.REQUIRED)
    else:
        if kind == "recover":
            code = body.get("recovery", "")
            if not isinstance(code, str) or not re.fullmatch(r"[0-9a-f]{32}", code):
                raise ValueError("Enter the complete recovery code.")
            recovery = digest(code)
            row = db.execute("SELECT id,name FROM pilots WHERE recovery=?", (recovery,)).fetchone()
            if not row:
                raise ValueError("This recovery code is invalid or already used.")
            pilot, name = row
        elif kind == "create":
            name = clean_name(body.get("name"))
            free_name(db, name)
            pilot = secrets.token_hex(16)
        else:
            raise ValueError("Unknown passkey action.")
        options = generate_registration_options(
            rp_id=RP, rp_name="ShmupDev", user_id=bytes.fromhex(pilot), user_name=name,
            authenticator_selection=AuthenticatorSelectionCriteria(resident_key=ResidentKeyRequirement.REQUIRED,
                                                                  user_verification=UserVerificationRequirement.REQUIRED))
    flow = secrets.token_hex(32)
    db.execute("INSERT INTO pilot_flows VALUES(?,?,?,?,?,?,?)",
               (digest(flow), kind, pilot, name, options.challenge, recovery, int(time.time()) + 300))
    return json.loads(options_to_json(options)), [cookie(FLOW, flow, 300)]


def finish_flow(db, env, body):
    flow = db.execute("SELECT * FROM pilot_flows WHERE token=? AND expires>?",
                      (cookie_token(env, FLOW), int(time.time()))).fetchone()
    if not flow:
        raise ValueError("This sign-in expired. Please start again.")
    common = dict(expected_origin=ORIGIN, expected_rp_id=RP, expected_challenge=flow["challenge"],
                  require_user_verification=True)
    credential = body.get("credential")
    if not isinstance(credential, dict):
        raise ValueError("Passkey response missing.")
    recovery = None
    if flow["kind"] == "login":
        import base64
        cid = credential.get("rawId", "")
        if not isinstance(cid, str) or not re.fullmatch(r"[A-Za-z0-9_-]+", cid):
            raise ValueError("Invalid passkey.")
        row = db.execute("SELECT * FROM pilots WHERE credential=?",
                         (base64.urlsafe_b64decode(cid + "==="),)).fetchone()
        if not row:
            raise ValueError("This passkey is not registered.")
        result = verify_authentication_response(credential=credential, credential_public_key=row["public_key"],
                                                credential_current_sign_count=row["counter"], **common)
        pilot = row["id"]
        db.execute("UPDATE pilots SET counter=? WHERE id=?", (result.new_sign_count, pilot))
    else:
        result = verify_registration_response(credential=credential, **common)
        pilot, name = flow["pilot"], flow["name"]
        recovery = secrets.token_hex(16)
        values = (result.credential_id, result.credential_public_key, result.sign_count, digest(recovery))
        if flow["kind"] == "create":
            free_name(db, name)
            db.execute("INSERT INTO pilots(id,name,credential,public_key,counter,recovery) VALUES(?,?,?,?,?,?)",
                       (pilot, name, *values))
        else:
            changed = db.execute("""UPDATE pilots SET credential=?,public_key=?,counter=?,recovery=?
                                 WHERE id=? AND recovery=?""", (*values, pilot, flow["recovery"])).rowcount
            if not changed:
                raise ValueError("Recovery code already used.")
            db.execute("DELETE FROM pilot_devices WHERE pilot=?", (pilot,))
            db.execute("DELETE FROM pilot_sessions WHERE pilot=?", (pilot,))
    db.execute("DELETE FROM pilot_flows WHERE token=?", (flow["token"],))
    return {"recovery": recovery}, [new_session(db, pilot), cookie(FLOW, "", 0)]


def endpoint(db, env, action):
    if env["REQUEST_METHOD"] != "POST":
        raise Problem("405 Method Not Allowed", "Use POST.")
    now = int(time.time())
    if action not in ("me", "device/status"):
        db.execute("BEGIN IMMEDIATE")
    if action in ("device/start", "device/status"):
        if env.get("HTTP_ORIGIN") or env.get("HTTP_SEC_FETCH_SITE"):
            raise Problem("403 Forbidden", "Open the launcher to connect a device.")
        if action == "device/start":
            limited(db, "pilot_devices")
            token = secrets.token_hex(32)
            code = "".join(secrets.choice(ALPHABET) for _ in range(8))
            platform = env.get("HTTP_X_TERRA_PLATFORM", "")
            label = platform + " launcher" if platform in ("Windows", "macOS", "Linux") else "Terra Diver launcher"
            db.execute("INSERT INTO pilot_devices(token,code,expires,label) VALUES(?,?,?,?)",
                       (digest(token), code, now + 600, label))
            return f"{code}\n{token}", []
        row = db.execute("""SELECT d.expires,p.id,p.name FROM pilot_devices d LEFT JOIN pilots p ON d.pilot=p.id
                          WHERE token=?""", (device_secret(env),)).fetchone()
        if not row or (row["expires"] is not None and row["expires"] <= now):
            raise Problem("401 Unauthorized", "Device link expired or revoked.")
        return (f"{row['id']}\n{row['name']}" if row["id"] else "pending"), []

    if env.get("HTTP_ORIGIN") != ORIGIN or env.get("CONTENT_TYPE", "").split(";")[0] != "application/json":
        raise Problem("403 Forbidden", "Open the pilot page at ShmupDev.")
    length = int(env.get("CONTENT_LENGTH") or 0)
    if not 1 <= length <= 32768:
        raise ValueError("Invalid request size.")
    body = json.loads(env["wsgi.input"].read(length))
    if not isinstance(body, dict):
        raise ValueError("Invalid request.")
    if action == "start":
        return start_flow(db, body)
    if action == "finish":
        try:
            return finish_flow(db, env, body)
        except (WebAuthnException, sqlite3.IntegrityError) as exc:
            raise ValueError("Passkey verification failed. Please try again.") from exc
    if action == "me":
        p = session(db, env)
        if not p:
            return {"name": None}, []
        devices = db.execute("SELECT id,label,linked FROM pilot_devices WHERE pilot=? ORDER BY linked DESC",
                             (p["id"],)).fetchall()
        return {"name": p["name"], "id": p["id"], "devices": [dict(d) for d in devices]}, []
    p = require_session(db, env)
    if action == "approve":
        code = body.get("code", "")
        if not isinstance(code, str) or not re.fullmatch(r"[A-Z2-9]{8}", code):
            raise ValueError("Enter the eight-character code shown in your launcher.")
        changed = db.execute("""UPDATE pilot_devices SET pilot=?,code=NULL,expires=NULL,linked=?
                             WHERE code=? AND expires>? AND pilot IS NULL""", (p["id"], now, code, now)).rowcount
        if not changed:
            raise ValueError("This code expired or was already used. Start a new link in the launcher.")
    elif action == "revoke":
        device_id = body.get("id")
        if type(device_id) is not int or not 0 < device_id < 2**63:
            raise ValueError("Choose a linked device.")
        db.execute("DELETE FROM pilot_devices WHERE id=? AND pilot=?", (device_id, p["id"]))
    elif action == "rename":
        name = clean_name(body.get("name"))
        free_name(db, name, p["id"])
        db.execute("UPDATE pilots SET name=? WHERE id=?", (name, p["id"]))
        db.execute("UPDATE runs SET pilot=? WHERE pilot_id=?", (name, p["id"]))
    elif action == "logout":
        db.execute("DELETE FROM pilot_sessions WHERE token=?", (cookie_token(env, SESSION),))
        return {}, [cookie(SESSION, "", 0)]
    else:
        raise Problem("404 Not Found", "Unknown pilot action.")
    return {}, []
