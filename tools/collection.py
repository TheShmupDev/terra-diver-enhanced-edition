"""Build Terra Diver's offline media library from the imported Saturn disc."""
import hashlib
import json
from pathlib import Path
import tempfile
import wave

from saturnrecomp.disc import parse_cue
from . import editions

LIBRARY = editions.VARIANTS / 'collection'
def write_wav(path, data):
    if not data or len(data) % 4:
        raise ValueError(f'Incomplete stereo recording for {path.name}.')
    with wave.open(str(path), 'wb') as out:
        out.setparams((2, 2, 44100, 0, 'NONE', 'not compressed'))
        out.writeframes(data)


def prepare(destination=LIBRARY):
    location = editions.PRIVATE / 'disc-location.txt'
    if not location.is_file():
        raise ValueError('Import the Saturn Rev A disc first.')
    saturn_tracks = parse_cue(location.read_text().strip())
    specs = json.loads((editions.ROOT / 'disc-rev-a.json').read_text())
    if len(saturn_tracks) != len(specs):
        raise ValueError('Expected the verified Rev A Saturn disc.')
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination) as temp:
        staging = Path(temp)
        work = staging / 'recordings'
        work.mkdir()
        rows = []
        def item(section, title, stem, width=0, height=0, kind=''):
            rows.append((section, title, stem, width, height, kind))

        for track in saturn_tracks[1:]:
            data = Path(track.path).read_bytes()
            spec = specs[track.number - 1]
            if (not track.is_audio or hashlib.sha1(data).hexdigest() != spec['sha1'] or
                    track.file_offset != spec['index'] * 2352 or len(data) - track.file_offset != track.frames * 2352):
                raise ValueError(f'Saturn disc track {track.number} differs from Rev A.')
            stem = f'Saturn{track.number:02}'
            write_wav(work / f'{stem}.wav', data[track.file_offset:])
            item('Saturn disc audio', f'CD track {track.number:02}', stem)
        # Publish an entire immutable generation before switching the small index.
        # A running gallery can keep playing its original generation during an import.
        digest = hashlib.sha256()
        for path in sorted(work.iterdir()):
            digest.update(path.name.encode())
            with path.open('rb') as recording:
                digest.update(hashlib.file_digest(recording, 'sha256').digest())
        library = 'media-' + digest.hexdigest()[:32]
        index = staging / 'index.tsv'
        index.write_text(''.join(f'{section}\t{title}\t{library}/{stem}\t{w}\t{h}\t{kind}\n'
                                 for section, title, stem, w, h, kind in rows), encoding='utf-8')
        built = destination / library
        if not built.is_dir():
            try:
                work.rename(built)
            except OSError:
                if not built.is_dir():
                    raise
        index.replace(destination / 'index.tsv')
    print(f'Prepared {len(rows)} entries in {destination}.')
