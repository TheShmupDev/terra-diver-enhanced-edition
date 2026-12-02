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
    env.update(headers)
    env['wsgi.input'] = io.BytesIO(data or b'')
    status = []
    body = b''.join(service.app(env, lambda code, headers: status.append(code.split()[0])))
    return int(status[0]), body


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
    assert call(complete, b'1200:2', auth=auth)[0] == 204
    assert call(complete, b'9999', auth=auth)[0] == 409
    assert b'1,200' in call('/leaderboard')[1] and ranked in call('/leaderboard')[1]
    for route in ('/games/terra-diver', '/leaderboard'):
        board = call(route)[1]
        assert ranked_path.encode() + b'.tdr' in board and b'Captain Waffle' in board
        assert key not in board  # Other players' unlisted recordings stay unlisted.
        assert ranked not in call(route, QUERY_STRING='edition=saturn')[1]
        assert ranked in call(route, QUERY_STRING='edition=stv&ship=shiden')[1]
        assert ranked not in call(route, QUERY_STRING='edition=saturn&ship=shiden')[1]
        assert ranked in call(route, QUERY_STRING='ship=shiden')[1]
        assert ranked not in call(route, QUERY_STRING='ship=oubu')[1]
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
    for route in ('/games/terra-diver', '/leaderboard'):
        overall = call(route)[1]
        assert overall.index(sat.encode()) < overall.index(ranked)
        assert sat.encode() in call(route, QUERY_STRING='ship=hoga&edition=saturn')[1]
        assert sat.encode() not in call(route, QUERY_STRING='ship=hoga&edition=stv')[1]
        assert sat.encode() not in call(route, QUERY_STRING='ship=shiden')[1]
    # The desktop feed and website share the ordered query and privacy boundary.
    assert call('/api/leaderboard') == (200, b'TDS1\n4500\t0\t3\tSaturn QA\n1200\t1\t2\tCaptain Waffle\n')
    assert call('/api/leaderboard', QUERY_STRING='edition=stv&ship=shiden')[1] == b'TDS1\n1200\t1\t2\tCaptain Waffle\n'
    assert call('/api/leaderboard', QUERY_STRING='ship=oubu')[1] == b'TDS1\n'
    # The launcher can watch only ranked runs listed here. Private shares stay link-only.
    feed = call('/leaderboard', QUERY_STRING='format=launcher&page=1')
    assert feed == (200, f'TDS3\t0\n{sat}\tSaturn QA\t4,500\tHōga · Sega Saturn\n'
                         f'{ranked.decode()}\tCaptain Waffle\t1,200\tShiden · ST-V Arcade · Four-ship roster · Reduced sprite lag\n'.encode())
    assert call('/leaderboard', QUERY_STRING='format=launcher&page=2') == (200, b'TDS3\t0\n')
    assert call('/leaderboard', QUERY_STRING='format=launcher&page=-1')[0] == 400
    # The website, launcher and replay page all disclose changed gameplay timing.
    with closing(service.connect()) as db, db:
        db.execute("UPDATE runs SET flags=40 WHERE id=?", (sat,))
    label = "Sega Saturn · No slowdown · Reduced input lag".encode()
    for route, query in (('/leaderboard', 'edition=saturn'), ('/leaderboard', 'format=launcher'),
                         ('/r/' + sat, '')):
        assert label in call(route, QUERY_STRING=query)[1]
    assert service.frontend.edition(1 | 8 | 32) == "ST-V Arcade · No slowdown · Reduced sprite lag"
    assert call('/api/leaderboard', QUERY_STRING='settings=original')[1] == b'TDS1\n'
    with closing(service.connect()) as db, db:
        db.execute("UPDATE runs SET flags=0 WHERE id=?", (sat,))
    query = 'edition=saturn&ship=hoga&settings=original'
    for route in ('/games/terra-diver', '/leaderboard'):
        body = call(route, QUERY_STRING=query)[1]
        assert sat.encode() in body and ranked not in body
        assert b'settings=original#rankings" aria-current="true">Original roster and timing' in body
    assert call('/api/leaderboard', QUERY_STRING=query)[1] == b'TDS1\n4500\t0\t3\tSaturn QA\n'
    assert b'Saturn QA' not in call('/leaderboard', QUERY_STRING='format=launcher&edition=stv&settings=original')[1]
    assert b'Saturn QA' in call('/leaderboard', QUERY_STRING='format=launcher&' + query)[1]
    assert call('/api/leaderboard', QUERY_STRING='settings=unknown')[0] == 400
    with closing(service.connect()) as db, db:
        for flags in (2, 8, 16, 32, 65, 128, 4):
            db.execute("UPDATE runs SET flags=? WHERE id=?", (flags, sat))
            ids = {row['id'] for row in service.frontend.score_rows(db, 'all', 'all', 10, settings='original')}
            assert (sat in ids) == (flags == 4)
        db.execute("UPDATE runs SET flags=0,ship=4 WHERE id=?", (sat,))
        assert not service.frontend.score_rows(db, 'all', 'all', 10, settings='original')
        db.execute("UPDATE runs SET ship=3 WHERE id=?", (sat,))
    # Test the cutoff with more than ten ranked runs in the same filtered board.
    with closing(service.connect()) as db, db:
        db.executemany("INSERT INTO runs(id,tape,flags,fields,pilot,status,score,ship,created) "
                       "VALUES(?,?,0,6000,?,'ranked',?,3,0)",
                       [(f'{i:032x}', data, f'Pilot {i}', 10000 + i) for i in range(12)])
    query = 'edition=saturn&ship=hoga'
    for filters in ('', query):
        game = call('/games/terra-diver', QUERY_STRING=filters)[1]
        assert b'<title>Terra Diver Enhanced Edition</title>' in game
        assert b'<a href="/games/terra-diver">Terra Diver Enhanced Edition</a>' in news
        assert '<h1>Terra Diver Enhanced Edition</h1><section id="rankings"><h2 class="bar">Top 10 leaderboard</h2>'.encode() in game
        assert game.count(b'aria-label="Replay download for ') == 10
        assert game.index(b'>Pilot 11<') < game.index(b'>Pilot 2<') and b'>Pilot 1<' not in game
        assert b'>Pilot 1<' in call('/leaderboard', QUERY_STRING=filters)[1]
    assert b'href="/leaderboard?edition=saturn&amp;ship=hoga#rankings"' in game
    assert call('/games/mars-matrix')[0] == 404
    assert all(b'/games/mars-matrix' not in body for body in (game, news, call('/poll')[1]))
    assert b'id="setup"' in game and b'id="faq"' in game
    assert b'href="/downloads/Terra-Diver-Playtest-Kit.zip?v=enhanced-replays-2"' in game
    with closing(service.connect()) as db, db:
        db.execute("DELETE FROM runs WHERE pilot LIKE 'Pilot %'")
        db.execute('DELETE FROM runs WHERE id=?', (sat,))
    # Simulate the upgrade from a database with publicly available, unchecked links.
    with closing(service.connect()) as db, db:
        db.execute('PRAGMA user_version=1')
    service.initialize()
    assert call(path + '.tdr')[0] == call(ranked_path + '.tdr')[0] == 409
    assert call('/worker/next', b'', auth=auth, HTTP_X_TERRA_GAMEPLAY_VERIFICATION='')[0] == 204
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


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        os.environ['REPLAY_WORKER_TOKEN'] = 'example-test-secret'
        service.DB = str(Path(folder) / 'test.sqlite')
        service.initialize()
        check_gameplay()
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
            assert call(endpoint, b'3500:2' if pilot else b'played', auth=auth)[0] == 204
            assert call(replay + '.tdr') == (200, enhanced)
            assert b'Enhanced Edition' in call(replay)[1] and b'extended bomb stock' in call(replay)[1]
        for edition in ('all', 'enhanced'):
            assert key in call('/games/terra-diver', QUERY_STRING='edition=' + edition)[1]
            assert b'3500\t2\t2\tEnhanced pilot' in call('/api/leaderboard', QUERY_STRING='format=2&edition=' + edition)[1]
        for edition in ('saturn', 'stv'):
            assert key not in call('/leaderboard', QUERY_STRING='edition=' + edition)[1]
        assert b'Enhanced pilot' not in call('/api/leaderboard')[1]
        print('Enhanced uploads, version-aware verification leases, original feeds, filters and downloads passed.')
