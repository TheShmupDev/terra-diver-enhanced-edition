"""Exercise real passkey ceremonies and two launcher grants on a disposable, local origin."""
import json
import re
from pathlib import Path
import sqlite3
import tempfile
from threading import Thread
from contextlib import closing
from wsgiref.simple_server import make_server, WSGIRequestHandler
from urllib.request import Request, urlopen
from urllib.error import HTTPError

from playwright.sync_api import sync_playwright, expect
from online_replays import service, tape
import pilots
import review_pilot


class Quiet(WSGIRequestHandler):
    def log_message(self, *args):
        pass


def exercise(browser, origin, root):
    def post(path, data=b"", **headers):
        try:
            with urlopen(Request(origin + path, data=data, headers=headers)) as resp:
                return resp.status, resp.read().decode()
        except HTTPError as exc:
            return exc.code, exc.read().decode()

    def launcher():
        status, raw = post("/api/pilot/device/start")
        assert status == 200
        code, token = raw.splitlines()
        return code, {"Authorization": "Bearer " + token}

    def upload(headers, field):
        return post("/api/replays", tape(events=((field, 0x800, 0, 0), (3050, 0x400, 0, 0))),
                    **{"Content-Type": "application/octet-stream", "X-Terra-Pilot": "Edited local name", **headers})

    code1, dev1 = launcher()
    code2, dev2 = launcher()
    assert upload({}, 44)[0] == 503 and upload({"X-Terra-Account":"1"}, 44)[0] == 401
    page = browser.new_page()
    page.set_default_timeout(6000)
    session = page.context.new_cdp_session(page)
    session.send("WebAuthn.enable")
    session.send("WebAuthn.addVirtualAuthenticator", {"options":{
        "protocol":"ctap2", "transport":"internal", "hasResidentKey":True,
        "hasUserVerification":True, "isUserVerified":True, "automaticPresenceSimulation":True}})
    page.goto(origin + "/pilot#code=" + code1 + "&name=Orbit")
    page.locator("#create button").click()
    expect(page.locator("#recovery-code")).to_have_text(re.compile("[0-9a-f]{32}"))
    recovery = page.locator("#recovery-code").inner_text()
    page.locator("#saved").click()
    page.locator("#link button").click()
    expect(page.locator("#devices li")).to_have_count(1)
    page.locator("#link input").fill(code2)
    page.locator("#link button").click()
    expect(page.locator("#devices li")).to_have_count(2)
    one = post("/api/pilot/device/status", **dev1)
    assert one == post("/api/pilot/device/status", **dev2) and one[1].endswith("\nOrbit")
    key = upload(dev1, 45)[1]
    assert upload(dev2, 45) == (200, key)
    with closing(service.connect()) as db:
        assert db.execute("SELECT pilot FROM runs WHERE id=?", (key,)).fetchone()[0] == "Orbit"
    page.locator("#account summary").click()
    page.locator("#rename input").fill("Nova")
    page.locator("#rename button").click()
    expect(page.locator("#pilot-name")).to_have_text("Nova")
    expect(page.locator("#score-history")).to_have_attribute("href", re.compile(r"/pilots/[0-9a-f]{32}"))
    with closing(service.connect()) as db:
        assert db.execute("SELECT pilot FROM runs WHERE id=?", (key,)).fetchone()[0] == "Nova"
    page.locator("#devices button").first.click()
    expect(page.locator("#devices li")).to_have_count(1)
    assert sorted(post("/api/pilot/device/status", **d)[0] for d in (dev1, dev2)) == [200, 401]
    page.locator("#logout").click()
    page.locator("#create input").fill("nOVA")
    page.locator("#create button").click()
    expect(page.locator("#status")).to_contain_text("reserved")
    page.locator("#login").click()
    expect(page.locator("#pilot-name")).to_have_text("Nova")
    page.goto(origin + "/share")
    expect(page.locator("#pilot-label")).to_have_text("Playing as Nova")
    page.locator('input[type=file]').set_input_files({"name":"guest.tdr","mimeType":"application/octet-stream","buffer":tape()})
    page.locator('input[name="ranked"]').check()
    page.get_by_role("button",name="Get share link").click()
    page.wait_for_url("**/r/*")
    with closing(service.connect()) as db:
        assert db.execute("SELECT pilot FROM runs WHERE id=?", (page.url.split("/")[-1],)).fetchone()[0] == "Nova"
    page.goto(origin + "/pilot")
    page.locator("#logout").click()
    page.locator("#signin summary").click()
    page.locator("#recover input").fill(recovery)
    page.locator("#recover button").click()
    expect(page.locator("#backup")).to_be_visible()
    assert page.locator("#recovery-code").inner_text() != recovery
    assert all(post("/api/pilot/device/status", **d)[0] == 401 for d in (dev1, dev2))
    assert post("/api/pilot/start", json.dumps({"kind":"recover","recovery":recovery}).encode(),
                Origin=origin, **{"Content-Type":"application/json"})[0] == 400
    with closing(service.connect()) as db, db:
        legacy_id = db.execute("SELECT id FROM runs WHERE pilot='Legacy'").fetchone()[0]
        review_pilot.grant(db, "Legacy", [legacy_id], "Fixture ownership review", root / "claim")
    page.locator("#logout").click()
    page.locator("#create input").fill("LEGACY")
    page.locator("#create button").click()
    expect(page.locator("#status")).to_contain_text("reserved")
    page.goto(origin + "/pilot#claim=" + (root / "claim").read_text().strip())
    expect(page.locator("#recover button")).to_have_text("Claim pilot with a passkey")
    assert "#" not in page.url
    page.locator("#recover button").click()
    expect(page.locator("#pilot-name")).to_have_text("Legacy")
    with closing(service.connect()) as db, db:
        review_pilot.move_reviewed_runs(db, "Old Alias", "Legacy", ["b" * 32], "Fixture ownership review")
        assert db.execute("SELECT count(DISTINCT pilot_id) FROM runs WHERE pilot='Legacy'").fetchone()[0] == 1
        assert db.execute("SELECT count(*) FROM runs WHERE pilot='Legacy'").fetchone()[0] == 2
    page.close()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp, make_server("127.0.0.1", 0, service.app, handler_class=Quiet) as server:
        root = Path(tmp)
        service.DB = str(root / "scores.db")
        with closing(sqlite3.connect(service.DB)) as db, db:
            db.execute("CREATE TABLE runs(id TEXT PRIMARY KEY,tape BLOB,flags INTEGER,fields INTEGER,pilot TEXT,status TEXT,score INTEGER,lease TEXT,expires INTEGER,created INTEGER)")
            db.execute("INSERT INTO runs VALUES(?,x'00',65,100,'Legacy','ranked',100,NULL,NULL,1)", ("a"*32,))
            db.execute("INSERT INTO runs VALUES(?,x'00',65,100,'Old Alias','ranked',300,NULL,NULL,2)", ("b"*32,))
            db.execute("PRAGMA user_version=3")
        service.initialize()
        pilots.RP, pilots.ORIGIN = "localhost", f"http://localhost:{server.server_port}"
        Thread(target=server.serve_forever, daemon=True).start()
        try:
            with sync_playwright() as pw:
                browser = pw.chromium.launch(channel="chrome", headless=True)
                exercise(browser, pilots.ORIGIN, root)
                browser.close()
        finally:
            server.shutdown()
    print("Passkey creation, login, web submission, two linked devices, rename, revocation, recovery and reviewed legacy claim passed.")
