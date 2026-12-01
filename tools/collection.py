"""Build Terra Diver's offline media library from the imported Japanese game discs."""
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

from saturnrecomp.disc import ISO9660, parse_cue
from . import editions
from .arranged_music import BOSSES, STAGES
from .oubu import PlayStationTrack

LIBRARY = editions.VARIANTS / 'collection'
MOVIES = {'DELOGO': 'Data East logo', 'OP_240': 'Opening',
          **{f'SCLEAR{i:02}': f'Stage {i} clear' for i in range(1, 7)},
          **{f'END{i:02}A': f'Ending {i}' for i in range(1, 5)}}
SONGS = {'OPTITLE': 'Title', 'SELECT': 'Pilot selection', 'DEMO_A': 'Demo A', 'DEMO_B': 'Demo B',
         **{name: f'Stage {i}' for i, name in enumerate(STAGES, 1)},
         **{name: f'Stage {int(name[4:6])} boss {name[6:]}'.strip() for name in BOSSES},
         'OVER': 'Game over', 'RANKING': 'Ranking', 'STAFF': 'Staff roll'}


def decoder(explicit):
    if explicit:
        return explicit
    if path := shutil.which('ffmpeg'):
        return path
    try:
        import imageio_ffmpeg
        return imageio_ffmpeg.get_ffmpeg_exe()
    except ImportError as error:
        raise ValueError('Movie import needs FFmpeg. Install ffmpeg or pass --ffmpeg /path/to/ffmpeg.') from error


def write_wav(path, data):
    if not data or len(data) % 4:
        raise ValueError(f'Incomplete stereo recording for {path.name}.')
    with wave.open(str(path), 'wb') as out:
        out.setparams((2, 2, 44100, 0, 'NONE', 'not compressed'))
        out.writeframes(data)


def movie(entry, disc, work, ffmpeg):
    stem = Path(entry.name).stem
    with disc.path.open('rb') as source:
        source.seek(disc.offset + entry.lba * 2352)
        sectors = (entry.size + 2047) // 2048
        data = source.read(sectors * 2352)
    if len(data) != sectors * 2352:
        raise ValueError(f'Truncated movie {stem}.')
    # The ISO size counts 2048-byte sectors. STR interleaves XA audio in the
    # raw 2352-byte sectors. Reading ISO user data alone loses that audio.
    frames = 0
    width, height = struct.unpack_from('<HH', data, 40)
    for sector in range(sectors):
        start = sector * 2352
        if data[start + 24:start + 28] != b'\x60\x01\x01\x80' or data[start + 28:start + 30] != b'\0\0':
            continue
        frames += 1
        if (struct.unpack_from('<I', data, start + 32)[0] != frames or
                sector != 10 * (frames - 1) or struct.unpack_from('<HH', data, start + 40) != (width, height)):
            raise ValueError(f'Unexpected frame layout in {stem}.')
    # Ten sectors per picture at double drive speed is 15 fps. Keep the
    # MDEC decoder's full-range Y, Cb and Cr planes, without re-encoding.
    video = work / f'{stem}.yuv'
    audio = work / f'{stem}.wav'
    run = subprocess.run([ffmpeg, '-hide_banner', '-loglevel', 'error', '-f', 'psxstr', '-i', 'pipe:0',
                          '-map', '0:v:0', '-c:v', 'rawvideo', '-pix_fmt', 'yuvj420p', '-f', 'rawvideo', video,
                          '-map', '0:a:0', '-c:a', 'pcm_s16le', audio], input=data, capture_output=True)
    if run.returncode or not frames or video.stat().st_size != frames * width * height * 3 // 2:
        raise ValueError(f'Could not decode every frame of {stem}: {run.stderr.decode(errors="replace")}')
    with wave.open(str(audio)) as wav:
        if (wav.getnchannels() != 2 or wav.getsampwidth() != 2 or
                abs(wav.getnframes() / wav.getframerate() - frames / 15) > 0.1):
            raise ValueError(f'Incomplete XA soundtrack for {stem}.')
    return width, height


def newspapers(disc, iso, work):
    # These five complete 320x224 TIM pictures are compressed with Data East's
    # block codec. Execute the verified disc's own unpacker during import.
    try:
        from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN
        from unicorn import mips_const as reg
    except ImportError as error:
        raise ValueError('The CG artwork importer needs the Python package unicorn.') from error
    def asset(name):
        r = iso.find(name)
        return disc.read(r.lba, r.size)
    cpu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
    cpu.mem_map(0, 0x200000)
    exe = asset('SLPS_011.72')
    cpu.mem_write(0x10000, exe[0x800:])
    for number in range(1, 6):
        stem = f'NEWSP{number}'
        packed = asset(f'X_01/SINBUN/{stem}.X')
        cpu.mem_write(0x100000, packed)
        for key, value in ((reg.UC_MIPS_REG_A0, 0x80100000), (reg.UC_MIPS_REG_A1, 0x80180000),
                           (reg.UC_MIPS_REG_SP, 0x800ff000), (reg.UC_MIPS_REG_GP, 0x800b0000)):
            cpu.reg_write(key, value)
        cpu.emu_start(0x800153b0, 0x80015580, count=16000000)
        if (cpu.reg_read(reg.UC_MIPS_REG_PC) != 0x80015580 or
                cpu.reg_read(reg.UC_MIPS_REG_S1) != 0x80100000 + len(packed) - 1 or
                cpu.reg_read(reg.UC_MIPS_REG_S2) != 0x80180000 + 9 * 8192):
            raise ValueError(f'The disc unpacker did not finish {stem}.')
        tim = cpu.mem_read(0x180000, 9 * 8192)
        if (struct.unpack_from('<III', tim) != (16, 9, 524) or
                struct.unpack_from('<HH', tim, 540) != (160, 224)):
            raise ValueError(f'Unexpected 8-bit TIM picture in {stem}.')
        palette = []
        for word in struct.unpack_from('<256H', tim, 20):
            rgb = [(word >> shift) & 31 for shift in (10, 5, 0)]
            palette.append(bytes(v << 3 | v >> 2 for v in rgb) + b'\0')
        offset = 14 + 40 + 1024
        # Negative height stores the original top-down scanlines in the BMP.
        header = struct.pack('<2sIHHI', b'BM', offset + 320 * 224, 0, 0, offset)
        info = struct.pack('<IiiHHIIiiII', 40, 320, -224, 1, 8, 0, 320 * 224, 0, 0, 256, 256)
        (work / f'{stem}.bmp').write_bytes(header + info + b''.join(palette) + tim[544:544 + 320 * 224])
        yield stem


def prepare(ffmpeg=None, core=None, bios=None, destination=LIBRARY):
    cue = editions.playstation_disc()
    editions.verify_cue(cue)
    disc = PlayStationTrack(cue)
    iso = ISO9660(disc)
    files = [r for r in iso.walk() if not r.is_dir]
    movies = {Path(r.name).stem: r for r in files if r.path.startswith('/MOVIE/')}
    dialogue = {r.lba: r for r in files if r.path.startswith('/DA/') and r.name.endswith('.DA')}
    sequences = {Path(r.name).stem for r in files if r.path.startswith('/X_SEQ/')}
    if set(movies) != MOVIES.keys() or sequences != SONGS.keys() or len(dialogue) != 30:
        raise ValueError('Unexpected movie, music or dialogue inventory for SLPS-01172.')
    music = editions.VARIANTS / 'stv/music'
    if bool(core) != bool(bios):
        raise ValueError('Supply both --core and --bios to render PlayStation music.')
    missing = [name for name in SONGS if not (music / f'{name}.pcm').is_file()]
    if missing:
        if not core:
            raise ValueError('The arranged music needs importing. Supply --core and --bios to prepare-media.')
        subprocess.run([sys.executable, editions.ROOT / 'tools/arranged_music.py', cue, core.resolve(),
                        bios.resolve(), '--output', music, '--tracks', *missing], check=True)
    ffmpeg = decoder(ffmpeg)
    saturn = editions.PRIVATE / 'disc-location.txt'
    saturn_tracks = []
    if saturn.is_file():
        saturn_tracks = parse_cue(saturn.read_text().strip())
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

        for name, title in MOVIES.items():
            item('PlayStation movies', title, name, *movie(movies[name], disc, work, ffmpeg))
        for i, stem in enumerate(newspapers(disc, iso, work), 1):
            item('PlayStation artwork', f'Newspaper {i}', stem, 320, 224, 'still')
        for name, title in SONGS.items():
            data = (music / f'{name}.pcm').read_bytes()
            if len(data) < 12 or data[:4] != b'TDM1' or struct.unpack_from('<I', data, 4)[0] * 4 != len(data) - 12:
                raise ValueError(f'Incomplete arranged music cue {name}.')
            write_wav(work / f'{name}.wav', data[12:])
            item('PlayStation arranged music', title, name)

        found = set()
        for track in parse_cue(str(cue))[1:]:
            entry = dialogue.get(track.lba)
            if not entry:
                if not any(r.name == 'DUMMY.' and r.lba == track.lba for r in files):
                    raise ValueError(f'Unidentified PlayStation audio track {track.number}.')
                continue
            if entry.size != track.frames * 2048:
                raise ValueError(f'PlayStation dialogue size differs for {entry.name}.')
            with open(track.path, 'rb') as src:
                src.seek(track.file_offset)
                samples = src.read(track.frames * 2352)
            if len(samples) != track.frames * 2352:
                raise ValueError(f'Truncated dialogue track {entry.name}.')
            stem = Path(entry.name).stem
            parts = stem.split('_')
            title = 'Stage ' + parts[0][1:] + '  /  ' + '–'.join(parts[1:])
            write_wav(work / f'{stem}.wav', samples)
            item('PlayStation radio dialogue', title, stem)
            found.add(track.lba)
        if found != dialogue.keys():
            raise ValueError('Not every stage radio cue has a matching audio track.')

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
