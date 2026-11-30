"""Cold boot, choose the first pilot, play Stage 1 and verify native checkpoints."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import sys
import subprocess
import tempfile
import wave

HERE = Path(__file__).resolve().parent
PILOT_FIELDS = (1950, 1980, 2000, 2020, 2040, 2050)
# The controller tape and the original pixel budgets share the timeline of the
# recording. Anchor combat to the first Stage 1 update after the boot-time save.
RECORDED_STAGE_ENTRY = 2522
NATIVE_STAGE_ENTRY = 2523


def replay_field(field, source, target):
    return field + target - source if field >= source else field


STAGE_FIELDS = tuple(replay_field(n, RECORDED_STAGE_ENTRY, NATIVE_STAGE_ENTRY) for n in
                     (2979, 2984, 3000, 3020, 3080, 3082, 3150, 3250, 3350, 3805, 4400, 4800))
FRAMES = (300, 1700, *PILOT_FIELDS, *STAGE_FIELDS)


def verify(binary, cue, out, capture_all=False):
    out.mkdir(exist_ok=True, parents=True)
    events = []
    for event in (HERE / 'stage1.input').read_text().strip().split(','):
        field, buttons = event.split(':', 1)
        events.append(f'{replay_field(int(field), RECORDED_STAGE_ENTRY, NATIVE_STAGE_ENTRY)}:{buttons}')
    route = (out / 'stage1-replay.input').resolve()
    route.write_text(','.join(events))
    settings = Path(__file__).with_name('original-video.ini').resolve()
    captures = (*FRAMES[:2], *PILOT_FIELDS, *range(STAGE_FIELDS[0], STAGE_FIELDS[-1] + 1)) if capture_all else FRAMES
    args = [str(binary.resolve()), '--fast-drive', '--cue', str(cue.resolve()), '--headless', '--settings', str(settings), '--save', '-',
            '--clock', '1997-01-28T12:00:00', '--input', '@' + str(route), '--vblanks', str(STAGE_FIELDS[-1]),
            '--watch', '060C552C:060C552F', '--watch-vblanks', f'{NATIVE_STAGE_ENTRY - 1}:{NATIVE_STAGE_ENTRY - 1}',
            '--shot', ','.join(map(str, captures)), '--coverage', str(out / 'coverage.tsv'),
            '--wav', str(out / 'audio.wav'), '--out', str(out)]
    proc = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
    log = proc.stdout.decode(errors='replace')
    (out / 'log.txt').write_text(log, encoding='utf-8')
    if proc.returncode or f'after {STAGE_FIELDS[-1]} VBlanks' not in log or 'FATAL' in log:
        raise RuntimeError(log[-1800:])
    # The game increments its counter before the VBlank that exposes the picture.
    if not any('store32 060C552C = 00000001 ' in line and f'VBlank {NATIVE_STAGE_ENTRY - 1})' in line
               for line in log.splitlines()):
        raise RuntimeError('The first combat update moved relative to the Stage 1 recording.')
    covered = {}
    for line in (out / 'coverage.tsv').read_text().splitlines():
        module, _, _, ran = line.split()
        if ran == '1':
            covered[module] = covered.get(module, 0) + 1
    if not all(covered.get(module) for module in ('SOQ', 'STG_E', 'STG_B')):
        raise RuntimeError('Missing expected executable module coverage.')
    frames = {str(n): hashlib.sha256((out / f'shot-{n}.png').read_bytes()).hexdigest() for n in FRAMES}
    with wave.open(str(out / 'audio.wav')) as audio:
        samples = audio.readframes(audio.getnframes())
        if audio.getnchannels() != 2 or audio.getframerate() != 44100 or not any(samples):
            raise RuntimeError('Expected non-silent 44.1 kHz stereo audio.')
    return dict(frames=frames, pcm_sha256=hashlib.sha256(samples).hexdigest(), covered=covered)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('cue', type=Path)
    parser.add_argument('--out', type=Path, help='keep local screenshots, audio and coverage')
    parser.add_argument('--all-fields', action='store_true', help='also capture every field of the Stage 1 replay')
    args = parser.parse_args()
    if args.all_fields and not args.out:
        parser.error('--all-fields requires --out to retain the captures')
    with tempfile.TemporaryDirectory() as tmp:
        result = verify(args.binary, args.cue, args.out.resolve() if args.out else Path(tmp), args.all_fields)
    print(json.dumps(result, indent=2))
    expected = json.loads((HERE / 'stage1-checkpoints.json').read_text())
    host = f'{sys.platform}-{platform.machine().lower()}'
    if result['frames'] != expected['frames'] or result['pcm_sha256'] != expected['pcm_sha256'].get(host):
        raise SystemExit('Stage 1 differs from the verified native checkpoints.')
