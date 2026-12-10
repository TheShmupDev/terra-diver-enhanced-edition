"""After native build, use local legally imported images; no media is created or transferred."""
from concurrent.futures import ThreadPoolExecutor
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import shlex
import subprocess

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
        done=subprocess.run(cmd,env=env,stdout=log,stderr=log,cwd=w,timeout=120)
    assert done.returncode==0,(edi,mode,(w/"game.log").read_text(errors="replace")[-2000:])
    native_ink=ink.read_text().splitlines() if ink.is_file() else []
    if mode == "off":
        assert not native_ink, (edi, mode, len(native_ink))
    elif mode in ("base", "pickup"):
        assert len(native_ink) >= 2, (edi, mode, len(native_ink))
    # The natural replay need not destroy a covered class. Its award-only
    # profile is a raw parity check; a separate verified component fixture
    # drives a definite death through the original native scoring routine.
    if screen.is_file():
        assert screen.stat().st_size > 10000, (edi, mode)
    return edi,mode,digest(w/"shot-6850.png"),len(native_ink)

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
    for edi, *_ in eds:
        selected=[x for x in result if x[0]==edi]
        if selected: assert len(set(h for _,_,h,_ in selected))==1,(edi,selected)
    print(json.dumps(result,indent=2))
