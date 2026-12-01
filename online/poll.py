"""After-Mars-Matrix community ballot. Each browser can update its own vote."""
import hashlib
import hmac
import re
import secrets
from http.cookies import SimpleCookie, CookieError

POLL = "after-mars-matrix"
PATH = "/polls/" + POLL + "/vote"
CONFIRM_PATH = PATH + "/confirm"
COOKIE = "__Host-shmup-ballot"
CHOICES = {
    "battle-garegga": "Battle Garegga",
    "armed-police-batrider": "Armed Police Batrider",
    "border-down": "Border Down",
    "giga-wing": "Giga Wing",
}


def initialize(db):
    db.execute("CREATE TABLE IF NOT EXISTS poll_key(id INTEGER PRIMARY KEY CHECK(id=1), secret BLOB NOT NULL)")
    db.execute("INSERT OR IGNORE INTO poll_key VALUES(1,?)", (secrets.token_bytes(32),))
    db.execute("""CREATE TABLE IF NOT EXISTS poll_votes(
        poll TEXT NOT NULL, voter TEXT NOT NULL, choice TEXT NOT NULL, PRIMARY KEY(poll,voter))""")


def ballot(db, env, issue=False):
    cookie = SimpleCookie()
    try:
        cookie.load(env.get("HTTP_COOKIE", ""))
    except CookieError:
        pass
    token = cookie[COOKIE].value if COOKIE in cookie else ""
    key = db.execute("SELECT secret FROM poll_key WHERE id=1").fetchone()[0]

    def sign(voter):
        return hmac.new(key, voter.encode("ascii"), hashlib.sha256).hexdigest()

    if re.fullmatch(r"[0-9a-f]{32}\.[0-9a-f]{64}", token):
        voter, signature = token.split(".")
        if hmac.compare_digest(signature, sign(voter)):
            return voter, []
    if not issue:
        return None, []
    voter = secrets.token_hex(16)
    return voter, [("Set-Cookie", f"{COOKIE}={voter}.{sign(voter)}; Path=/; Max-Age=31536000; "
                                 "Secure; HttpOnly; SameSite=Lax")]


def record(db, voter, choice):
    if choice not in CHOICES:
        raise ValueError("Choose one of the four games on the ballot.")
    db.execute("""INSERT INTO poll_votes(poll,voter,choice) VALUES(?,?,?)
                  ON CONFLICT(poll,voter) DO UPDATE SET choice=excluded.choice""", (POLL, voter, choice))


def section(db, voter):
    # Fetch totals and this browser's selection in one consistent snapshot.
    rows = db.execute("""SELECT choice,count(*),max(voter=?) FROM poll_votes
                         WHERE poll=? GROUP BY choice""", (voter, POLL))
    totals = {choice: (count, selected) for choice, count, selected in rows}
    total = sum(count for count, selected in totals.values())
    options = []
    for choice, title in CHOICES.items():
        count, selected = totals.get(choice, (0, False))
        marked = '<small>Your vote</small>' if selected else ''
        options.append(f'<button type="submit" name="choice" value="{choice}" aria-pressed="{str(bool(selected)).lower()}">'
                       f'<span class="choice-title">{title} {marked}</span>'
                       f'<span class="tally">{count} {"vote" if count == 1 else "votes"}</span>'
                       f'<progress aria-hidden="true" max="{max(total, 1)}" value="{count}"></progress></button>')
    return f'''<section id="vote" aria-labelledby="poll-title"><h2 class="bar" id="poll-title">Vote for the next shmup recomp</h2>
<div class="panel"><p>Mars Matrix won the previous poll and is next in line. Which shmup should we recompile after it?</p>
<form class="ballot" method="post" action="{PATH}"><p>Choosing a game saves a voting cookie for up to one year so you can change your vote in this browser. Only totals are public. <a href="/privacy#voting">How voting works</a>.</p>
<div class="choices">{"".join(options)}</div><p class="vote-total">{total} total {"vote" if total == 1 else "votes"}</p>
</form></div></section>'''
