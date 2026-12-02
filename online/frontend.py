"""Public pages for ShmupDev's Terra Diver leaderboard and replay library."""
import html
import re
from pathlib import Path
from urllib.parse import parse_qs, urlencode

import poll

ROOT = Path(__file__).parent
GAME_TITLE = "Terra Diver Enhanced Edition"
ASSETS = {
    **{f"/assets/{key}-icon.png": "image/png" for key in ("toryu", "shiden", "hoga", "oubu")},
    "/assets/leaderboard-options.css": "text/css",
    "/assets/rank-hud.css": "text/css",
    "/assets/terra-diver-release.css": "text/css",
    "/assets/terra-diver.webp": "image/webp",
    "/assets/arcade-replay.webp": "image/webp",
    "/assets/terra-diver-rank-hud.png": "image/png",
    "/assets/BarlowCondensed-ExtraBoldItalic.ttf": "font/ttf",
    "/assets/BarlowCondensed-OFL.txt": "text/plain; charset=utf-8",
    "/style.css": "text/css",
    "/share.js": "text/javascript",
    "/leaderboard.js": "text/javascript",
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
<nav aria-label="Main navigation"><a href="/">Home</a><a href="/games/terra-diver-enhanced-edition">{GAME_TITLE}</a></nav></header>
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


DIFFICULTIES = {"all": "All levels", **{str(i): str(i) for i in range(1, 9)},
                "4": "4 (Arcade default on ST-V and Enhanced)", "5": "5 (Arcade equivalent on Saturn)"}


def difficulty_label(level, flags):
    if not level:
        return "Difficulty unverified"
    if flags & 1 and level == 4:
        return "Difficulty 4 (Arcade default)"
    if not flags & 1 and level == 5:
        return "Difficulty 5 (Arcade equivalent)"
    return f"Difficulty {level}"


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
    edition_filter = "" if version == "all" else " AND (flags & 65)=?"
    values = [] if version == "all" else [EDITION_FLAGS[version]]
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
    # Pick each pilot's edition record before assigning places, filtering and paging.
    query = f"""WITH attempts AS (
        SELECT id, flags & 65 AS edition, score, created,
               row_number() OVER (PARTITION BY flags & 65, pilot COLLATE NOCASE
                                  ORDER BY score DESC,created,id) AS personal_place
        FROM runs WHERE status='ranked'{edition_filter}
    ), positions AS (
        SELECT id, row_number() OVER (PARTITION BY edition ORDER BY score DESC,created,id) AS place
        FROM attempts WHERE personal_place=1
    ) SELECT id,place,pilot,score,flags,ship,difficulty,substr(tape,11,1) AS rules
      FROM positions JOIN runs USING(id)"""
    return db.execute(query + where + " ORDER BY score DESC,created,id LIMIT ? OFFSET ?", (*values, limit, offset)).fetchall()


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
            details += f' · Difficulty {row["difficulty"]}'
        position = f'{row["place"]}\t' if header != "TDS3" else ""
        if header == "TDS5":
            position += f'{row["ship"] or 0}\t'
        lines.append(f'{position}{row["id"]}\t{row["pilot"]}\t{row["score"]:,}\t{details}\n')
    return "".join(lines)


def rankings(db, query, *, top_ten=False):
    params = parse_qs(query)
    version = params.get("edition", ["all"])[0]
    ship = params.get("ship", ["all"])[0]
    settings = params.get("settings", ["all"])[0]
    version = version if version in EDITIONS else "all"
    ship = ship if ship in SHIPS else "all"
    difficulty = params.get("difficulty", ["all"])[0]
    page_value = params.get("page", ["1"])[0]
    page_no = max(1, int(page_value)) if not top_ten and re.fullmatch(r"[0-9]{1,8}", page_value) else 1
    route = "/games/terra-diver-enhanced-edition" if top_ten else "/leaderboard"

    def url(page=1, destination=route):
        choices = {"edition": version, "ship": ship, "settings": settings, "difficulty": difficulty}
        args = {k: v for k, v in choices.items() if v != "all"}
        if page != 1:
            args["page"] = str(page)
        return destination + ("?" + html.escape(urlencode(args)) if args else "") + "#rankings"

    groups = [
        ("edition", "Edition", {"all": "All editions", **EDITIONS}, version),
        ("ship", "Ship", {"all": "All ships", **{k: name for k, (_, name) in SHIPS.items()}}, ship),
        ("settings", "Settings", SETTINGS, settings),
        ("difficulty", "Difficulty", DIFFICULTIES, difficulty),
    ]
    fields = []
    for key, label, choices, selected in groups:
        options = "".join(f'<option value="{value}"{" selected" if value == selected else ""}>{name}</option>'
                          for value, name in choices.items())
        fields.append(f'<label>{label}<select name="{key}">{options}</select></label>')
    count = sum(selected != "all" for _, _, _, selected in groups)
    trigger = f"Filters ({count})" if count else "Filters"
    controls = (f'<button id="open-filters" type="button" aria-haspopup="dialog" hidden>{trigger}</button>'
                f'<details id="filter-options"><summary>{trigger}</summary>'
                f'<form class="board-filters" action="{route}#rankings" method="get">'
                + "".join(fields)
                + f'<div class="filter-actions"><button type="submit">Apply filters</button>'
                f'<a href="{route}#rankings">Clear filters</a></div></form></details>'
                '<dialog id="board-filter-dialog" aria-labelledby="filter-heading">'
                '<header><h3 id="filter-heading">Leaderboard filters</h3>'
                '<button type="button" aria-label="Close filters">Close</button></header></dialog>'
                '<script src="/leaderboard.js" defer></script>')

    offset = (page_no - 1) * 100
    rows = score_rows(db, version, ship, 10 if top_ten else 101, offset, settings=settings, difficulty=difficulty)
    if rows:
        entries = []
        for row in rows[:100]:
            place = row["place"]
            pilot = html.escape(row["pilot"])
            path = "/r/" + row["id"]
            options = ""
            if row["flags"] & 64:
                tip_id = "options-" + row["id"]
                options = (f' <details class="run-options" name="run-options">'
                           f'<summary aria-label="Enabled options for {pilot}" aria-describedby="{tip_id}">ⓘ</summary>'
                           f'<span id="{tip_id}" role="tooltip">{rule_summary(row)}</span></details>')
            entries.append(f'<tr><td>{place:02}</td><td><a href="{path}">{pilot}</a>{options}'
                           f'<small>{ship_icon(row["ship"])}{ship_name(row["ship"])} · {edition(row["flags"])} · {difficulty_label(row["difficulty"], row["flags"])}</small></td>'
                           f'<td class="points">{row["score"]:,}</td><td><a href="{path}.tdr" '
                           f'aria-label="Replay download for {pilot}">Replay ↓</a></td></tr>')
        results = ('<div class="score-table-scroll"><table aria-label="Verified scores"><thead><tr><th>Edition rank</th><th>Pilot / ship / edition</th>'
                   '<th class="points">Score</th><th>Download</th></tr></thead><tbody>'
                   + "".join(entries) + '</tbody></table></div>')
    else:
        results = ('<div class="empty"><h3>No verified scores yet</h3>'
                   '<p>Submit a run to put your pilot name on this board.</p>'
                   '<a class="text-link" href="/share">Submit a replay ↗</a></div>')
    pages = []
    if top_ten:
        pages.append(f'<a href="{url(destination="/leaderboard")}">Full leaderboard</a>')
    if page_no > 1:
        pages.append(f'<a href="{url(page_no - 1)}">Previous</a>')
    if len(rows) > 100:
        pages.append(f'<a href="{url(page_no + 1)}">Next</a>')
    if pages:
        results += '<nav class="filters" aria-label="Score pages">' + "".join(pages) + '</nav>'
    heading = "Top 10 leaderboard" if top_ten else "All verified scores"
    return (f'<section id="rankings"><h2 class="bar">{heading}</h2><div class="board">'
            + '<link rel="stylesheet" href="/assets/leaderboard-options.css">' + controls + results + '</div></section>')


def terra_diver(db, query):
    return page(GAME_TITLE, rankings(db, query, top_ten=True) + (ROOT / "terra-diver-guide.html").read_text()
                + (ROOT / "features.html").read_text()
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
        text += f'<p>{html.escape(row["pilot"])} · {points}' + (f' · {ship} · {difficulty_label(row["difficulty"], row["flags"])}' if ship else '') + '</p>'
    if status in ("shared", "unranked", "ranked"):
        text += f'<a class="action" href="/r/{replay_id}.tdr">Download replay</a>'
        text += '<p>Copy this share link and choose <strong>Replays → Import copied link</strong> in the launcher.</p>'
    if status != "failed":
        text += '<button id="copy">Copy link</button><output></output><script src="/share.js"></script>'
    return page("Replay", '<div class="panel">' + text + '</div>')
