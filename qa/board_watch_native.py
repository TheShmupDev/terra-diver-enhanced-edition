"""Native Mac pause-board QA; link against board_replay_curl_fixture.cpp, never ship it."""
import os, struct, subprocess, tempfile, time, sys
from pathlib import Path
from pad_fixture import build_pad

def until(fn, deadline=8):
    stop=time.monotonic()+deadline
    while time.monotonic()<stop:
        if fn(): return
        time.sleep(.04)
    raise AssertionError('timed out '+str(fn))

def run(binary, media, arcade, work):
    fifo=work/'keys'; os.mkfifo(fifo)
    log=work/'game.log'; route=work/'curl'; calls=work/'calls'
    records=work/'routes'; records.mkdir()
    delay=work/'delay'; complete=work/'complete'; delay.touch()
    # This synthetic native replay format exercise is not a score or a claim of authentic inputs.
    stored=b'TDRP'+struct.pack('<BBI',1,int(arcade),450)
    digest=2166136261
    for b in stored: digest=((digest^b)*16777619)&0xffffffff
    stored+=struct.pack('<I',digest)
    (records/'valid').write_bytes(stored)
    (records/'feed').write_text('TDC6\n1000\t1\t1\t1\t4\t0\t1\t0\t'+'a'*32+'\tSame Pilot\n1000\t2\t1\t2\t4\t1\t1\t0\t-\tSame Pilot\n1000\t2\t1\t3\t4\t0\t1\t0\t-\tSame Pilot\n1000\t2\t1\t4\t4\t0\t1\t0\t'+'b'*32+'\tSame Pilot\n')
    route.write_text(f'''#!/bin/sh
echo "$1" >> "{calls}"
case "$1" in
  https://shmupdev.com/api/leaderboard[?]*) /bin/cat "{records}/feed";;
  https://shmupdev.com/r/{'a'*32}.tdr) printf 'not a replay200';;
  https://shmupdev.com/r/{'b'*32}.tdr)
    if test -f "{delay}"; then /bin/sleep 0.85; fi
    /bin/cat "{records}/valid"; printf '200'; : > "{complete}";;
  *) exit 23;;
esac
'''); route.chmod(0o700)
    fake_home=work/'profile'; fake_home.mkdir()
    cfg=work/'settings.ini'; cfg.write_text('[display]\nvsync = off\n')
    record=work/'queue'; record.mkdir()
    padlib=build_pad(work)
    env={**os.environ,'SDL_VIDEO_DRIVER':'dummy','SDL_AUDIO_DRIVER':'dummy','SDL_RENDER_DRIVER':'software','TERRA_QA_CONTROLLERS':str(fifo),'TERRA_QA_WATCH':str(route),'CFFIXED_USER_HOME':str(fake_home),'HOME':str(fake_home),'DYLD_INSERT_LIBRARIES':str(padlib)}
    args=[binary, '--cartridge' if arcade else '--cue', media,
          '--settings',cfg,'--out',work,'--save','-', '--ranked-replays',record]
    with fifo.open('r+b',buffering=0) as pad, log.open('wb') as out, subprocess.Popen(args,cwd=work,env=env,stdout=out,stderr=out) as game:
        def press(*keys):
            for k in keys: pad.write(bytes([107,0,k]));time.sleep(.095)
        def controller(button):
            pad.write(bytes([ord('b'),0,button]));time.sleep(.14)
            pad.write(bytes([ord('u'),0,button]));time.sleep(.14)
        def has(needle):
            return calls.exists() and needle in calls.read_text()
        try:
            time.sleep(2)
            assert game.poll() is None, log.read_text()
            press(41,*([82]*3),40) # from Resume, wrap up through Quit and Restart to Online leaderboard
            until(lambda:has('/api/leaderboard'))
            time.sleep(.65) # mocked curl exited; poll and parse its bytes before selecting
            assert game.poll() is None
            press(60) # F3: the other edition is browseable, never launches from this session.
            until(lambda:calls.read_text().count('/api/leaderboard') >= 2)
            time.sleep(.25)
            press(40,40,60)
            assert not has('/r/')
            pad.write(bytes([ord('m'),127,107])) # Mouse opens an available first row.
            time.sleep(.25)
            press(41) # Back dismisses the row, not the board. No request.
            assert not has('/r/')
            press(40,40) # invalid first recording; failure stays in current game
            until(lambda:has('/r/'+'a'*32))
            time.sleep(.25); assert game.poll() is None
            press(41,81,40,40,81,40,40) # Pending and no-replay rows do not open modals/download.
            assert calls.read_text().count('/r/')==1
            pad.write(bytes([ord('+'),0,0])); time.sleep(.35)
            controller(12); controller(0); controller(0) # D-pad Down, A to select, A to confirm
            until(lambda:has('/r/'+'b'*32))
            controller(1) # B cancels while the download is still in flight.
            until(complete.exists)
            time.sleep(.35)
            assert game.poll() is None and not list(fake_home.rglob('watch.tdr'))
            assert '--play-replay' not in subprocess.check_output(['/bin/ps','-ww','-o','command=','-p',str(game.pid)],text=True)
            delay.unlink()
            controller(0); controller(0) # Open the same focused row and confirm anew.
            until(lambda:calls.read_text().count('/r/'+'b'*32)==2)
            until(lambda:'--play-replay' in subprocess.run(['/bin/ps','-ww','-o','command=','-p',str(game.pid)], text=True,capture_output=True).stdout)
            argv=subprocess.check_output(['/bin/ps','-ww','-o','command=','-p',str(game.pid)],text=True)
            assert '--ranked-replays' not in argv and '--save' not in argv,argv
            assert game.wait(timeout=18)==0,log.read_text()
            assert not list(record.iterdir()), list(record.iterdir())
            assert not list(fake_home.rglob('playing.tdr')), 'temporary replay was not cleaned'
            print('View same-edition replay by exact ID, invalid/pending/cancel safe, playable exit and zero uploads PASS',binary)
        except Exception:
            print(calls.read_text() if calls.exists() else 'No mocked requests', flush=True)
            print(log.read_text()[-4500:], flush=True)
            raise
        finally:
            if game.poll() is None: game.terminate();game.wait(timeout=10)
        print(log.read_text()[-900:])
if __name__=='__main__':
    with tempfile.TemporaryDirectory(prefix="terra-board-watch-") as scratch:
        run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve(),sys.argv[3]=='arcade',Path(scratch))
