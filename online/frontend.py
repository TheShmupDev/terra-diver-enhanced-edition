"""Public pages for ShmupDev's Terra Diver leaderboard and replay library."""
import html
import re
from pathlib import Path
from urllib.parse import parse_qs, urlencode

import poll

ROOT = Path(__file__).parent
GAME_TITLE = "Terra Diver Enhanced Edition"
SAMPLE_ID = "e3b7d71bafeb6f34aedfb9797fb44730"
ASSETS = {
    **{f"/assets/{key}-icon.png": "image/png" for key in ("toryu", "shiden", "hoga", "oubu")},
    "/assets/rank-hud.css": "text/css",
    "/assets/terra-diver-release.css": "text/css",
    "/assets/terra-diver.webp": "image/webp",
    "/assets/arcade-replay.webp": "image/webp",
    "/assets/terra-diver-rank-hud.png": "image/png",
    "/assets/BarlowCondensed-ExtraBoldItalic.ttf": "font/ttf",
    "/assets/BarlowCondensed-OFL.txt": "text/plain; charset=utf-8",
    "/style.css": "text/css",
    "/share.js": "text/javascript",
    "/news.js": "text/javascript",
}


def page(title, body):
    label = html.escape(title)
    browser_title = "ShmupDev" if title == "Home" else f"{label} · ShmupDev"
    if title == GAME_TITLE:
        browser_title = label
    return f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>{browser_title}</title><link rel="stylesheet" href="/style.css"></head><body>
<a href="#main" class="skip">Skip to content</a>
<header class="mast"><a href="/" class="site-name">ShmupDev</a>
<nav aria-label="Main navigation"><a href="/">Home</a><a href="/games/terra-diver">{GAME_TITLE}</a></nav></header>
<main id="main" tabindex="-1"><h1>{label}</h1>{body}</main>
<footer><nav aria-label="Site information"><a href="/privacy">Privacy and cookies</a>
<a href="/accessibility">Accessibility and feedback</a></nav></footer></body></html>'''


def edition(flags):
    if flags & 64:
        label = "Enhanced Edition"
    else:
        label = "ST-V Arcade" if flags & 1 else "Sega Saturn"
    if flags & 2:
        label += " · Ōbu variant"
    elif flags & 16:
        label += " · Four-ship roster"
    label += " · Slowdown off" if flags & 32 else " · Slowdown on"
    if flags & 8:
        label += " · Reduced sprite lag" if flags & 1 else " · Reduced input lag"
    return label


SHIPS = {"toryu": (1, "Toryū"), "shiden": (2, "Shiden"), "hoga": (3, "Hōga"), "oubu": (4, "Ōbu")}
EDITIONS = {"enhanced": "Enhanced Edition", "stv": "ST-V Arcade", "saturn": "Sega Saturn"}
SETTINGS = {"all": "All settings", "original": "Original roster and timing",
            "slowdown": "Slowdown on", "no-slowdown": "Slowdown off",
            "four-ships": "Four-ship roster", "reduced-lag": "Reduced lag",
            "bonus-step": "Bonus step fix", "bonus-cap": "32,000 bonus cap", "bomb-stock": "Extended bomb stock"}
EDITION_FLAGS = {"saturn": 0, "stv": 1, "enhanced": 65}


def board_edition(params):
    # Earlier launchers requested an aggregate board. Serve one real board.
    version = params.get("edition", ["stv"])[0]
    return "stv" if version == "all" else version


DIFFICULTIES = {"all": "All levels", **{str(i): str(i) for i in range(1, 9)}}


def difficulty_label(level):
    return f"Difficulty {level}" if level else "Difficulty unverified"


def ship_icon(ship):
    for key, (number, _) in SHIPS.items():
        if ship == number:
            return f'<img src="/assets/{key}-icon.png" width="28" height="26" alt=""> '
    return ""


def ship_name(ship):
    return next((name for number, name in SHIPS.values() if number == ship), "Ship unconfirmed")


def rule_summary(row):
    rules = row["rules"][0]
    labels = ("bonus step fix", "32,000 bonus cap", "extended bomb stock", "Saturn music", "Saturn bullets")
    active = [label for bit, label in enumerate(labels) if rules & (1 << bit)]
    return "Enabled options: " + (", ".join(active) if active else "none")


def score_rows(db, version, ship, limit, offset=0, *, settings="all", difficulty="all"):
    conditions = []
    values = [EDITION_FLAGS[version]]
    if difficulty not in DIFFICULTIES:
        raise ValueError("Unknown difficulty.")
    if difficulty != "all":
        conditions.append("difficulty=?")
        values.append(int(difficulty))
    if settings not in SETTINGS:
        raise ValueError("Unknown replay settings filter.")
    if settings == "original":
        # Only the edition and English-language flags may be set. Filter
        # before sorting and limiting, including scores verified by older workers.
        conditions.extend(("flags IN (0,1,4,5)", "ship BETWEEN 1 AND 3"))
    elif settings in ("slowdown", "no-slowdown"):
        conditions.append("(flags & 32)=?")
        values.append(32 if settings == "no-slowdown" else 0)
    elif settings in ("four-ships", "reduced-lag"):
        conditions.append("(flags & ?) != 0")
        values.append(18 if settings == "four-ships" else 8)
    elif settings in ("bonus-step", "bonus-cap", "bomb-stock"):
        bit = {"bonus-step": 1, "bonus-cap": 2, "bomb-stock": 4}[settings]
        conditions.append("(flags & 64)!=0 AND hex(substr(tape,11,1)) IN (" +
                          ",".join(f"'{value:02X}'" for value in range(32) if value & bit) + ")")
    if ship != "all":
        conditions.append("ship=?")
        values.append(SHIPS[ship][0])
    where = " WHERE " + " AND ".join(conditions) if conditions else ""
    # Compute the edition position first, then filter and paginate the visible rows.
    query = """WITH positions AS (
        SELECT id, row_number() OVER (ORDER BY score DESC,created,id) AS place
        FROM runs WHERE status='ranked' AND (flags & 65)=?
    ) SELECT id,place,pilot,score,flags,ship,difficulty,substr(tape,11,1) AS rules
      FROM positions JOIN runs USING(id)"""
    return db.execute(query + where + " ORDER BY place LIMIT ? OFFSET ?", (*values, limit, offset)).fetchall()


def launcher_rankings(db, query):
    params = parse_qs(query)
    page = params.get("page", ["1"])[0]
    if not re.fullmatch(r"[1-9][0-9]{0,7}", page):
        raise ValueError("Invalid leaderboard page.")
    version = board_edition(params)
    ship = params.get("ship", ["all"])[0]
    if version not in EDITIONS or (ship != "all" and ship not in SHIPS):
        raise ValueError("Unknown edition or ship.")
    rows = score_rows(db, version, ship, 101, (int(page) - 1) * 100, settings=params.get("settings", ["all"])[0],
                      difficulty=params.get("difficulty", ["all"])[0])
    header = "TDS4" if params.get("format") == ["single-credit"] else "TDS3"
    if header == "TDS4" and params.get("levels") == ["1"]:
        header = "TDS5"
    lines = [f"{header}\t{int(len(rows) > 100)}\n"]
    for row in rows[:100]:
        details = f'{ship_name(row["ship"])} · {edition(row["flags"])}'
        if row["flags"] & 64:
            details += " · " + rule_summary(row)
        if row["difficulty"]:
            details += " · " + difficulty_label(row["difficulty"])
        position = f'{row["place"]}\t' if header != "TDS3" else ""
        if header == "TDS5":
            position += f'{row["ship"] or 0}\t'
        lines.append(f'{position}{row["id"]}\t{row["pilot"]}\t{row["score"]:,}\t{details}\n')
    return "".join(lines)


def rankings(db, query, *, top_ten=False):
    params = parse_qs(query)
    version = board_edition(params)
    ship = params.get("ship", ["all"])[0]
    settings = params.get("settings", ["all"])[0]
    version = version if version in EDITIONS else "stv"
    ship = ship if ship in SHIPS else "all"
    difficulty = params.get("difficulty", ["all"])[0]
    page_value = params.get("page", ["1"])[0]
    page_no = max(1, int(page_value)) if not top_ten and re.fullmatch(r"[0-9]{1,8}", page_value) else 1
    route = "/games/terra-diver" if top_ten else "/leaderboard"

    def url(version, ship, page=1, destination=route, mode=settings, level=difficulty):
        choices = {"edition": version, "ship": ship, "settings": mode, "difficulty": level}
        args = {k: v for k, v in choices.items() if v != "all"}
        if page != 1:
            args["page"] = str(page)
        return destination + ("?" + html.escape(urlencode(args)) if args else "") + "#rankings"

    def filters(label, choices, selected, links):
        items = []
        for key, name in choices.items():
            current = ' aria-current="true"' if key == selected else ""
            items.append(f'<a href="{links(key)}"{current}>{name}</a>')
        return (f'<nav class="filters" aria-label="Filter leaderboard by {label}"><b>{label}</b>'
                + "".join(items) + "</nav>")

    controls = filters("edition", EDITIONS, version, lambda key: url(key, ship))
    controls += filters("ship", {"all": "All ships", **{k: name for k, (_, name) in SHIPS.items()}},
                        ship, lambda key: url(version, key))
    controls += filters("settings", SETTINGS, settings, lambda key: url(version, ship, mode=key))
    controls += filters("difficulty", DIFFICULTIES, difficulty, lambda key: url(version, ship, level=key))
    if ship != "all" or settings != "all" or difficulty != "all":
        controls += f'<a class="text-link" href="{url(version, "all", mode="all", level="all")}">Clear filters</a>'

    offset = (page_no - 1) * 100
    rows = score_rows(db, version, ship, 10 if top_ten else 101, offset, settings=settings, difficulty=difficulty)
    if rows:
        entries = []
        for row in rows[:100]:
            place = row["place"]
            pilot = html.escape(row["pilot"])
            path = "/r/" + row["id"]
            rules = f'<small>{rule_summary(row)}</small>' if row["flags"] & 64 else ""
            entries.append(f'<tr><td>{place:02}</td><td><a href="{path}">{pilot}</a>'
                           f'<small>{ship_icon(row["ship"])}{ship_name(row["ship"])} · {edition(row["flags"])} · {difficulty_label(row["difficulty"])}</small>{rules}</td>'
                           f'<td class="points">{row["score"]:,}</td><td><a href="{path}.tdr" '
                           f'aria-label="Replay download for {pilot}">Replay ↓</a></td></tr>')
        results = ('<table aria-label="Verified scores"><thead><tr><th>Rank</th><th>Pilot / ship / edition</th>'
                   '<th class="points">Score</th><th>Download</th></tr></thead><tbody>'
                   + "".join(entries) + '</tbody></table>')
    else:
        results = ('<div class="empty"><h3>No verified scores yet</h3>'
                   '<p>Submit a run to put your pilot name on this board.</p>'
                   '<a class="text-link" href="/share">Submit a replay ↗</a></div>')
    pages = []
    if top_ten:
        pages.append(f'<a href="{url(version, ship, destination="/leaderboard")}">Full leaderboard</a>')
    if page_no > 1:
        pages.append(f'<a href="{url(version, ship, page_no - 1)}">Previous</a>')
    if len(rows) > 100:
        pages.append(f'<a href="{url(version, ship, page_no + 1)}">Next</a>')
    if pages:
        results += '<nav class="filters" aria-label="Score pages">' + "".join(pages) + '</nav>'
    heading = "Top 10 leaderboard" if top_ten else "All verified scores"
    return (f'<section id="rankings"><h2 class="bar">{heading}</h2><div class="board">'
            + controls + results + '</div></section>')


def sample_replay(db):
    # This published demonstration is the only unlisted tape promoted by the site.
    available = db.execute("SELECT 1 FROM runs WHERE id=? AND status='shared'", (SAMPLE_ID,)).fetchone()
    if not available:
        return ""
    return f'''<section><h2 class="bar">Sample replay</h2><div class="panel">
<strong>ST-V Arcade, Stage 1</strong> · 90 seconds. In the launcher, open <strong>Replays → Online leaderboard</strong> and choose <strong>Watch</strong> beside the sample.
<p><a href="/r/{SAMPLE_ID}.tdr" download>Download replay</a> · <a href="/r/{SAMPLE_ID}">Replay page</a></p>
</div></section>'''


def terra_diver(db, query):
    return page(GAME_TITLE, rankings(db, query, top_ten=True) + (ROOT / "terra-diver-guide.html").read_text()
                + sample_replay(db) + (ROOT / "features.html").read_text()
                + (ROOT / "terra-diver-how-to-play.html").read_text())


def homepage(db, voter):
    home = (ROOT / "home.html").read_text().replace("<!-- terra-diver-release -->", (ROOT / "terra-diver-release.html").read_text())
    home = home.replace("<!-- home-ethos -->", (ROOT / "home-ethos.html").read_text())
    return page("Home", home + poll.section(db, voter))


def replay_details(replay_id, row):
    seconds = round(row["fields"] / 60)
    text = f'<p>{edition(row["flags"])} · {seconds // 60}m {seconds % 60}s</p>'
    if row["flags"] & 64:
        text += f'<p>{rule_summary(row)}</p>'
    status = row["status"]
    if status in ("queued", "checking"):
        text += '<p>Checking playback. Refresh this page for the result.</p>'
    elif status == "failed":
        text += '<p>Playback could not be verified. This recording is unavailable.</p>'
    elif row["pilot"]:
        points = f'{row["score"]:,} points' if status == "ranked" else "No eligible player-one score"
        ship = ship_name(row["ship"]) if status == "ranked" else ""
        text += f'<p>{html.escape(row["pilot"])} · {points}' + (f' · {ship} · {difficulty_label(row["difficulty"])}' if ship else '') + '</p>'
    if status in ("shared", "unranked", "ranked"):
        text += f'<a class="action" href="/r/{replay_id}.tdr">Download replay</a>'
        if status == "ranked" or replay_id == SAMPLE_ID:
            text += '<p>Open <strong>Replays → Online leaderboard</strong> in the launcher and choose <strong>Watch</strong> beside this run.</p>'
        else:
            text += '<p>Copy this share link and choose <strong>Replays → Import copied link</strong> in the launcher.</p>'
    if status != "failed":
        text += '<button id="copy">Copy link</button><output></output><script src="/share.js"></script>'
    return page("Replay", '<div class="panel">' + text + '</div>')
