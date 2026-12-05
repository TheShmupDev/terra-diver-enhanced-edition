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
    "/assets/terra-diver-download.js": "text/javascript",
    "/assets/terra-diver-release.css": "text/css",
    "/assets/terra-diver-logo.png": "image/png",
    "/assets/terra-diver.webp": "image/webp",
    "/assets/arcade-replay.webp": "image/webp",
    "/assets/terra-diver-rank-hud.png": "image/png",
    "/assets/BarlowCondensed-ExtraBoldItalic.ttf": "font/ttf",
    "/assets/BarlowCondensed-OFL.txt": "text/plain; charset=utf-8",
    "/style.css": "text/css",
    "/pilot.js": "text/javascript",
    "/share.js": "text/javascript",
    "/leaderboard.js": "text/javascript",
    "/news.js": "text/javascript",
}


def replay_actions(replay_id, pilot=""):
    pilot = html.escape(pilot)
    watch = f"Watch {pilot} in Terra Diver" if pilot else "Watch replay in Terra Diver"
    download = f"Replay download for {pilot}" if pilot else "Download replay"
    svg = '<svg width="24" height="24" viewBox="0 0 24 24" aria-hidden="true" focusable="false">'
    return ('<span class="replay-actions">'
            f'<a class="replay-watch" href="terradiver://watch/{replay_id}" aria-label="{watch}" title="{watch}">{svg}'
            '<circle cx="12" cy="12" r="9.5" fill="none" stroke="currentColor" stroke-width="2"/>'
            '<path d="M10 7.5v9l6.5-4.5z" fill="currentColor"/></svg></a>'
            f'<a class="replay-download" href="/r/{replay_id}.tdr" aria-label="{download}" title="Download replay">{svg}'
            '<path d="M12 2.5v12m-4.5-4.5 4.5 4.5 4.5-4.5M2.5 16v5.5h19V16" fill="none" '
            'stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg></a></span>')


def page(title, body):
    label = html.escape(title)
    browser_title = "ShmupDev" if title == "Home" else f"{label} · ShmupDev"
    heading = f"<h1>{label}</h1>"
    if title == GAME_TITLE:
        heading = (ROOT / "terra-diver-heading.html").read_text().strip()
        browser_title = label
    return f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>{browser_title}</title><link rel="stylesheet" href="/style.css"></head><body>
<a href="#main" class="skip">Skip to content</a>
<header class="mast"><div class="mast-top"><a href="/" class="site-name">ShmupDev</a>
<a class="pilot-link" href="/pilot" aria-label="Your pilot" title="Your pilot">
<svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true" focusable="false">
<circle cx="12" cy="12" r="9.5"/><circle cx="12" cy="9" r="3"/>
<path d="M5.6 18.8a6.7 6.7 0 0 1 12.8 0"/></svg></a></div>
<nav aria-label="Main navigation"><a href="/">Home</a><a href="/games/terra-diver-enhanced-edition">{GAME_TITLE}</a></nav></header>
<main id="main" tabindex="-1">{heading}{body}</main>
<footer><nav aria-label="Site information"><a href="/privacy">Privacy and cookies</a>
<a href="/accessibility">Accessibility and feedback</a></nav></footer></body></html>'''


def edition_label(flags):
    if flags & 64:
        label = "Enhanced Edition"
    else:
        label = "ST-V Arcade" if flags & 1 else "Sega Saturn"
    if flags & 2:
        label += " · Ōbu variant"
    elif flags & 16:
        label += " · Four-ship roster"
    return label


def timing_label(flags):
    label = "Slowdown off" if flags & 32 else "Slowdown on"
    if flags & 8:
        label += " · Reduced sprite lag" if flags & 1 else " · Reduced input lag"
    return label


def edition(flags):
    return edition_label(flags) + " · " + timing_label(flags)


SHIPS = {"toryu": (1, "Toryū"), "shiden": (2, "Shiden"), "hoga": (3, "Hōga"), "oubu": (4, "Ōbu")}
EDITIONS = {"arcade": "Arcade", "enhanced": "Enhanced Edition", "stv": "ST-V Arcade", "saturn": "Sega Saturn"}
SETTINGS = {"all": "All settings", "original": "Original roster and timing",
            "slowdown": "Slowdown on", "no-slowdown": "Slowdown off",
            "four-ships": "Four-ship roster", "reduced-lag": "Reduced lag",
            "bonus-step": "Bonus step fix", "bonus-cap": "32,000 bonus cap", "bomb-stock": "Extended bomb stock"}
SCORING_FIXES = ("bonus-step", "bonus-cap", "bomb-stock")
EDITION_FLAGS = {"arcade": 1, "saturn": 0, "stv": 1, "enhanced": 65}
SCORING_MODES = {"all": "All", "off": "Off", "on": "On"}
# Replay v1's first event is not a rules byte. The validated Saturn v4 format is the fixed mode.
SATURN_FIX_SQL = "(CASE WHEN (flags & 65)=0 AND substr(tape,5,1)=X'04' THEN 1 ELSE 0 END)"


# A v2 Enhanced tape’s lower three rules bits are the only Arcade scoring settings.
# v1 and v3 are original Arcade scoring even when v3 changes music or bullets.
ARCADE_MASK_SQL = ("(CASE WHEN (flags & 65)=65 AND substr(tape,5,1)=X'02' "
                   "THEN (instr('0123456789ABCDEF',substr(hex(substr(tape,11,1)),2,1))-1)&7 ELSE 0 END)")
SCORING_MASK_SQL = f"(CASE WHEN (flags & 65)=0 THEN 7*{SATURN_FIX_SQL} ELSE {ARCADE_MASK_SQL} END)"
SCORING_LABELS = ("bonus step fix", "32,000 bonus cap", "extended bomb stock")


def scoring_rules_label(mask):
    return ", ".join(label for bit, label in enumerate(SCORING_LABELS) if mask & (1 << bit))


def scoring_mode_label(mask, *, arcade=False):
    if not mask:
        return "Scoring fixes off"
    if arcade and mask != 7:
        return "Scoring fixes on (partial): " + scoring_rules_label(mask)
    return "Scoring fixes on"


def scoring_selection(params, default):
    mode = params.get("scoring_fixes", params.get("saturn_fixes", [default]))[0]
    if mode not in SCORING_MODES:
        raise ValueError("Unknown scoring fixes filter.")
    return mode


def board_edition(params):
    # Earlier launchers requested an aggregate board. Serve one real board.
    version = params.get("edition", ["stv"])[0]
    return "stv" if version == "all" else version


DEFAULT_DIFFICULTY = {"arcade": "4", "enhanced": "4", "stv": "4", "saturn": "5"}
DIFFICULTY_LEVELS = tuple(str(level) for level in range(1, 9))


def difficulty_label(level, flags):
    if not level:
        return "unverified"
    if flags & 1 and level == 4:
        return "4 (Arcade default)"
    if not flags & 1 and level == 5:
        return "5 (Arcade equivalent)"
    return str(level)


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


def score_positions(*, all_editions=False, include_pending=False, board=None,
                    scoring_fixes="all", arcade_mask=None):
    if scoring_fixes not in SCORING_MODES or arcade_mask not in (None, *range(8)):
        raise ValueError("Unknown scoring fixes filter.")
    if arcade_mask is not None and board != "arcade":
        raise ValueError("An exact scoring mask requires the Arcade board.")
    if board == "arcade":
        edition_filter = " AND (flags & 1)!=0"
    elif board == "saturn":
        edition_filter = " AND (flags & 65)=0"
    elif board in (None, "all"):
        edition_filter = "" if all_editions or board == "all" else " AND (flags & 65)=?"
    else:
        raise ValueError("Unknown leaderboard board.")
    if scoring_fixes != "all":
        edition_filter += f' AND {SCORING_MASK_SQL}{">0" if scoring_fixes == "on" else "=0"}'
    if arcade_mask is not None:
        edition_filter += f" AND {ARCADE_MASK_SQL}={arcade_mask}"
    edition_pool = "flags & 1" if board in ("arcade", "all") else "flags & 65"
    mask_pool = SCORING_MASK_SQL if board else f"7*{SATURN_FIX_SQL}"
    eligible = "status='ranked'"
    records = "SELECT * FROM attempts WHERE personal_place=1"
    if include_pending:
        eligible += " OR (status IN ('queued','checking') AND reported_score IS NOT NULL AND pilot!='')"
        # Older uploads report points alone. Leave room for one unconfirmed ship
        # until playback assigns it, within the four places available to a pilot.
        records = """SELECT * FROM (
            SELECT *, count(ship) OVER (PARTITION BY edition, scoring_pool, owner) AS known_ships
            FROM attempts WHERE personal_place=1
        ) WHERE ship IS NOT NULL OR known_ships < 4"""
    return f"""WITH eligible AS (
        SELECT id, {edition_pool} AS edition, {mask_pool} AS scoring_pool,
               {SATURN_FIX_SQL} AS saturn_fixed, {SCORING_MASK_SQL} AS scoring_mask,
               coalesce(pilot_id,lower(pilot)) AS owner, ship, created, status,
               CASE WHEN status='ranked' THEN score ELSE reported_score END AS points
        FROM runs WHERE ({eligible}){edition_filter}
    ), attempts AS (
        SELECT *, row_number() OVER (PARTITION BY edition, scoring_pool, owner, ship
                                     ORDER BY points DESC, status='ranked' DESC,created,id) AS personal_place
        FROM eligible
    ), records AS ({records}), positions AS (
        SELECT id, owner, ship, points, saturn_fixed, scoring_mask,
               row_number() OVER (PARTITION BY edition, scoring_pool ORDER BY points DESC,created,id) AS place
        FROM records
    )"""


def score_query(version, ship, settings, difficulty, include_pending=False, *, scoring_fixes="all", arcade_mask=None):
    conditions = []
    canonical = version if version in ("arcade", "saturn") else None
    values = [] if version == "all" or canonical else [EDITION_FLAGS[version]]
    if difficulty != "all":
        if difficulty not in DIFFICULTY_LEVELS:
            raise ValueError("Unknown difficulty.")
        conditions.append("difficulty=?")
        values.append(int(difficulty))
    selected = {settings} if isinstance(settings, str) else set(settings)
    if selected.difference(SETTINGS):
        raise ValueError("Unknown replay settings filter.")
    if "original" in selected:
        original_flags = "flags IN (1,5,65,69)" if version == "arcade" else "flags IN (0,1,4,5)"
        conditions.extend((original_flags, "runs.ship BETWEEN 1 AND 3"))
    timing = selected.intersection(("slowdown", "no-slowdown"))
    if len(timing) == 1:
        conditions.append("(flags & 32)=?")
        values.append(32 if "no-slowdown" in timing else 0)
    for setting, mask in (("four-ships", 18), ("reduced-lag", 8)):
        if setting in selected:
            conditions.append("(flags & ?) != 0")
            values.append(mask)
    fixes = sum(1 << bit for bit, setting in enumerate(SCORING_FIXES) if setting in selected)
    if fixes:
        allowed = ",".join(f"'{value:02X}'" for value in range(32) if value & fixes == fixes)
        conditions.append(f"(flags & 64)!=0 AND hex(substr(tape,11,1)) IN ({allowed})")
    if ship != "all":
        conditions.append("runs.ship=?")
        values.append(SHIPS[ship][0])
    where = " WHERE " + " AND ".join(conditions) if conditions else ""
    query = score_positions(all_editions=version == "all", include_pending=include_pending, board=canonical,
                            scoring_fixes=scoring_fixes, arcade_mask=arcade_mask) + """
        SELECT id,place,pilot,pilot_id,points AS score,flags,runs.ship,difficulty,stage_reached,status,saturn_fixed,scoring_mask, CASE WHEN substr(tape,5,1) IN (X'02',X'03') THEN substr(tape,11,1) END AS rules
        FROM positions JOIN runs USING(id)"""
    return query + where, values


def score_rows(db, version, ship, limit, offset=0, *, settings="all", difficulty="all", include_pending=False, scoring_fixes="all", arcade_mask=None):
    query, values = score_query(version, ship, settings, difficulty, include_pending,
                                scoring_fixes=scoring_fixes, arcade_mask=arcade_mask)
    return db.execute(query + " ORDER BY points DESC,created,id LIMIT ? OFFSET ?", (*values, limit, offset)).fetchall()


def launcher_rankings(db, query):
    params = parse_qs(query)
    page = params.get("page", ["1"])[0]
    if not re.fullmatch(r"[1-9][0-9]{0,7}", page):
        raise ValueError("Invalid leaderboard page.")
    version = board_edition(params)
    ship = params.get("ship", ["all"])[0]
    if version not in EDITIONS or (ship != "all" and ship not in SHIPS):
        raise ValueError("Unknown edition or ship.")
    pending = params.get("format") == ["single-credit"] and params.get("levels") == ["1"] and params.get("pending") == ["1"]
    mask = params.get("scoring_mask", [None])[0] if version == "arcade" else None
    if mask is not None and mask not in tuple(map(str, range(8))):
        raise ValueError("Unknown Arcade scoring mask.")
    rows = score_rows(db, version, ship, 101, (int(page) - 1) * 100, settings=params.get("settings", []),
                      difficulty=params.get("difficulty", ["all"])[0], include_pending=pending,
                      scoring_fixes=scoring_selection(params, "off") if version in ("arcade", "saturn") else "all",
                      arcade_mask=int(mask) if mask is not None else None)
    header = "TDS4" if params.get("format") == ["single-credit"] else "TDS3"
    if header == "TDS4" and params.get("levels") == ["1"]:
        header = ("TDS7" if params.get("stages") == ["1"] else "TDS6") if pending else "TDS5"
    lines = [f"{header}\t{int(len(rows) > 100)}\n"]
    for row in rows[:100]:
        details = f'{ship_name(row["ship"])} · {edition(row["flags"])}'
        if row["rules"]:
            details += " · " + rule_summary(row)
        if row["difficulty"]:
            details += f' · Difficulty {row["difficulty"]}'
        if version == "arcade" or version == "saturn" and ("scoring_fixes" in params or "saturn_fixes" in params):
            details += " · " + scoring_mode_label(row["scoring_mask"], arcade=version == "arcade")
        position = f'{row["place"]}\t' if header != "TDS3" else ""
        if header in ("TDS5", "TDS6", "TDS7"):
            position += f'{row["ship"] or 0}\t'
        if pending:
            position += f'{int(row["status"] != "ranked")}\t'
        if header == "TDS7":
            position += f'{row["stage_reached"] or 0}\t'
        lines.append(f'{position}{row["id"]}\t{row["pilot"]}\t{row["score"]:,}\t{details}\n')
    return "".join(lines)


def rankings(db, query, *, top_ten=False):
    params = parse_qs(query)
    requested_edition = params.get("edition", ["arcade"])[0]
    version = "saturn" if requested_edition == "saturn" else "arcade"
    ship = params.get("ship", ["all"])[0]
    ship = ship if ship in SHIPS else "all"
    verified_only = params.get("verification") == ["verified"]
    legacy_fixed = requested_edition in ("enhanced", "all") or bool(set(params.get("settings", ())).intersection(SCORING_FIXES))
    scoring_fixes = scoring_selection(params, "on" if version == "arcade" and legacy_fixed else "off")
    if scoring_fixes == "all":
        scoring_fixes = "off"
    settings = set(params.get("settings", ())) - {"all"}
    if version == "saturn" or scoring_fixes == "off":
        settings.difference_update(SCORING_FIXES)
    difficulty = params.get("difficulty", [DEFAULT_DIFFICULTY[version]])[0]
    if difficulty not in ("all", *DIFFICULTY_LEVELS):
        raise ValueError("Unknown difficulty.")
    page_value = params.get("page", ["1"])[0]
    page_no = max(1, int(page_value)) if not top_ten and re.fullmatch(r"[0-9]{1,8}", page_value) else 1
    route = "/games/terra-diver-enhanced-edition" if top_ten else "/leaderboard"

    def tab_mode(target):
        return scoring_fixes if target == version else "off"

    def tab_settings(target, mode):
        active = settings.copy()
        if target != "arcade" or mode == "off":
            active.difference_update(SCORING_FIXES)
        return active

    def board_choices(target, mode):
        choices = {"edition": target, "scoring_fixes": mode}
        if verified_only:
            choices["verification"] = "verified"
        if ship != "all":
            choices["ship"] = ship
        if target == version and difficulty != DEFAULT_DIFFICULTY[version]:
            choices["difficulty"] = difficulty
        active = tab_settings(target, mode)
        if active:
            choices["settings"] = sorted(active)
        return choices

    def url(page=1, destination=route, target=version, mode=None):
        choices = board_choices(target, mode or tab_mode(target))
        if page != 1:
            choices["page"] = str(page)
        return destination + "?" + html.escape(urlencode(choices, doseq=True)) + "#rankings"

    tabs = []
    counts = []
    for key, name in (("arcade", "Arcade"), ("saturn", "Saturn")):
        current = ' aria-current="page"' if key == version else ""
        if key == version:
            query, values = score_query(key, ship, settings, "all", not verified_only, scoring_fixes=scoring_fixes)
            level_counts = {str(level): count for level, count in db.execute(
                f"SELECT difficulty, count(*) FROM ({query}) GROUP BY difficulty", values)}
            level_counts["all"] = sum(level_counts.values())
            count = level_counts.get(difficulty, 0)
        else:
            query, values = score_query(key, ship, tab_settings(key, tab_mode(key)), DEFAULT_DIFFICULTY[key], not verified_only, scoring_fixes=tab_mode(key))
            count = db.execute("SELECT count(*) FROM (" + query + ")", values).fetchone()[0]
        counts.append(count)
        tabs.append(f'<a href="{url(target=key)}"{current}>{name} ({count:,})</a>')
    tab_bar = '<nav class="edition-tabs" aria-label="Leaderboard edition">' + "".join(tabs) + '</nav>'
    fixes_query = f"&amp;scoring_fixes={scoring_fixes}"
    clear_url = f'{route}?edition={version}&amp;settings=all&amp;difficulty={difficulty}{fixes_query}#rankings'
    mode_links = []
    for key, name in (("off", "Off"), ("on", "On")):
        current = ' aria-current="page"' if scoring_fixes == key else ""
        mode_links.append(f'<a href="{url(mode=key)}"{current}>{name}</a>')
    mode_control = ('<nav class="score-mode-toggle" aria-label="Scoring fixes"><span>Scoring fixes</span>'
                    + "".join(mode_links) + '</nav>'
                    '<details class="scoring-help"><summary>What are scoring fixes?</summary>'
                    '<p>Restores the skipped bomb bonus steps, caps each bonus at 32,000, and lets you carry more than seven bombs.'
                    + (' Some older Arcade runs used only a subset.' if version == "arcade" else '') + '</p></details>')
    levels = {"all": "All levels", **{n: difficulty_label(int(n), EDITION_FLAGS[version]) for n in DIFFICULTY_LEVELS}}
    level_options = "".join(
        f'<option value="{n}"{" selected" if n == difficulty else ""}>{label} ({level_counts.get(n, 0):,})</option>'
        for n, label in levels.items())
    keep = board_choices(version, scoring_fixes)
    keep.pop("difficulty", None)
    hidden = "".join(f'<input type="hidden" name="{key}" value="{value}">'
                     for key, values in keep.items() for value in (values if isinstance(values, list) else [values]))
    level_control = (f'<form class="board-difficulty" action="{route}#rankings" method="get">{hidden}'
                     f'<label>Difficulty <select name="difficulty">{level_options}</select></label>'
                     '<button type="submit">Apply difficulty</button></form>')
    ships = {"all": "All ships", **{k: name for k, (_, name) in SHIPS.items()}}
    ship_options = "".join(f'<option value="{key}"{" selected" if key == ship else ""}>{name}</option>'
                           for key, name in ships.items())
    fields = [f'<label>Ship<select name="ship">{ship_options}</select></label>']
    checkboxes = []
    for key, label in SETTINGS.items():
        if key == "all" or (key in SCORING_FIXES and (version != "arcade" or scoring_fixes == "off")):
            continue
        checked = " checked" if key in settings else ""
        checkboxes.append(f'<label><input type="checkbox" name="settings" value="{key}"{checked}> {label}</label>')
    fields.append('<fieldset><legend>Settings</legend>' + "".join(checkboxes) + '</fieldset>')
    checked = " checked" if verified_only else ""
    fields.append(f'<label class="verification-filter"><input type="checkbox" name="verification" value="verified"{checked}> Verified scores only</label>')
    count = int(verified_only) + len(settings) + int(ship != "all")
    trigger = f"Filters ({count})" if count else "Filters"
    controls = ('<div class="board-toolbar">'
                f'<button id="open-filters" type="button" aria-haspopup="dialog" hidden>{trigger}</button>' + mode_control +
                f'<details id="filter-options"><summary>{trigger}</summary>'
                f'<form class="board-filters" action="{route}#rankings" method="get">'
                f'<input type="hidden" name="edition" value="{version}"><input type="hidden" name="settings" value="all">'
                f'<input type="hidden" name="difficulty" value="{difficulty}">'
                + f'<input type="hidden" name="scoring_fixes" value="{scoring_fixes}">'
                + "".join(fields)
                + f'<div class="filter-actions"><button type="submit">Apply filters</button>'
                f'<a href="{clear_url}">Clear filters</a></div></form></details>{level_control}</div>'
                '<dialog id="board-filter-dialog" aria-labelledby="filter-heading">'
                '<header><h3 id="filter-heading">Leaderboard filters</h3>'
                '<button type="button" aria-label="Close filters">Close</button></header></dialog>')

    offset = (page_no - 1) * 100
    rows = score_rows(db, version, ship, 10 if top_ten else 101, offset, settings=settings, difficulty=difficulty, include_pending=not verified_only, scoring_fixes=scoring_fixes)
    if rows:
        entries = []
        for row in rows[:100]:
            place = row["place"]
            pilot = html.escape(row["pilot"])
            path = "/pilots/" + row["pilot_id"] if row["pilot_id"] else "/r/" + row["id"]
            tip_id = "options-" + row["id"]
            tip = timing_label(row["flags"])
            if row["rules"]:
                tip += " · " + rule_summary(row)
            scoring_label = scoring_mode_label(row["scoring_mask"], arcade=version == "arcade")
            options = (f' <details class="run-options" name="run-options">'
                       f'<summary aria-label="Run settings for {pilot}" aria-describedby="{tip_id}">ⓘ</summary>'
                       f'<span id="{tip_id}" role="tooltip">{tip}</span></details>')
            pending = row["status"] != "ranked"
            badge = ' <span class="unverified-badge">Unverified</span>' if pending else ""
            actions = "" if pending else replay_actions(row["id"], row["pilot"])
            stage = row["stage_reached"]
            stage_cell = str(stage) if stage else '<span aria-label="Stage not recorded">–</span>'
            entries.append(f'<tr><td>{place:02}</td><td><a href="{path}">{pilot}</a>{badge}{options}'
                           f'<small>{ship_icon(row["ship"])}{ship_name(row["ship"])} · Difficulty {difficulty_label(row["difficulty"], row["flags"])}<span class="scoring-mode-label"> · {scoring_label}</span></small></td>'
                           f'<td class="stage">{stage_cell}</td><td class="points">{row["score"]:,}</td><td>{actions}</td></tr>')
        results = ('<div class="score-table-scroll"><table aria-label="Leaderboard scores"><thead><tr><th>Rank</th><th>Pilot / ship / difficulty</th>'
                   '<th class="stage" scope="col">Stage</th><th class="points">Score</th><th scope="col" aria-label="Replay actions"></th></tr></thead><tbody>'
                   + "".join(entries) + '</tbody></table></div>')
    elif verified_only or settings or ship != "all" or difficulty != "all" or scoring_fixes == "on":
        results = (f'<div class="empty"><h3>No scores match these filters</h3>'
                   f'<a href="{route}?edition={version}&amp;settings=all&amp;difficulty=all{fixes_query}#rankings">Show all entries</a></div>')
    else:
        results = ('<div class="empty"><h3>No scores yet</h3>'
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
    if version == "arcade" and scoring_fixes == "on":
        results = '<p>Arcade runs with different combinations of fixes have separate ranks.</p>' + results
    heading = "Top 10 leaderboard" if top_ten else "Leaderboard scores"
    size = "compact" if max(counts) <= 1 else "regular"
    return (f'<section id="rankings"><h2 class="bar">{heading}</h2><div class="board" data-results-size="{size}">'
            '<link rel="stylesheet" href="/assets/leaderboard-options.css?v=4">' + tab_bar
            + f'<div class="edition-content">{controls}<div class="board-results">{results}</div></div>'
            '<p id="watch-help" hidden>If the launcher doesn’t open, <a href="/games/terra-diver-enhanced-edition#setup">install the latest launcher</a> (on Linux, use the .deb), then select the play icon again.</p>'
            '<script src="/leaderboard.js?v=3" defer></script></div></section>')


def pilot_history(db, pilot, query):
    page_number = parse_qs(query).get("page", ["1"])[0]
    if not re.fullmatch(r"[1-9][0-9]{0,6}", page_number):
        raise ValueError("Invalid score history page.")
    number = int(page_number)
    rows = db.execute(score_positions(board="all") + f"""
        SELECT r.id, r.flags, r.ship, r.status, p.place, {SCORING_MASK_SQL} AS scoring_mask,
               strftime('%Y-%m-%d %H:%M', r.created, 'unixepoch') AS uploaded,
               CASE WHEN r.status='ranked' THEN r.score ELSE r.reported_score END AS points
        FROM runs r LEFT JOIN positions p ON p.id=r.id
        WHERE r.pilot_id=? AND r.pilot!='' AND (r.status='ranked' OR
              (r.status IN ('queued','checking') AND r.reported_score IS NOT NULL))
        ORDER BY r.created DESC,r.id DESC LIMIT 26 OFFSET ?""", (pilot["id"], (number - 1) * 25)).fetchall()
    entries = []
    for row in rows[:25]:
        pending = row["status"] != "ranked"
        label = "Unverified" if pending else "Verified"
        if row["place"]:
            label = f'Ship best · #{row["place"]}'
        actions = "" if pending else replay_actions(row["id"], pilot["name"])
        scoring_mode = " · " + scoring_mode_label(row["scoring_mask"], arcade=bool(row["flags"] & 1))
        entries.append(f'<tr><td><a href="/r/{row["id"]}">{row["uploaded"]}</a></td>'
                       f'<td>{edition_label(row["flags"])}<small>{ship_icon(row["ship"])}{ship_name(row["ship"])}{scoring_mode}</small></td>'
                       f'<td class="points">{row["points"]:,}<small>{label}</small></td><td>{actions}</td></tr>')
    table = ('<div class="score-table-scroll"><table aria-label="Pilot score history"><thead><tr>'
             '<th>Uploaded (UTC)</th><th>Edition / ship</th><th class="points">Score</th><th aria-label="Replay actions"></th>'
             '</tr></thead><tbody>' + "".join(entries) + '</tbody></table></div>') if entries else '<p>No scores on this page.</p>'
    links = []
    if number > 1:
        links.append(f'<a href="?page={number - 1}">Newer scores</a>')
    if len(rows) > 25:
        links.append(f'<a href="?page={number + 1}">Older scores</a>')
    paging = '<nav class="filters" aria-label="Score history pages">' + "".join(links) + '</nav>' if links else ""
    return page(pilot["name"], '<link rel="stylesheet" href="/assets/leaderboard-options.css">'
                '<section><h2 class="bar">Score history</h2><div class="board">' + table + paging +
                '<a href="/leaderboard">View leaderboard</a></div></section>')


def download_section(template):
    return (ROOT / template).read_text().replace("<!-- platform-download -->", (ROOT / "terra-diver-download.html").read_text())


def terra_diver(db, query):
    return page(GAME_TITLE, rankings(db, query, top_ten=True) + download_section("terra-diver-guide.html")
                + (ROOT / "features.html").read_text()
                + (ROOT / "terra-diver-how-to-play.html").read_text())


def homepage(db, voter):
    home = (ROOT / "home.html").read_text().replace("<!-- terra-diver-release -->", download_section("terra-diver-release.html"))
    home = home.replace("<!-- home-ethos -->", (ROOT / "home-ethos.html").read_text())
    return page("Home", home + poll.section(db, voter))


def replay_details(replay_id, row):
    seconds = round(row["fields"] / 60)
    text = f'<p>{edition(row["flags"])} · {seconds // 60}m {seconds % 60}s</p>'
    if row["rules"]:
        text += f'<p>{rule_summary(row)}</p>'
    if "scoring_mask" in row.keys():
        text += f'<p>{scoring_mode_label(row["scoring_mask"], arcade=bool(row["flags"] & 1))}</p>'
    elif (row["flags"] & 65) == 0 and "saturn_fixed" in row.keys():
        text += f'<p>{scoring_mode_label(7 * row["saturn_fixed"])}</p>'
    status = row["status"]
    pilot = html.escape(row["pilot"])
    if row["pilot_id"] and pilot:
        pilot = f'<a href="/pilots/{row["pilot_id"]}">{pilot}</a>'
    if status in ("queued", "checking"):
        if row["reported_score"] and row["pilot"]:
            text += f'<p>{pilot} · {row["reported_score"]:,} points · <strong>Unverified</strong></p>'
        text += '<p>Checking playback. Refresh this page for the result.</p>'
    elif status == "failed":
        text += '<p>Playback could not be verified. This recording is unavailable.</p>'
    elif row["pilot"]:
        points = f'{row["score"]:,} points' if status == "ranked" else "No eligible player-one score"
        ship = ship_name(row["ship"]) if status == "ranked" else ""
        text += f'<p>{pilot} · {points}' + (f' · {ship} · Difficulty {difficulty_label(row["difficulty"], row["flags"])}' if ship else '') + '</p>'
    if status in ("shared", "unranked", "ranked"):
        text += '<link rel="stylesheet" href="/assets/leaderboard-options.css">'
        text += replay_actions(replay_id)
        text += '<p>If the launcher doesn’t open, <a href="/games/terra-diver-enhanced-edition#setup">install the latest launcher</a> (on Linux, use the .deb), then select the play icon again. You can also copy this link and choose <strong>Replays → Import copied link</strong> in the launcher.</p>'
    if status != "failed":
        text += '<button id="copy">Copy link</button><output></output><script src="/share.js"></script>'
    return page("Replay", '<div class="panel">' + text + '</div>')
