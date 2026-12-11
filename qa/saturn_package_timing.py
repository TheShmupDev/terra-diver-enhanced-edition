"""Check the packaged Saturn game on platforms without the --agent socket."""
import argparse
import csv
import gzip
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import tempfile

from campaign import campaign_input


HERE = Path(__file__).resolve().parent
SAMPLES = '060C552C:4,060C55B4:4,060C55A0:2,0607AD6C:4,060E0000:8,0608FFB8:2'
PICTURES = (3493, 3951, 3952, 5400, 7940, 120483, 120484, 120485, 120550, 121400,
            126079, 127164, 127917, 128507, 128508, 128509)


def script(recording, offset, ending):
    # The CLI changes the pad on the preceding VBlank. As in the socket
    # comparison, the disc receives its first combat input on field 4871.
    combat = 4871 - offset
    moves = {2980: 'A', 2982: '', ending: ''}
    for event in campaign_input().split(','):
        when, keys = event.split(':')
        field = int(when)
        if field >= 2980:
            field = field - 2980 + combat - 1
        if field < ending - 1:
            moves[field] = keys

    # Only repeat the life write when the original changed stock. This
    # keeps the Windows command below the process argument length limit.
    writes = [combat - 1]
    with gzip.open(recording, 'rt', newline='') as source:
        for row in csv.DictReader(source):
            field = int(row['field']) - offset
            if field >= combat - 1 and row['lives'] != '3':
                writes.append(field + 1)
    return (','.join(f'{n}:{keys}' for n, keys in sorted(moves.items())),
            ','.join(f'{n}:060C55AC=03' for n in writes))


def check(binary, cue, recording):
    reference = json.loads((HERE / 'saturn-rev-a-timing.json').read_text())
    route = next(c for c in reference['campaigns'] if c['ship'] == 1 and c['route'] == 'primary')
    if sha256(recording.read_bytes()).hexdigest() != route['recording_sha256']:
        raise ValueError('Expected the S.O.Q.-004 primary Rev A recording.')
    offset = reference['stage_one_refresh_offset']
    moves, lives = script(recording, offset, route['original_ending_refresh'] - offset)
    expected = reference['package_comparison']
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        inputs, samples = work / 'moves', work / 'samples'
        inputs.write_text(moves)
        command = [binary.resolve(), '--headless', '--accurate-drive', '--cue', cue.resolve(),
                   '--save', '-', '--settings', HERE / 'saturn-rev-a.ini', '--clock', reference['power_on_clock'],
                   '--input', '@' + str(inputs), '--out', work, '--write', lives,
                   '--vblanks', str(expected['last_native_field']), '--shot', ','.join(map(str, PICTURES)),
                   '--progress', samples, '--progress-keep', SAMPLES, '--peek', '060C55B4,060C552C,0608FFB8']
        with (work / 'engine.log').open('wb') as log:
            subprocess.run(command, cwd=work, stdout=log, stderr=subprocess.STDOUT, check=True)
        verify(work, expected, route['original_ending_score'])


def verify(work, expected, ending_score):
    # --progress reads at VBlank-IN, earlier than the field-end disc
    # sample. Compare these timestamps only with the native trace.
    trace = (work / 'samples').read_text(encoding='ascii').encode('ascii')
    if sha256(trace).hexdigest() != expected['vblank_trace_sha256']:
        raise AssertionError('Packaged gameplay trace differs from the verified native run.')
    for field in PICTURES:
        picture = (work / f'shot-{field}.png').read_bytes()
        if sha256(picture).hexdigest() != expected['picture_sha256'][str(field)]:
            raise AssertionError(f'Packaged picture differs at native field {field}.')
    result = (work / 'engine.log').read_text(errors='replace')
    if '0608FFB8: 02000000' not in result or f'060C55B4: {ending_score:08X}' not in result:
        raise AssertionError('Wrong final score or missing return to title.')
    print(f'Matched {len(trace.splitlines()):,} native trace entries and {len(PICTURES)} pictures through title.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'cue', 'recording'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    check(args.binary, args.cue, args.recording)
