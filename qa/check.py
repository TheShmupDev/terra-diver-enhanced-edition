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
FRAMES = (300, 1700, 2050, 2979, 3350, 3805, 4400, 4800)


def verify(binary, cue, out):
    out.mkdir(exist_ok=True, parents=True)
    route = (HERE / 'stage1.input').resolve()
    settings = Path(__file__).with_name('original-video.ini').resolve()
    args = [str(binary.resolve()), '--cue', str(cue.resolve()), '--headless', '--settings', str(settings), '--save', '-',
            '--clock', '1997-01-28T12:00:00', '--input', '@' + str(route), '--vblanks', '4800',
            '--shot', ','.join(map(str, FRAMES)), '--coverage', str(out / 'coverage.tsv'),
            '--wav', str(out / 'audio.wav'), '--out', str(out)]
    proc = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
    log = proc.stdout.decode(errors='replace')
    (out / 'log.txt').write_text(log, encoding='utf-8')
    if proc.returncode or 'after 4800 VBlanks' not in log or 'FATAL' in log:
        raise RuntimeError(log[-1800:])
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
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        result = verify(args.binary, args.cue, args.out.resolve() if args.out else Path(tmp))
    print(json.dumps(result, indent=2))
    expected = json.loads((HERE / 'stage1-checkpoints.json').read_text())
    host = f'{sys.platform}-{platform.machine().lower()}'
    if result['frames'] != expected['frames'] or result['pcm_sha256'] != expected['pcm_sha256'].get(host):
        raise SystemExit('Stage 1 differs from the verified native checkpoints.')
