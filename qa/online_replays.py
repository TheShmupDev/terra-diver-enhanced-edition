"""Exercise the online sharing contract against an isolated WSGI service."""
import hashlib
import io
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
from contextlib import closing
from unittest.mock import patch
from wsgiref.util import setup_testing_defaults

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'online'))
import service
import worker


def tape(version=1, flags=25, rules=b"", events=((2100, 0x800, 0, 0), (3050, 0x400, 0, 0))):
    data = b'TDRP' + struct.pack('<BBI', version, flags, 6000) + rules
    data += b''.join(struct.pack('<IHHB', *event) for event in events)
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return data + struct.pack('<I', value)


def call(path, data=None, pilot='', auth='', **headers):
    env = {}
    setup_testing_defaults(env)
    env.update(PATH_INFO=path, REQUEST_METHOD='GET' if data is None else 'POST', HTTP_X_TERRA_PILOT=pilot,
               HTTP_AUTHORIZATION=auth, CONTENT_LENGTH=str(len(data or b'')), CONTENT_TYPE='application/octet-stream')
    env["HTTP_X_TERRA_GAMEPLAY_VERIFICATION"] = "1"
    env["HTTP_X_TERRA_SINGLE_CREDIT"] = "1"
    if path == "/api/replays" and pilot and not auth:
        # Authenticated fixtures for the original replay/placement contract.
        from secrets import token_hex
        import pilots
        with closing(service.connect()) as db, db:
            db.execute("INSERT OR IGNORE INTO pilots(id,name) VALUES(?,?)", (token_hex(16), pilot))
            owner = db.execute("SELECT id FROM pilots WHERE name=?", (pilot,)).fetchone()[0]
            token = token_hex(32)
            db.execute("INSERT INTO pilot_devices(token,pilot,label) VALUES(?,?,'QA')", (pilots.digest(token), owner))
        env["HTTP_AUTHORIZATION"] = "Bearer " + token
    env.update(headers)
    env['wsgi.input'] = io.BytesIO(data or b'')
    status = []
    body = b''.join(service.app(env, lambda code, headers: status.append(code.split()[0])))
    return int(status[0]), body


def check_stv_media_format():
    from replay_format import changes, validate_replay
    with tempfile.TemporaryDirectory() as work, patch.object(service, "DB", str(Path(work) / "runs.sqlite3")), \
         patch.dict(os.environ, {"REPLAY_WORKER_TOKEN": "media-test"}):
        service.initialize()
        for rules in (8, 16, 24):
            data = tape(version=3, flags=1, rules=bytes([rules]))
            assert validate_replay(data) == (1, 6000)
            assert len(list(changes(data))) == 2
        for flags, rules in ((0, 8), (65, 8), (1, 0), (1, 1), (1, 9)):
            try:
                validate_replay(tape(version=3, flags=flags, rules=bytes([rules])))
            except ValueError:
                pass
            else:
                raise AssertionError("Accepted invalid ST-V media flags/rules")
        data = tape(version=3, flags=1, rules=b"\x18")
        code, replay = call("/api/replays", data, pilot="Media Pilot", HTTP_X_TERRA_GAME_VERSION="0.4.19")
        assert code == 200, (code, replay)
        auth = "Bearer media-test"
        assert call("/worker/next", b"", auth=auth, HTTP_X_TERRA_REPLAY_VERSION="2")[0] == 204
        assert call("/worker/next", b"", auth=auth, HTTP_X_TERRA_REPLAY_VERSION="2",
                    HTTP_X_TERRA_STV_MEDIA_VERSIONS="0.4.18")[0] == 204
        code, body = call("/worker/next", b"", auth=auth, HTTP_X_TERRA_REPLAY_VERSION="2",
                          HTTP_X_TERRA_STV_MEDIA_VERSIONS="0.4.19")
        assert code == 200
        job = json.loads(body)
        assert job["flags"] == 1 and job["id"].encode() == replay
        assert call("/worker/" + job["id"] + "/" + job["lease"], b"50000:1:4:1", auth=auth)[0] == 204
        assert b"Media Pilot" in call("/api/leaderboard", QUERY_STRING="edition=stv")[1]
        assert b"Media Pilot" not in call("/api/leaderboard", QUERY_STRING="edition=enhanced")[1]
        assert b"Saturn music, Saturn bullets" in call("/r/" + job["id"])[1]


def check_difficulty_format(version=5):
    from replay_format import changes, validate_replay
    with tempfile.TemporaryDirectory() as work, patch.object(service, "DB", str(Path(work) / "runs.sqlite3")), \
         patch.dict(os.environ, {"REPLAY_WORKER_TOKEN": "difficulty-test"}):
        service.initialize()
        for flags, rules, level, mask in ((1, 0, 8, 0), (1, 24, 1, 0),
                                           (65, 19, 7, 3), (0, 0, 2, 0), (0, 7, 6, 7)):
            if version >= 6 and flags:
                # The new clock is Saturn-only, even with otherwise valid Arcade options.
                assert call("/api/replays", tape(version=version, flags=flags, rules=bytes([rules, level])))[0] == 400
                continue
            data = tape(version=version, flags=flags, rules=bytes([rules, level]))
            assert validate_replay(data) == (flags, 6000)
            assert len(list(changes(data))) == 2
            code, replay = call("/api/replays", data, pilot="Level Pilot", HTTP_X_TERRA_GAME_VERSION="0.4.27")
            assert code == 200, (code, replay)
            auth = "Bearer difficulty-test"
            versions = {"HTTP_X_TERRA_REPLAY_VERSION": "2"}
            assert call("/worker/next", b"", auth=auth, **versions)[0] == 204
            assert call("/worker/next", b"", auth=auth, **versions,
                        HTTP_X_TERRA_DIFFICULTY_VERSIONS="0.4.26")[0] == 204
            versions["HTTP_X_TERRA_DIFFICULTY_VERSIONS"] = "0.4.27"
            if version >= 6:
                assert call("/worker/next", b"", auth=auth, **versions)[0] == 204
                assert call("/worker/next", b"", auth=auth, **versions,
                            HTTP_X_TERRA_SATURN_TIMING_VERSIONS="0.4.26")[0] == 204
                versions["HTTP_X_TERRA_SATURN_TIMING_VERSIONS"] = "0.4.27"
            if version == 7:
                # A v6-only worker must leave the new recording queued.
                assert call("/worker/next", b"", auth=auth, **versions)[0] == 204
                assert call("/worker/next", b"", auth=auth, **versions,
                            HTTP_X_TERRA_SATURN_DISC_VERSIONS="0.4.26")[0] == 204
                versions["HTTP_X_TERRA_SATURN_DISC_VERSIONS"] = "0.4.27"
            code, body = call("/worker/next", b"", auth=auth, **versions)
            assert code == 200
            job = json.loads(body)
            assert job["flags"] == flags and job["id"].encode() == replay
            assert call("/worker/" + job["id"] + "/" + job["lease"], f"50000:1:{level}:1".encode(), auth=auth)[0] == 204
            from contextlib import closing
            with closing(service.connect()) as db:
                score = db.execute(f"SELECT difficulty, {service.frontend.SCORING_MASK_SQL} AS mask FROM runs WHERE id = ?",
                                   (job["id"],)).fetchone()
                assert (score["difficulty"], score["mask"]) == (level, mask)
        for flags, rules, level in ((0, 0, 0), (0, 0, 9), (0, 1, 4), (1, 1, 4), (65, 32, 4), (64, 7, 4), (67, 7, 8)):
            assert call("/api/replays", tape(version=version, flags=flags, rules=bytes([rules, level])))[0] == 400


def check_gameplay():
    # Independent guest scene traces, with one held input spanning several scenes.
    for arcade, select in ((True, '0A01'), (False, '0B01')):
        scenes = f'10 0200 0000\n25 {select} 0100\n40 0602 0100\n90 0200 0000\n100 0602 0100\n'
        with tempfile.TemporaryDirectory() as work:
            trace = Path(work) / 'scenes'
            trace.write_text(scenes)
            def observed(events):
                data = tape(flags=int(arcade), events=events)
                return worker.played_combat(data, trace, 110, arcade)
            assert observed([(12, 0x800, 0, 0), (43, 0x400, 0, 0)]) == (True, [(43, 90)])
            assert observed([(12, 0x800, 0, 0), (15, 0, 0, 0)]) == (False, [])
            assert observed([(1, 0x800, 0, 0), (5, 0, 0, 0), (45, 0x400, 0, 0)]) == (False, [])
            trace.write_text(scenes.replace('0602 0100', '0602 0001'))
            assert observed([(12, 0, 0x800, 1), (36, 0, 0x400, 1)]) == (True, [])
            if not arcade:
                trace.write_text(scenes.replace('0602', '0702'))
                assert observed([(12, 0x800, 0, 0), (43, 0x400, 0, 0)]) == (True, [])


def check_single_credit():
    for arcade, select in ((True, '0A02'), (False, '0B02')):
        with tempfile.TemporaryDirectory() as work:
            trace = Path(work) / 'credit.trace'
            data = tape(flags=int(arcade), events=((1, 0x800, 0, 0), (3, 0x400, 0, 0)))
            # Two deaths in the same combat scene. A spare permits the first
            # respawn. A later continue and a much larger score are ineligible.
            states = [('0202', 0, 0, 0, 0, 0), (select, 0, 0, 0, 0, 0),
                      ('0602', 100, 0x100, 0, 0x100, 1), ('0602', 100, 0x100, 8, 0, 1),
                      ('0602', 250, 0x100, 0, 0x100, 0), ('0602', 250, 0x100, 8, 0, 0),
                      ('0602', 1000, 0x100, 0, 0x100, 2)]
            def measure(states, stages=None):
                stages = stages or [0] * len(states)
                trace.write_text(''.join(f'{f} 00 {scene} {stages[f - 1]:x} {pts:x} 1 {slots:04x} 0 {state:x} {players:04x} {lives:x} 03\n'
                                         for f, (scene, pts, slots, state, players, lives) in enumerate(states, 1)))
                with trace.open() as rows:
                    return worker.single_credit_score(data, rows, len(states), arcade)
            assert measure(states) == (250, 1, 4, 1)
            assert measure(states, [0, 0, 0, 0, 1, 1, 2]) == (250, 1, 4, 2)
            assert measure(states, [0, 0, 0, 0, 5, 5, 6]) == (250, 1, 4, 6)
            no_new_points = states[:5] + [("0602", 250, 0x100, 0, 0x100, 0)] + states[5:]
            assert measure(no_new_points, [0, 0, 0, 0, 0, 1, 1, 2]) == (250, 1, 4, 2)
            joined = states[:3] + [('0602', 200, 0x101, 0, 0x101, 1)] + states[4:]
            assert measure(joined) == (100, 1, 4, 1)
            if arcade:
                # A new game can start from rankings with the demo's P2 ship
                # still selected. Only an active P2 ends solo eligibility.
                later = [('0702', 0, 0x102, 0, 0, 0), (select, 0, 0x302, 0, 0, 0),
                         ('0602', 575, 0x302, 0, 0x100, 2), ('0602', 900, 0x302, 0, 0x101, 2)]
                assert measure(later) == (575, 3, 4, 1)


def check():
    data = tape()
    for rejected in (tape(events=()), tape(flags=128), tape(events=[(12, 0xC08, 0, 0)])):
        assert call('/api/replays', rejected)[0] == 400
    with patch.object(service, 'QUEUE_FIELD_BUDGET', 0):
        assert call('/api/replays', data)[0] == 503
    code, key = call('/api/replays', data)
    assert code == 200 and key.decode() == hashlib.sha256(data).hexdigest()[:32]
    path = '/r/' + key.decode()
    auth = 'Bearer example-test-secret'
    # A clean emulator exit alone is insufficient, even for an unlisted tape.
    job = dict(id=key.decode(), ranked=False, fields=6000, flags=25)
    with tempfile.TemporaryDirectory() as work, patch.object(worker.subprocess, 'run'), patch.object(worker, 'MEDIA', Path(work)):
        (Path(work) / 'stv').mkdir()
        (Path(work) / 'stv/cartridge.bin').touch()
        try:
            worker.verify(job, data, Path(work))
        except ValueError as exc:
            assert 'final field' in str(exc)
        else:
            raise AssertionError('Accepted an incomplete playback')
    assert call(path + '.tdr')[0] == 409
    assert b'Download replay' not in call(path)[1]
    assert b'terradiver://watch/' not in call(path)[1]
    assert call('/api/replays', data) == (code, key)
    assert call('/api/replays', b'999999')[0] == 413
    assert call('/api/replays', data, HTTP_X_TERRA_SCORE='999999')[0] == 400
    assert call('/api/replays', data[:-1])[0] == 400
    assert call('/api/replays', data, '<script>')[0] == 400
    assert call('/worker/next', b'')[0] == 403
    def claim(key):
        code, raw = call('/worker/next', b'', auth=auth)
        job = json.loads(raw)
        assert code == 200 and job['id'] == key.decode()
        return '/worker/' + job['id'] + '/' + job['lease']
    complete = claim(key)
    assert call(complete + '/tape', b'')[0] == 403
    assert call(complete + '/tape', b'', auth=auth) == (200, data)
    assert call(complete, b'0', auth=auth)[0] == 400
    assert call(complete, b'played', auth=auth)[0] == 204
    assert call(path + '.tdr') == (200, data)
    _, ranked = call('/api/replays', data, 'Captain Waffle')
    ranked_path = '/r/' + ranked.decode()
    assert ranked != key and b'Captain Waffle' not in call(path)[1]
    assert call('/api/replays', data, 'Someone else')[0] == 409
    assert call(ranked_path + '.tdr')[0] == 409
    assert ranked not in call('/leaderboard')[1]
    complete = claim(ranked)
    assert call(complete, b'1200')[0] == 403
    assert call(complete, b'9999', auth=auth.replace('example', 'wrong'))[0] == 403
    assert call(complete, b'1200', auth=auth)[0] == 400
    assert call(complete, b'1200:5', auth=auth)[0] == 400
    assert call(complete, b'1200:2:9', auth=auth)[0] == 400
    assert call(complete, b'1200:2:0:7', auth=auth)[0] == 400
    assert call(complete, b'1200:2:0:4', auth=auth)[0] == 204
    assert call(complete, b'9999', auth=auth)[0] == 409
    assert b'1,200' in call('/leaderboard', QUERY_STRING='edition=stv&difficulty=all')[1] and ranked in call('/leaderboard')[1]
    for route in ('/games/terra-diver-enhanced-edition', '/leaderboard'):
        board = call(route, QUERY_STRING='edition=stv&difficulty=all')[1]
        assert ranked_path.encode() + b'.tdr' in board and b'Captain Waffle' in board
        assert b'aria-current="page">Arcade (1)</a>' in board
        assert b'>Stage</th><th class="points">Score</th>' in board
        assert b'<td class="stage">4</td><td class="points">1,200<small class="stage-mobile">Stage 4</small></td>' in board
        assert b'terradiver://watch/' + ranked in board
        details = call(ranked_path)[1]
        assert b'terradiver://watch/' + ranked in details and ranked_path.encode() + b'.tdr' in details
        assert b'title="Watch Captain Waffle in Terra Diver"><svg' in board
        assert b'title="Watch replay in Terra Diver"><svg' in details
        assert key not in board  # Other players' unlisted recordings stay unlisted.
        assert ranked not in call(route, QUERY_STRING='edition=saturn')[1]
        assert ranked in call(route, QUERY_STRING='edition=stv&difficulty=all&ship=shiden')[1]
        assert ranked not in call(route, QUERY_STRING='edition=saturn&ship=shiden')[1]
        assert ranked in call(route, QUERY_STRING='edition=stv&difficulty=all&ship=shiden')[1]
        assert ranked not in call(route, QUERY_STRING='edition=stv&difficulty=all&ship=oubu')[1]
    # Legacy scores remain on the all-levels board. Filtering never guesses their difficulty.
    assert ranked not in call('/leaderboard', QUERY_STRING='edition=stv&difficulty=4')[1]
    with closing(service.connect()) as db, db:
        db.execute("UPDATE runs SET difficulty=4 WHERE id=?", (ranked.decode(),))
    for route in ('/leaderboard', '/games/terra-diver-enhanced-edition'):
        filtered = call(route, QUERY_STRING='edition=stv&ship=shiden&difficulty=4')[1]
        assert ranked in filtered and b'/assets/shiden-icon.png' in filtered and 'Shiden · Difficulty 4 (Arcade default)</small>'.encode() in filtered
        assert ranked not in call(route, QUERY_STRING='edition=stv&difficulty=5')[1]
    assert call('/api/leaderboard', QUERY_STRING='format=single-credit&levels=1&difficulty=4')[1] == (
        b'TDC2\n1200\t2\t1\t1\t4\tCaptain Waffle\n')
    assert call('/api/leaderboard', QUERY_STRING='format=single-credit&levels=1&pending=1&stages=1')[1] == (
        b'TDC4\n1200\t2\t1\t1\t4\t0\t4\tCaptain Waffle\n')
    assert call('/api/leaderboard', QUERY_STRING='format=single-credit&levels=1&pending=1')[1] == (
        b'TDC3\n1200\t2\t1\t1\t4\t0\tCaptain Waffle\n')
    launcher = call('/leaderboard', QUERY_STRING='format=single-credit&levels=1&pending=1&stages=1')[1]
    assert launcher.startswith(b'TDS7\t0\n1\t2\t0\t4\t' + ranked)
    assert call('/api/leaderboard', QUERY_STRING='difficulty=9')[0] == 400
    with closing(service.connect()) as db, db:
        db.execute("UPDATE runs SET difficulty=NULL WHERE id=?", (ranked.decode(),))
    news = call('/')[1]
    assert b'id="ethos"' in news and b'id="vote"' in news and b'id="rankings"' not in news
    assert call('/', QUERY_STRING='edition=stv&ship=hoga')[0] == 302
    assert b'Mars Matrix' in news and b'id="upload"' in call('/share')[1]
    assert call(ranked_path + '.tdr') == (200, data)
    # Exercise global ordering and intersecting filters across both editions.
    sat = '1' * 32
    with closing(service.connect()) as db, db:
        db.execute("INSERT INTO runs(id,tape,flags,fields,pilot,status,score,ship,created) "
                   "VALUES(?,?,0,6000,'Saturn QA','ranked',4500,3,0)", (sat, data))
    for route in ('/games/terra-diver-enhanced-edition', '/leaderboard'):
        overall = call(route)[1]
        assert sat.encode() not in overall and ranked in overall
        assert overall.count(b'type="checkbox" name="settings"') >= 3
        assert overall.count(b' checked>') == 0
        assert b'aria-current="page">Off</a>' in overall
        assert overall.count(b'<option value="all" selected>') == 2
        assert b'<option value="4">4 (Arcade default) (0)</option>' in overall
        assert b'<dialog id="board-filter-dialog"' in overall
        legacy = call(route, QUERY_STRING='ship=hoga&edition=saturn&difficulty=all')[1]
        assert sat.encode() in legacy and b'aria-label="Stage not recorded"' in legacy
        assert sat.encode() not in call(route, QUERY_STRING='ship=hoga&edition=stv')[1]
        assert sat.encode() not in call(route, QUERY_STRING='edition=stv&ship=shiden')[1]
    for route in ('/leaderboard', '/games/terra-diver-enhanced-edition'):
        for edition in ('stv', 'enhanced', 'saturn'):
            page = call(route, QUERY_STRING=f'edition={edition}')[1]
            form = page.split(b'<form class="board-difficulty"', 1)[1].split(b'</form>', 1)[0]
            options = form.split(b'<select name="difficulty">')[1].split(b'</select>')[0]
            assert page.count(b'<select name="difficulty">') == 1 and options.count(b'<option ') == 9
            total = 0 if edition == 'enhanced' else 1  # The legacy scores have unknown difficulty.
            assert f'>All levels ({total})</option>'.encode() in options
            if edition == 'saturn':
                assert b'value="4">4 (0)</option>' in options
                assert b'value="5">5 (Arcade equivalent) (0)</option>' in options
            else:
                assert b'value="4">4 (Arcade default) (0)</option>' in options
                assert b'value="5">5 (0)</option>' in options
    # Public labels follow each run's edition, including on the combined board.
    for flags, level, expected in ((0, 4, 'Difficulty 4'), (0, 5, 'Difficulty 5 (Arcade equivalent)'),
                                   (65, 4, 'Difficulty 4 (Arcade default)'), (1, 5, 'Difficulty 5')):
        with closing(service.connect()) as db, db:
            db.execute("UPDATE runs SET flags=?,difficulty=?,tape=? WHERE id=?",
                       (flags, level, tape(version=2, flags=65, rules=b"\x07") if flags == 65 else data, sat))
        for route in ('/r/' + sat, '/leaderboard', '/games/terra-diver-enhanced-edition'):
            edition = {0: 'saturn', 1: 'stv', 65: 'enhanced'}[flags]
            assert (expected + '<').encode() in call(route, QUERY_STRING=f'edition={edition}&settings=all&difficulty={level}')[1], (route, flags, level)
    with closing(service.connect()) as db, db:
        db.execute("UPDATE runs SET flags=0,difficulty=5 WHERE id=?", (sat,))
    # The desktop feed and website share the ordered query and privacy boundary.
    assert call('/api/leaderboard') == (200, b'TDS1\n1200\t1\t2\tCaptain Waffle\n')
    assert call('/api/leaderboard', QUERY_STRING='edition=stv&ship=shiden')[1] == b'TDS1\n1200\t1\t2\tCaptain Waffle\n'
    assert call('/api/leaderboard', QUERY_STRING='ship=oubu')[1] == b'TDS1\n'
    # The launcher can watch only ranked runs listed here. Private shares stay link-only.
    feed = call('/leaderboard', QUERY_STRING='format=launcher&page=1')
    assert feed == (200, f'TDS3\t0\n{ranked.decode()}\tCaptain Waffle\t1,200\tShiden · ST-V Arcade · Four-ship roster · Slowdown on · Reduced sprite lag\n'.encode())
    assert call('/leaderboard', QUERY_STRING='format=launcher&page=2') == (200, b'TDS3\t0\n')
    assert call('/leaderboard', QUERY_STRING='format=launcher&page=-1')[0] == 400
    # The website, launcher and replay page all disclose changed gameplay timing.
    with closing(service.connect()) as db, db:
        db.execute("UPDATE runs SET flags=40 WHERE id=?", (sat,))
    label = "Sega Saturn · Slowdown off · Reduced input lag".encode()
    for route, query in (('/leaderboard', 'edition=saturn'), ('/leaderboard', 'format=launcher&edition=saturn'),
                         ('/r/' + sat, '')):
        body = call(route, QUERY_STRING=query)[1]
        if query == "edition=saturn":
            assert b'role="tooltip">Saturn QA' in body and "Slowdown off · Reduced input lag".encode() in body
        else:
            assert label in body
    assert service.frontend.edition(1 | 8 | 32) == "ST-V Arcade · Slowdown off · Reduced sprite lag"
    assert call('/api/leaderboard', QUERY_STRING='settings=original')[1] == b'TDS1\n'
    with closing(service.connect()) as db, db:
        db.execute("UPDATE runs SET flags=0 WHERE id=?", (sat,))
    query = 'edition=saturn&ship=hoga&settings=original'
    for route in ('/games/terra-diver-enhanced-edition', '/leaderboard'):
        body = call(route, QUERY_STRING=query)[1]
        assert sat.encode() in body and ranked not in body
        assert b'value="original" checked> Original roster and timing' in body
    assert call('/api/leaderboard', QUERY_STRING=query)[1] == b'TDS1\n4500\t0\t3\tSaturn QA\n'
    assert b'Saturn QA' not in call('/leaderboard', QUERY_STRING='format=launcher&edition=stv&settings=original')[1]
    assert b'Saturn QA' in call('/leaderboard', QUERY_STRING='format=launcher&' + query)[1]
    assert call('/api/leaderboard', QUERY_STRING='settings=unknown')[0] == 400
    with closing(service.connect()) as db, db:
        for flags in (2, 8, 16, 32, 65, 128, 4):
            db.execute("UPDATE runs SET flags=? WHERE id=?", (flags, sat))
            ids = {row['id'] for row in service.frontend.score_rows(db, 'saturn', 'all', 10, settings='original')}
            assert (sat in ids) == (flags == 4)
        db.execute("UPDATE runs SET flags=0,ship=4 WHERE id=?", (sat,))
        assert not service.frontend.score_rows(db, 'saturn', 'all', 10, settings='original')
        db.execute("UPDATE runs SET ship=3 WHERE id=?", (sat,))
    # Test the cutoff with more than ten ranked runs in the same filtered board.
    with closing(service.connect()) as db, db:
        db.executemany("INSERT INTO runs(id,tape,flags,fields,pilot,status,score,ship,created,difficulty) "
                       "VALUES(?,?,0,6000,?,'ranked',?,3,0,5)",
                       [(f'{i:032x}', data, f'Pilot {i}', 10000 + i) for i in range(12)])
    query = 'edition=saturn&ship=hoga'
    for filters in ('edition=saturn', query):
        game = call('/games/terra-diver-enhanced-edition', QUERY_STRING=filters)[1]
        assert b'<title>Terra Diver Enhanced Edition</title>' in game
        assert b'<a href="/games/terra-diver-enhanced-edition">Terra Diver Enhanced Edition</a>' in news
        assert b'alt="Terra Diver Enhanced Edition"></h1>' in game
        assert b'</header><section id="rankings"><h2 class="bar">Top 10 leaderboard</h2>' in game
        assert b'aria-current="page">Saturn (13)</a>' in game
        assert b'value="5">5 (Arcade equivalent) (13)</option>' in game
        assert game.count(b'class="replay-watch"') == game.count(b'aria-label="Replay download for ') == 10
        assert game.index(b'>Pilot 11<') < game.index(b'>Pilot 2<') and b'>Pilot 1<' not in game
        assert b'>Pilot 1<' in call('/leaderboard', QUERY_STRING=filters + '&page=2')[1]
    assert b'href="/leaderboard?edition=saturn&amp;scoring_fixes=off&amp;ship=hoga#rankings"' in game
    assert call('/games/mars-matrix')[0] == 404
    assert all(b'/games/mars-matrix' not in body for body in (game, news, call('/poll')[1]))
    assert b'id="setup"' in game and b'id="faq"' in game
    for page in (game, news):
        assert page.count(b'class="platform-download"') == 1
        for suffix in (b'Windows-x64.exe', b'Mac-Apple-Silicon.dmg', b'Linux-x64.deb', b'Linux-x64.tar.gz'):
            assert b'/downloads/Terra-Diver-Enhanced-Edition-' + suffix + b'" download' in page
        assert b'/downloads/Terra-Diver-Enhanced-Edition.zip' not in page
    with closing(service.connect()) as db, db:
        db.execute("DELETE FROM runs WHERE pilot LIKE 'Pilot %'")
        db.execute('DELETE FROM runs WHERE id=?', (sat,))
    # Simulate the upgrade from a database with publicly available, unchecked links.
    with closing(service.connect()) as db, db:
        db.execute('PRAGMA user_version=1')
    service.initialize()
    assert call(path + '.tdr')[0] == call(ranked_path + '.tdr')[0] == 409
    assert call('/worker/next', b'', auth=auth, HTTP_X_TERRA_GAMEPLAY_VERIFICATION='')[0] == 204
    assert call('/worker/next', b'', auth=auth, HTTP_X_TERRA_SINGLE_CREDIT='')[0] == 204
    for _ in range(2):
        _, raw = call('/worker/next', b'', auth=auth)
        job = json.loads(raw)
        endpoint = '/worker/' + job['id'] + '/' + job['lease']
        with closing(service.connect()) as db, db:
            db.execute('UPDATE runs SET expires=0 WHERE id=?', (job['id'],))
        assert call(endpoint, b'9999', auth=auth)[0] == 409
        endpoint = claim(job['id'].encode())
        assert call(endpoint, b'failed', auth=auth)[0] == 204
        assert call('/r/' + job['id'] + '.tdr')[0] == 422
    assert ranked not in call('/leaderboard')[1]
    assert call('/api/replays', data)[0] == 422
    assert call('/api/replays', data, 'Captain Waffle')[0] == 422
    print('Pending and failed files withheld, valid downloads intact, ranked evidence, lease expiry and migration passed.')


def check_placements():
    auth = "Bearer example-test-secret"

    def submit(pilot, score, field, flags=25):
        _, key = call("/api/replays", tape(flags=flags, events=((field, 0x800, 0, 0), (3050, 0x400, 0, 0))), pilot)
        receipt = "/api/replays/" + key.decode() + "/placement"
        assert call(receipt) == (200, b"pending")
        job = json.loads(call("/worker/next", b"", auth=auth)[1])
        assert job["id"] == key.decode()
        assert call("/worker/" + job["id"] + "/" + job["lease"], score, auth=auth)[0] == 204
        return receipt

    submit("Ada", b"400:1", 5)
    submit("Mo", b"300:1", 6)
    first = submit("Kim", b"100:1", 7)
    assert call(first) == (200, b"ranked 3 0")
    improved = submit("Kim", b"500:1", 8)
    assert call(improved) == (200, b"ranked 1 3")
    assert call(submit("KIM", b"200:1", 9)) == (200, b"unranked")
    assert call(submit("Kim", b"failed", 10)) == (200, b"failed")
    assert call(submit("Kim", b"played", 11)) == (200, b"unranked")
    assert call(submit("Kim", b"999:1", 14, flags=0)) == (200, b"ranked 1 0")
    slower = submit("kim", b"450:1", 15, flags=33)
    assert call(slower) == (200, b"unranked")
    best_id = improved.split('/')[-2].encode()
    lower_id = slower.split('/')[-2].encode()
    for path in ('/games/terra-diver-enhanced-edition', '/leaderboard'):
        board = call(path, QUERY_STRING='edition=stv&difficulty=all')[1]
        assert board.count(b'>Kim</a>') == 1
        assert call(path, QUERY_STRING='edition=saturn&difficulty=all')[1].count(b'>Kim</a>') == 1
        assert best_id in board and lower_id not in board
        assert lower_id not in call(path, QUERY_STRING='edition=stv&settings=no-slowdown')[1]
    assert call('/r/' + lower_id.decode() + '.tdr')[0] == 200
    feed = call('/api/leaderboard', QUERY_STRING='format=single-credit')[1]
    assert feed == b'TDC1\n500\t1\t1\t1\tKim\n400\t1\t1\t2\tAda\n300\t1\t1\t3\tMo\n'
    launcher = call('/leaderboard', QUERY_STRING='format=single-credit&edition=stv')[1]
    assert best_id in launcher and lower_id not in launcher
    assert call('/api/leaderboard', QUERY_STRING='format=single-credit&settings=no-slowdown')[1] == b'TDC1\n'
    submit("Mo", b"600:1", 12)
    assert call(improved) == (200, b"ranked 1 3")
    tied = submit("Sol", b"500:1", 13)
    with closing(service.connect()) as db:
        key = tied.split("/")[-2]
        ranked = service.frontend.score_rows(db, "stv", "all", 100)
        expected = next(i for i, row in enumerate(ranked, 1) if row["id"] == key)
        assert call(tied) == (200, f"ranked {expected} 0".encode())
        db.execute("DELETE FROM score_placements WHERE run_id=?", (key,))
        db.commit()
        assert call(tied) == (200, f"ranked {expected} -1".encode())
    with patch('service.time.time', return_value=2_000_000_000):
        equal = submit("KIM", b"500:1", 16)
        assert call(equal) == (200, b"unranked")
    with closing(service.connect()) as db, db:
        equal_id = equal.split('/')[-2]
        db.execute("UPDATE runs SET created=1 WHERE id IN (?,?)", (equal_id, best_id.decode()))
        expected_id = min(equal_id, best_id.decode())
        winners = service.frontend.score_rows(db, "stv", "all", 100)
        assert [r["id"] for r in winners if r["pilot"].lower() == "kim"] == [expected_id]
        assert [r["place"] for r in winners] == list(range(1, len(winners) + 1))
        assert service.frontend.score_rows(db, "stv", "all", 1, 1)[0]["id"] == winners[1]["id"]
    # Lower-scoring credits with other ships remain replayable without taking extra places.
    second = submit("Kim", b"250:3", 21)
    fourth = submit("Kim", b"50:4", 22)
    assert call(second) == (200, b"unranked")
    assert call(fourth) == (200, b"unranked")
    with closing(service.connect()) as db, db:
        db.execute("UPDATE score_placements SET place=0 WHERE run_id=?", (second.split("/")[-2],))
        db.execute("PRAGMA user_version=3")
    service.initialize()
    assert call(second) == (200, b"unranked")
    better = submit("KIM", b"550:3", 23)
    assert call(better) == (200, b"ranked 2 2")
    assert call(second) == (200, b"unranked")
    assert call(submit("Kim", b"549:3", 24)) == (200, b"unranked")
    for route in ("/leaderboard", "/games/terra-diver-enhanced-edition"):
        board = call(route, QUERY_STRING="edition=stv&difficulty=all")[1]
        assert board.count(b">Kim</a>") == 1 and better.split("/")[-2].encode() in board
        assert second.split("/")[-2].encode() not in board
    for fmt in ("single-credit", "launcher"):
        board = call("/leaderboard", QUERY_STRING=f"edition=stv&format={fmt}")[1]
        assert board.count(b"\tKim\t") == 1
    assert call("/api/leaderboard", QUERY_STRING="ship=hoga&format=single-credit")[1] == b"TDC1\n550\t3\t1\t2\tKim\n"
    print("Verified placement, previous best, unchanged rank and stable receipts passed.")


def check_provisional_scores():
    auth = "Bearer example-test-secret"
    legacy = "edition=stv&format=single-credit&levels=1"
    mixed = legacy + "&pending=1"
    baseline = call("/leaderboard", QUERY_STRING="edition=stv&verification=verified&difficulty=all")[1]
    for field, verdict in ((18, b"failed"), (19, b"played"), (20, b"750:2:4")):
        data = tape(flags=25, events=((field, 0x800, 0, 0), (3050, 0x400, 0, 0)))
        for value, pilot in (("4000", ""), ("0", "Kim"), ("4294967296", "Kim"), ("1.5", "Kim")):
            assert call("/api/replays", data, pilot, HTTP_X_TERRA_REPORTED_SCORE=value)[0] == 400
        code, key = call("/api/replays", data, "KIM", HTTP_X_TERRA_REPORTED_SCORE="4000")
        assert code == 200
        assert call("/api/replays", data, "KIM", HTTP_X_TERRA_REPORTED_SCORE="9000") == (200, key)
        for route in ("/leaderboard", "/games/terra-diver-enhanced-edition"):
            board = call(route, QUERY_STRING="edition=stv&difficulty=all")[1]
            assert key in board and b'>Unverified</span>' in board and b">4,000</td>" in board
            assert key + b".tdr" not in board and b"terradiver://watch/" + key not in board
            filtered = call(route, QUERY_STRING="edition=stv&verification=verified&difficulty=all")[1]
            assert key not in filtered and b">kim</a>" in filtered.lower()
            assert b"verification=verified" in filtered
        assert call("/leaderboard", QUERY_STRING="edition=stv&verification=verified&difficulty=all")[1] == baseline
        assert b"4000" not in call("/api/leaderboard", QUERY_STRING=legacy)[1]
        assert b"4000\t0\t1\t1\t0\t1\tKim" in call("/api/leaderboard", QUERY_STRING=mixed)[1]
        assert b"1\t0\t1\t" + key in call("/leaderboard", QUERY_STRING=mixed)[1]
        path = "/r/" + key.decode()
        assert b"Unverified" in call(path)[1] and call(path + ".tdr")[0] == 409
        job = json.loads(call("/worker/next", b"", auth=auth)[1])
        assert job["id"] == key.decode() and b"Unverified" in call(path)[1]
        assert call("/worker/" + job["id"] + "/" + job["lease"], verdict, auth=auth)[0] == 204
        board = call("/leaderboard", QUERY_STRING="edition=stv&difficulty=all")[1]
        assert b">4,000</td>" not in board and b'>Unverified</span>' not in board
        if verdict == b"750:2:4":
            assert key in board and b">750</td>" in board and call(path + ".tdr")[0] == 200
        else:
            assert key not in board and b">kim</a>" in board.lower()
    data = tape(events=((25, 0x800, 0, 0), (3050, 0x400, 0, 0)))
    assert call("/api/replays", data, "Kim", HTTP_X_TERRA_REPORTED_SHIP="4")[0] == 400
    assert call("/api/replays", data, "Kim", HTTP_X_TERRA_REPORTED_SCORE="800", HTTP_X_TERRA_REPORTED_SHIP="5")[0] == 400
    code, key = call("/api/replays", data, "Kim", HTTP_X_TERRA_REPORTED_SCORE="800", HTTP_X_TERRA_REPORTED_SHIP="3")
    assert code == 200
    def scores(query):
        return call("/api/leaderboard", QUERY_STRING=query)[1]
    assert b"800\t3" in scores(mixed + "&ship=hoga") and b"550\t3" not in scores(legacy + "&ship=hoga")
    assert scores(mixed).count(b"\tKim\n") == 1
    job = json.loads(call("/worker/next", b"", auth=auth)[1])
    assert job["id"] == key.decode()
    assert call("/worker/" + job["id"] + "/" + job["lease"], b"450:4", auth=auth)[0] == 204
    assert b"750\t2" in scores(mixed) and b"450\t4" not in scores(mixed + "&ship=oubu")
    assert scores(mixed).count(b"\tKim\n") == 1
    unknown = tape(events=((26, 0x800, 0, 0), (3050, 0x400, 0, 0)))
    assert call("/api/replays", unknown, "Kim", HTTP_X_TERRA_REPORTED_SCORE="9000")[0] == 200
    assert scores(mixed).count(b"\tKim\n") == 1 and b"9000\t0" in scores(mixed)
    print("Unverified posting, filters, stable retries, corrected scores and rejected entries passed.")


def check_pilot_history():
    with closing(service.connect()) as db:
        owner = db.execute("SELECT id FROM pilots WHERE name='Kim'").fetchone()[0]
        ranked = db.execute("SELECT id FROM runs WHERE pilot_id=? AND status='ranked'", (owner,)).fetchall()
        hidden = db.execute("SELECT id FROM runs WHERE pilot_id IS NOT ? OR status IN ('failed','unranked')", (owner,)).fetchall()
    path = "/pilots/" + owner
    code, history = call(path)
    assert code == 200 and b"Score history" in history and b"Category best" in history
    assert all(row[0].encode() in history for row in ranked)
    assert all(row[0].encode() not in history for row in hidden)
    assert path.encode() in call("/leaderboard", QUERY_STRING="edition=stv")[1]
    assert path.encode() in call("/r/" + ranked[0][0])[1]
    assert call(path, QUERY_STRING="page=0")[0] == 400
    assert call("/pilots/" + "0"*32)[0] == 404
    data = tape(events=((27, 0x800, 0, 0), (3050, 0x400, 0, 0)))
    headers = dict(HTTP_X_TERRA_GAME_VERSION="0.4.6", HTTP_X_TERRA_UPLOAD_VERSION="0.5.2", HTTP_X_TERRA_REPORTED_SCORE="123")
    assert call("/api/replays", data, "Kim", HTTP_X_TERRA_GAME_VERSION="latest")[0] == 400
    code, key = call("/api/replays", data, "Kim", **headers)
    assert code == 200
    headers["HTTP_X_TERRA_UPLOAD_VERSION"] = "0.6.0"
    assert call("/api/replays", data, "Kim", **headers) == (200, key)
    body = call(path)[1]
    assert key in body and key + b".tdr" not in body and b"0.4.6" not in body and b"0.5.2" not in body
    with closing(service.connect()) as db, db:
        assert tuple(db.execute("SELECT game_version,upload_version FROM runs WHERE id=?", (key.decode(),)).fetchone()) == ("0.4.6","0.5.2")
        assert db.execute("SELECT game_version FROM runs WHERE id=?", (ranked[0][0],)).fetchone()[0] is None
        for seq in range(30):
            db.execute("""INSERT INTO runs(id,flags,fields,tape,created,pilot,pilot_id,ship,status,score)
                          VALUES(?,1,6000,?,?,'Kim',?,2,'ranked',100)""",
                       (f"{seq:032x}", data, 2000000001 + seq, owner))
    first, second = call(path)[1], call(path, QUERY_STRING="page=2")[1]
    assert b"Older scores" in first and b"Newer scores" in second
    assert f"{29:032x}".encode() in first and f"{29:032x}".encode() not in second
    assert f"{0:032x}".encode() not in first and f"{0:032x}".encode() in second
    print("Public pilot history, ship records, pagination, private versions and legacy uploads passed.")


def check_stage_backfill():
    auth = "Bearer example-test-secret"
    stage_worker = {"HTTP_X_TERRA_STAGE_VERIFICATION": "1"}
    data = tape()
    first = b"a" * 32
    second = b"b" * 32
    with closing(service.connect()) as db, db:
        for key, name, score in ((first, "Legacy One", 900), (second, "Legacy Two", 800)):
            db.execute("INSERT INTO runs(id,tape,flags,fields,pilot,status,score,ship,difficulty,created) "
                       "VALUES(?,?,25,6000,?,'ranked',?,2,4,0)", (key.decode(), data, name, score))
            db.execute("INSERT INTO score_placements VALUES(?,?,?)", (key.decode(), 1 if key == first else 2, 0))
    with patch.dict(os.environ, {"REPLAY_STAGE_BACKFILL": "0"}):
        assert call("/worker/next", b"", auth=auth, **stage_worker)[0] == 204
    with patch.dict(os.environ, {"REPLAY_STAGE_BACKFILL": "1"}):
        assert call("/worker/next", b"", auth=auth)[0] == 204
        for key, observed in ((first, b"900:2:4:3"), (second, b"801:2:4:4")):
            status, raw = call("/worker/next", b"", auth=auth, **stage_worker)
            job = json.loads(raw)
            assert status == 200 and job["stage_backfill"] and job["id"].encode() == key
            endpoint = f'/worker/{job["id"]}/{job["lease"]}'
            public = f'/r/{job["id"]}.tdr'
            assert call(endpoint + "/tape", b"", auth=auth) == (200, data)
            assert call(public) == (200, data)
            assert key in call("/leaderboard", QUERY_STRING="edition=stv")[1]
            assert call(endpoint, observed, auth=auth)[0] == 204
            assert call(public) == (200, data)
        assert call("/worker/next", b"", auth=auth, **stage_worker)[0] == 204
    with closing(service.connect()) as db:
        assert [tuple(row) for row in db.execute("SELECT status,score,stage_reached,stage_backfill_done "
                                                  "FROM runs ORDER BY id")] == [
            ("ranked", 900, 3, 1), ("ranked", 800, None, 1)]
        assert [row[0] for row in db.execute("SELECT place FROM score_placements ORDER BY run_id")] == [1, 2]
    print("Stage backfill preserves old scores, replays and placement receipts.")


if __name__ == '__main__':
    check_stv_media_format()
    check_difficulty_format()
    check_difficulty_format(version=6)
    check_difficulty_format(version=7)
    with tempfile.TemporaryDirectory() as folder, patch.object(worker, "BIN", Path(folder)):
        installed = Path(folder) / "releases" / "0.4.14"
        installed.mkdir(parents=True)
        (installed / "TerraDiver").touch()
        (installed / "TerraDiverSTV").touch()
        assert worker.installed_versions() == "0.4.14"
        for arcade, enhanced, old, current in ((False, False, "TerraDiver", "TerraDiver"),
                                                (True, False, "TerraDiverSTV", "TerraDiverSTV"),
                                                (True, True, "TerraDiverEnhanced", "TerraDiverSTV")):
            assert worker.replay_engine(arcade, enhanced, "0.4.14") == installed / current
            assert worker.replay_engine(arcade, enhanced, None) == Path(folder) / old
            try:
                worker.replay_engine(arcade, enhanced, "0.4.13")
            except FileNotFoundError:
                pass
            else:
                raise AssertionError("Used the wrong release for a versioned recording")
        service.DB = str(Path(folder) / "versions.sqlite")
        service.initialize()
        with patch.dict(os.environ, REPLAY_WORKER_TOKEN="release-test"):
            status, key = call("/api/replays", tape(flags=1), "Test pilot", HTTP_X_TERRA_GAME_VERSION="0.4.14",
                               HTTP_X_TERRA_UPLOAD_VERSION="0.4.15")
            assert status == 200
            assert call("/worker/next", b"", auth="Bearer release-test", HTTP_X_TERRA_ENGINE_VERSIONS="0.4.140")[0] == 204
            assert call("/worker/next", b"", auth="Bearer release-test", HTTP_X_TERRA_SATURN_FIXES_VERSIONS="0.4.14")[0] == 204
            status, payload = call("/worker/next", b"", auth="Bearer release-test",
                                   HTTP_X_TERRA_STV_MEDIA_VERSIONS="0.4.14")
            assert status == 200
            job = json.loads(payload)
            assert job["id"] == key.decode() and job["game_version"] == "0.4.14"
    with tempfile.TemporaryDirectory() as folder:
        os.environ['REPLAY_WORKER_TOKEN'] = 'example-test-secret'
        service.DB = str(Path(folder) / 'test.sqlite')
        service.initialize()
        check_gameplay()
        check_single_credit()
        check()
        enhanced = tape(2, 65, bytes([7]))
        for invalid in (tape(2, 1, bytes([7])), tape(2, 67, bytes([7])), tape(2, 65, bytes([32])),
                        tape(2, 65), tape(1, 65), tape(3)):
            assert call('/api/replays', invalid)[0] == 400
        for pilot in ('', 'Enhanced pilot'):
            code, key = call('/api/replays', enhanced, pilot)
            assert code == 200
            replay = '/r/' + key.decode()
            assert call(replay + '.tdr')[0] == 409
            auth = 'Bearer example-test-secret'
            assert call('/worker/next', b'', auth=auth)[0] == 204
            code, raw = call('/worker/next', b'', auth=auth, HTTP_X_TERRA_REPLAY_VERSION='2')
            job = json.loads(raw)
            assert code == 200 and job['flags'] == 65 and job['id'] == key.decode()
            endpoint = '/worker/' + job['id'] + '/' + job['lease']
            assert call(endpoint + '/tape', b'', auth=auth) == (200, enhanced)
            assert call(endpoint, b'3500:2:4' if pilot else b'played', auth=auth)[0] == 204
            assert call(replay + '.tdr') == (200, enhanced)
            assert b'Enhanced Edition' in call(replay)[1] and b'extended bomb stock' in call(replay)[1]
        assert key in call('/games/terra-diver-enhanced-edition', QUERY_STRING='edition=enhanced')[1]
        assert b'3500\t2\t2\tEnhanced pilot' in call('/api/leaderboard', QUERY_STRING='format=2&edition=enhanced')[1]
        assert key in call('/leaderboard', QUERY_STRING='edition=all')[1]
        for edition in ('saturn', 'stv'):
            assert key not in call('/leaderboard', QUERY_STRING='edition=' + edition)[1]
        assert b'Enhanced pilot' not in call('/api/leaderboard')[1]
        with closing(service.connect()) as db, db:
            other = 'f' * 32
            db.execute("INSERT INTO runs(id,tape,flags,fields,pilot,status,score,ship,created,difficulty) "
                       "VALUES(?,?,97,6000,'Fast pilot','ranked',4100,2,0,4)", (other, tape(2, 97, bytes([4]))))
        for route in ("/leaderboard", "/games/terra-diver-enhanced-edition"):
            default = call(route)[1]
            assert key not in default and other.encode() not in default
            assert b'aria-current="page">Off</a>' in default
            fixed = call(route, QUERY_STRING="edition=arcade&scoring_fixes=on")[1]
            assert key in fixed and other.encode() in fixed and b'Scoring fixes on (partial)' in fixed
            stock = call(route, QUERY_STRING="settings=bomb-stock")[1]
            assert key in stock and other.encode() in stock
            both = call(route, QUERY_STRING="settings=all&settings=bomb-stock&settings=no-slowdown")[1]
            assert key not in both and other.encode() in both
            assert key in call(route, QUERY_STRING="edition=arcade&scoring_fixes=on&settings=slowdown&settings=no-slowdown")[1]
            assert other.encode() in call(route, QUERY_STRING="edition=arcade&scoring_fixes=on&settings=all")[1]
        enhanced_feed = 'format=single-credit&edition=enhanced&settings='
        expected = { 'slowdown': (2, key, b'Slowdown on'), 'no-slowdown': (1, other.encode(), b'Slowdown off'),
                     'bonus-step': (2, key, b'bonus step fix') }
        for setting, (place, run, label) in expected.items():
            rows = call('/leaderboard', QUERY_STRING=enhanced_feed + setting)[1].splitlines()
            assert len(rows) == 2 and rows[1].split(b'\t')[:2] == [str(place).encode(), run] and label in rows[1]
        print('Enhanced uploads, version-aware verification leases, original feeds, filters and downloads passed.')

    with tempfile.TemporaryDirectory() as folder:
        service.DB = str(Path(folder) / "placements.sqlite")
        service.initialize()
        check_placements()
        check_provisional_scores()
        check_pilot_history()

    with tempfile.TemporaryDirectory() as folder:
        service.DB = str(Path(folder) / "stage-backfill.sqlite")
        service.initialize()
        check_stage_backfill()
