"""Compare a stock and corrected Saturn executable using your own Rev A cue."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import zlib


def rgb_png(path):
    data = path.read_bytes()
    i = 8
    packed = bytearray()
    while i < len(data):
        size, tag = struct.unpack_from(">I4s", data, i)
        chunk = data[i + 8:i + 8 + size]
        i += size + 12
        if tag == b"IHDR":
            w, h, bits, mode, *flags = struct.unpack(">IIBBBBB", chunk)
            assert bits == 8 and mode in (2, 6) and flags == [0, 0, 0], path
            channels = 3 if mode == 2 else 4
        elif tag == b"IDAT":
            packed.extend(chunk)
    raw = zlib.decompress(packed)
    step = w * channels
    prior = bytearray(step)
    out = bytearray()
    for y in range(h):
        filt = raw[y * (step + 1)]
        raw_start = 1 + y * (step + 1)
        row = bytearray(raw[raw_start:raw_start + step])
        if filt:
            for x in range(step):
                a = row[x - channels] if x >= channels else 0
                b = prior[x]
                c = prior[x - channels] if x >= channels else 0
                if filt == 1:
                    pred = a
                elif filt == 2:
                    pred = b
                elif filt == 3:
                    pred = (a + b) // 2
                else:
                    n = a + b - c
                    pred = min((a, b, c), key=lambda value: abs(n - value))
                row[x] = (row[x] + pred) & 255
        out.extend(row if channels == 3 else (v for x, v in enumerate(row) if x % 4 != 3))
        prior = row
    return w, h, out


def fingerprint(path):
    w, h, raw = rgb_png(path)
    strong_purple = sum(r > 95 and b > 95 and g < .68 * min(r, b)
                        for r, g, b in zip(raw[::3], raw[1::3], raw[2::3])) / (w * h)
    return round(strong_purple, 5), hashlib.sha256(raw).hexdigest()


def verify(args):
    args.out.mkdir()
    blank = args.out / "empty-ships"
    blank.mkdir()
    sdl = os.environ | dict(SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
    flags = subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS if os.name == "nt" else 0
    end = 30000 if args.loops == 3 else 17500
    fields = [4140, 4188, 4212, 4236, 4260, 4284, 4308, 4332, 4380, 4428,
              *range(15960, 16500, 12)]
    if args.loops == 3:
        fields += list(range(26880, 29600, 24))
    dump_fields = (4212, 4284, 4332, 16296, 28320) if args.loops == 3 else (4212, 4284, 4332, 16296)
    proof = {}
    for lang in ("english", "raizing", "japanese"):
        runs = args.out / lang
        runs.mkdir()
        ini = runs / "settings.ini"
        ini.write_text("[display]\nrank_hud=off\ncrt_filter=off\n"
                       "early_sprites=false\npreview_sprites=false\n"
                       "[game]\nbomb_scoring_fixes=false\nlanguage=" + lang + "\n")
        scenes, dumps, shots = {}, {}, {}
        for name, exe in (("before", args.before), ("after", args.after)):
            d = runs / name
            d.mkdir()
            trace = d / "scenes.txt"
            cmd = [exe, "--cue", args.cue, "--headless", "--settings", ini,
                   "--ship-library", blank, "--save", "-", "--clock", "1997-01-28T12:00:00",
                   "--vblanks", str(end), "--out", d, "--progress", trace,
                   "--progress-keep", "0608FFB8:2,06090138:4",
                   "--shot", ",".join(map(str, fields)), "--dump", ",".join(map(str, dump_fields))]
            print(lang, name, flush=True)
            with (d / "runtime.log").open("w") as log:
                subprocess.run(cmd, cwd=d, env=sdl, stdout=log, stderr=log, check=True,
                               timeout=args.timeout, creationflags=flags)
            scenes[name] = trace.read_bytes()
            dumps[name] = {f: hashlib.sha256((d / f"dump-{f}.bin").read_bytes()).hexdigest()
                           for f in dump_fields}
            shots[name] = {f: fingerprint(d / f"shot-{f}.png") for f in fields}
        assert scenes["before"] == scenes["after"], (lang, "guest scene timing changed")
        assert dumps["before"] == dumps["after"], (lang, "guest video state changed")
        times = []
        for line in scenes["before"].decode().splitlines():
            f, scene, *_ = line.split()
            if scene in ("0F18", "0F19", "0F1A"):
                times.append((int(f), scene))
        assert len(times) == 3 * args.loops, (lang, times)
        spans = [(times[i][0], times[i + 2][0] + 1) for i in range(0, len(times), 3)]
        changed = [f for f in fields if shots["before"][f][1] != shots["after"][f][1]]
        assert all(any(a <= f <= b for a, b in spans) for f in changed), (lang, changed, spans)
        if args.reference_release:
            # A known-good build already contains the attract-mode fix.
            assert not changed, (lang, changed)
            for a, b in spans:
                samples = [shots["after"][f][0] for f in fields if a <= f <= b]
                assert samples and max(samples) < .05, (lang, a, b, samples)
        elif lang == "japanese":
            assert not changed, (lang, changed)
        else:
            for a, b in spans:
                bad = [f for f in fields if a <= f <= b and shots["before"][f][0] > .25]
                assert bad and all(shots["after"][f][0] < .05 for f in bad), (lang, spans, bad)
        proof[lang] = dict(scenes=times, modified_frame_samples=changed, unchanged_guest_dumps=dumps["after"])
        (args.out / "receipt.json").write_text(json.dumps(proof, indent=2) + "\n")
        print(lang, proof[lang], flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("before", "after", "cue", "out"):
        p.add_argument(name, type=lambda value: Path(value).resolve())
    p.add_argument("--loops", type=int, choices=(2, 3), default=3)
    p.add_argument("--reference-release", action="store_true",
                   help="Compare against a known-good release instead of the original broken build")
    p.add_argument("--timeout", type=int, default=150)
    verify(p.parse_args())
