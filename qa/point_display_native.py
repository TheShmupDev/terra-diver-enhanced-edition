"""After native build, use local legally imported images; no media is created or transferred."""
from concurrent.futures import ThreadPoolExecutor
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import shlex
import subprocess
import struct
import sys
from unittest.mock import patch

ARCADE_INPUT="1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:"
def pulse_fire():
    # Sustained alternating single/web fire, with short periodic movement.
    yield "2980:A"
    yield "2982:"
    for k in range(460):
        buttons=[]
        if (k//5)%2==0: buttons.append("A")
        if 20<=k%90<=23: buttons.append("LEFT")
        if 55<=k%90<=60: buttons.append("RIGHT")
        yield f"{3250+k*8}:"+ "+".join(buttons)
BASE=Path(__file__).resolve().parent

def digest(path):
    return sha256(path.read_bytes()).hexdigest()

def game(edi, engine, media, mode, root, probe):
    w=root/(edi+"-"+mode)
    w.mkdir()
    ini=w/"settings.ini"
    ini.write_text("[display]\nvsync = off\ncrt_filter = off\nfps_position = off\nrank_hud = off\nhitboxes = false\nnext_extend_location = off\n"
        f"show_enemy_base_points = {'true' if mode=='base' else 'false'}\n"
        f"show_enemy_awarded_points = {'true' if mode=='award' else 'false'}\n"
        f"show_pickup_points = {'true' if mode=='pickup' else 'false'}\n")
    ink=w/"native-ink.txt"
    screen=w/"point-display.bmp"
    env={**os.environ,"SDL_VIDEO_DRIVER":"dummy","SDL_AUDIO_DRIVER":"dummy","SDL_RENDER_DRIVER":"software",
         "TERRA_QA_POINT_SOURCE":str(ink),"TERRA_QA_POINT_SCREENSHOT":str(screen),
         "DYLD_INSERT_LIBRARIES":str(probe),"HOME":str(w),"CFFIXED_USER_HOME":str(w)}
    arcade=edi=="arcade"
    medialib=["--unified-arcade","--cartridge",str(media)] if arcade else ["--cue",str(media),"--fast-drive"]
    opening=ARCADE_INPUT if arcade else (BASE/"stage1.input").read_text().strip().split(",2980:")[0]
    tape=w/"input.txt"
    tape.write_text(opening+","+",".join(pulse_fire()))
    cmd=[str(engine),*medialib,"--settings",str(ini),"--clock","1997-01-28T12:00:00","--input","@"+str(tape),
         "--vblanks","6900","--shot","6850","--save","-","--out",str(w)]
    with (w/"game.log").open("wb") as log:
        done=subprocess.run(cmd,env=env,stdout=log,stderr=log,cwd=w,timeout=300)
    assert done.returncode==0,(edi,mode,(w/"game.log").read_text(errors="replace")[-2000:])
    return check_capture(edi, mode, w)

def check_capture(edi, mode, w):
    ink = w/"native-ink.txt"
    screen = w/"point-display.bmp"
    native_ink = ink.read_text().splitlines() if ink.is_file() else []
    # This tape has at most three bombs. Pickups refill the reserve without
    # awarding points, so a visible pickup label here would be a regression.
    if mode in ("off", "pickup"):
        assert not native_ink, (edi, mode, len(native_ink))
    else:
        assert len(native_ink) >= 2, (edi, mode, len(native_ink))
    if screen.is_file():
        assert screen.stat().st_size > 10000, (edi, mode)
    return edi,mode,digest(w/"shot-6850.png"),len(native_ink)

def check_bomb_threshold(edi, engine, media, root, probe):
    # Separately exercise the positive case in a disposable, unsaved game.
    # Use the original pickup dispatcher and a real, visible pickup slot.
    sys.path.insert(0, str(BASE.parent/"vendor/saturn-recomp/src"))
    from saturnrecomp import agent
    arcade = edi == "arcade"
    pool, callback, stock, camera = ((0x0607b9c0,0x06015db8,0x060bda2a,0x0608db58) if arcade else
                                     (0x0607def8,0x06018054,0x060c55ae,0x060900e0))
    w = root/(edi+"-bomb-threshold")
    w.mkdir()
    source = root/(edi+"-pickup")
    ini = w/"settings.ini"
    ini.write_bytes((source/"settings.ini").read_bytes())
    ink = w/"native-ink.txt"
    env = dict(SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy", SDL_RENDER_DRIVER="software",
               TERRA_QA_POINT_SOURCE=str(ink), DYLD_INSERT_LIBRARIES=str(probe),
               HOME=str(w), CFFIXED_USER_HOME=str(w))
    opts = ["--cartridge",str(media),"--unified-arcade"] if arcade else ["--cue",str(media),"--fast-drive"]
    opts += ["--clock","1997-01-28T12:00:00","--save","-","--settings",str(ini),
             "--input","@"+str(source/"input.txt")]
    # The threaded natural runs have joined before changing the child environment.
    with patch.dict(os.environ, env), agent.start(str(engine), opts, str(w)) as g:
        g.step(3210-g.vblank)
        first = pool+256*192
        for _ in range(405):
            g.step(8)
            raw = g.read(first,96*192)
            for i in range(0,len(raw),192):
                if raw[i]!=11 or raw[i+2]!=1 or int.from_bytes(raw[i+4:i+8],"big")!=callback:
                    continue
                x,y,z = struct.unpack_from(">iii",raw,i+0x34)
                cx,cy,cz = struct.unpack(">iii",g.read(camera,12))
                if cz-z < 16*65536 or abs(x-cx)*256 > 140*(cz-z) or abs(y-cy)*256 > 78*(cz-z):
                    continue
                g.write(first+i+0x70,b"\x00\x03")
                g.write(stock,b"\x06")
                g.step(2)
                assert not ink.exists(), (edi,"stock 6")
                g.write(stock,b"\x07")
                g.step(5)
                assert ink.exists() and len(ink.read_text().splitlines()) >= 2, (edi,"stock 7")
                return
    raise AssertionError((edi,"no visible pickup"))

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("stv","cartridge","saturn","cue","output"):
        p.add_argument(name,type=lambda s:Path(s).resolve())
    p.add_argument("--edition",choices=("arcade","saturn","both"),default="both")
    args=p.parse_args()
    args.output.mkdir()
    probe=args.output/"point-probe.dylib"
    flags=shlex.split(subprocess.check_output(["pkg-config","--cflags","sdl3"],text=True))
    subprocess.run(["cc","-dynamiclib","-undefined","dynamic_lookup",*flags,
        str(BASE/"point_display_source_probe.c"),"-o",str(probe)],check=True)
    eds=[("arcade",args.stv,args.cartridge),("saturn",args.saturn,args.cue)]
    with ThreadPoolExecutor(max_workers=3) as ex:
        jobs=[ex.submit(game,edi,binary,media,mode,args.output,probe)
          for edi,binary,media in eds if args.edition in (edi,"both") for mode in ("off","base","award","pickup")]
        result=[x.result() for x in jobs]
    for edi, binary, media in eds:
        selected=[x for x in result if x[0]==edi]
        if selected:
            assert len(set(h for _,_,h,_ in selected))==1,(edi,selected)
            check_bomb_threshold(edi, binary, media, args.output, probe)
    print(json.dumps(result,indent=2))
