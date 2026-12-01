"""Check anonymous voting, vote changes and persisted poll totals."""
import io
import tempfile
from pathlib import Path
from http.cookies import SimpleCookie
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "online"))
import service
import poll


def request(cookie="", choice=None, confirm=False):
    headers = {}
    data = ("choice=" + choice).encode() if choice is not None else b""
    env = dict(PATH_INFO="/" if choice is None else (poll.CONFIRM_PATH if confirm else poll.PATH), REQUEST_METHOD="GET" if choice is None else "POST",
               HTTP_COOKIE=cookie, CONTENT_TYPE="application/x-www-form-urlencoded", CONTENT_LENGTH=str(len(data)))
    env["wsgi.input"] = io.BytesIO(data)
    status = []
    def start(code, entries):
        status.append(code[:3])
        headers.update(entries)
    return status, headers, b"".join(service.app(env, start)).decode()


def new_browser():
    _, headers, body = request()
    assert all(name in body for name in list(poll.CHOICES.values()) + ["Mars Matrix"])
    assert "Set-Cookie" not in headers
    code, headers, _ = request(choice="border-down")
    assert code == ["307"] and headers["Location"] == poll.CONFIRM_PATH
    cookie = SimpleCookie(headers["Set-Cookie"])[poll.COOKIE]
    return poll.COOKIE + "=" + cookie.value


with tempfile.TemporaryDirectory() as folder:
    service.DB = str(Path(folder) / "poll.sqlite")
    service.initialize()
    a, b = new_browser(), new_browser()
    assert "0 total votes" in request(a)[2]
    for option in ("battle-garegga", "battle-garegga", "border-down"):
        code, headers, _ = request(a, option)
        assert code == ["303"] and headers["Location"] == "/#vote"
    assert request(a, "invalid")[0] == ["400"]
    assert request("", "giga-wing", confirm=True)[0] == ["403"]
    assert request(a + "x", "giga-wing", confirm=True)[0] == ["403"]
    assert request(b, "armed-police-batrider", confirm=True)[0] == ["303"]
    service.initialize()
    body = request(a)[2]
    assert "2 total votes" in body and 'value="border-down" aria-pressed="true"' in body
    assert 'value="armed-police-batrider" aria-pressed="true"' in request(b)[2]
print("Poll creation, duplicate clicks, changes, independent ballots and restart persistence passed.")
