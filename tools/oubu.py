"""Prepare the Saturn Ōbu conversion from the Sega disc and the bundled ship files."""
import hashlib
import json
import os
from pathlib import Path
import struct
import tempfile

from saturnrecomp.disc import Disc, ISO9660, parse_cue

# Reuse the blue pilot's runtime slot. Map its webs to the matching geometry
# and speed tables. The optional native ship banks reserve the ninth lock.
WEB_TABLES = 'SOQ:0606D0F0=0000000100000002,SOQ:0606D104=0009,SOQ:0606D10C=0001'
SHIP_SPEED = 0x480  # SLPS-01172 movement speed in 8.8 fixed point
WEB_SHA1 = '5b5b85f673607273b7b40a8d306bbb5a4f97503e'


class PlayStationTrack:
    """ISO9660 reader for the first data track of an extracted PS1 disc."""
    def __init__(self, cue):
        track = parse_cue(str(cue))[0]
        if track.number != 1 or track.mode != 'MODE2/2352':
            raise ValueError('Supply the PlayStation MODE2/2352 CUE. CHD images can be extracted with chdman extractcd.')
        self.path = Path(track.path)
        self.offset = track.file_offset

    def read_sectors(self, lba, n=1):
        with self.path.open('rb') as f:
            f.seek(self.offset + 2352 * lba)
            raw = f.read(2352 * n)
        if len(raw) != 2352 * n:
            raise ValueError('Truncated PlayStation data track.')
        return b''.join(raw[i+24:i+2072] for i in range(0, len(raw), 2352))

    def read(self, lba, size):
        return self.read_sectors(lba, (size + 2047) // 2048)[:size]


def frames(asset):
    # ZIKI_03.AM stores a 16-colour CLUT followed by 80 cropped 4-bit frames.
    # A frame's signed offsets are relative to the centre of its 40x40 cell.
    result = bytearray()
    for frame in range(80):
        pos, flags, width, height, dx, dy = struct.unpack_from('<IIHHhh', asset, 44 + frame * 16)
        left, top = (40 - width) // 2 + dx, (41 - height) // 2 + dy
        if (flags != 1 or width % 2 or left < 0 or top < 0 or
                left + width > 40 or top + height > 40 or pos + width * height // 2 > len(asset)):
            raise ValueError(f'Invalid PS1 ship frame {frame}.')
        cell = bytearray(1600)
        for y in range(height):
            for x in range(width):
                packed = asset[pos + (y * width + x) // 2]
                cell[(top + y) * 40 + left + x] = (packed >> ((x % 2) * 4)) & 15
        result.extend(cell)
    return result


def ship_assets(ps_cue):
    ps = PlayStationTrack(ps_cue)
    iso = ISO9660(ps)

    def donor(name, expected):
        entry = iso.find(name)
        data = ps.read(entry.lba, entry.size)
        if hashlib.sha1(data).hexdigest() != expected:
            raise ValueError(f'Wrong PlayStation revision for {name}. Expected SLPS-01172.')
        return data

    art = donor('X_01/ZIKI_03.AM', 'e01f3c839d9235b9b7ec77b085a91bddddd72dcf')
    ac = donor('BIN/AC.BIN', '573d8d99b9cc0f207eee47c94ae446c13767cf90')
    if struct.unpack_from('<H', ac, 0x80114d68 - 0x800c66c0)[0] != SHIP_SPEED:
        raise ValueError('Unexpected PlayStation Ōbu movement speed.')
    images = frames(art)
    colours = struct.unpack_from('<16H', art, 12)
    # Both chips use R in the low five bits. Saturn colour RAM uses bit 15.
    palette = struct.pack('>15H', *(0x8000 | (c & 0x7fff) for c in colours[1:]))
    return images, palette, ac


def web_projectiles(ps):
    """Convert the two SLPS-01172 release tables to big-endian Sega records."""
    base = 0x800c66c0
    # HO-SEN indexes by lock ordinal. On a full web the ninth read reaches
    # the three words immediately following the first eight launch vectors.
    vectors = struct.unpack_from('<27I', ps, 0x800c7150 - base)
    headings = struct.unpack_from('<18H', ps, 0x800c7584 - base)
    colours = struct.unpack_from('<8H', ps, 0x800c7368 - base)
    return struct.pack('>27I26H', *vectors, *headings, *(c | 0x8000 for c in colours))


def shot_row(ps, sega, row, templates):
    """Resolve the matching Sega shot lists and verify every projectile against SLPS-01172."""
    def shots(data, endian, base, pointer):
        ids = []
        for i in range(32):
            number, = struct.unpack_from(endian + 'h', data, pointer - base + i * 2)
            if number == -1:
                return ids
            if number < 0:
                break
            ids.append(number)
        raise ValueError('Invalid primary-shot pattern.')

    ps_base, sega_base = 0x800c66c0, 0x06004000
    bank = sega[row - sega_base:row - sega_base + 32]
    refs = struct.unpack_from('<8I', ps, 0x801154c8 - ps_base)
    for guest, native in zip(refs, struct.unpack('>8I', bank)):
        ids = shots(ps, '<', ps_base, guest)
        if ids != shots(sega, '>', sega_base, native):
            raise ValueError('Primary-shot pattern differs from the PlayStation Ōbu.')
        for number in ids:
            original = struct.unpack_from('<6H', ps, 0x80114fa0 - ps_base + 12 * number)
            target = struct.unpack_from('>6H', sega, templates - sega_base + 12 * number)
            if original != target:
                raise ValueError('Primary-shot projectile differs from the PlayStation Ōbu.')
    # The shot scheduler reads three (pattern, delay) pairs for each power
    # level. Its table immediately follows the last Sega pilot's shot bank.
    for level in range(6):
        src, = struct.unpack_from('<I', ps, 0x80115530 - ps_base + level * 4)
        dst, = struct.unpack_from('>I', sega, row - sega_base + 32 + level * 4)
        if (struct.unpack_from('<6H', ps, src - ps_base) !=
                struct.unpack_from('>6H', sega, dst - sega_base)):
            raise ValueError('Primary-shot cadence differs from the PlayStation Ōbu.')
    return bank


def saturn_tables(cue):
    # Keep the original boot executable intact for the SH-2 module CRC.
    disc = Disc(str(cue))
    program = disc.iso.find('0SSSOQ.BIN')
    data = disc.read(program.lba, program.size)
    row = 0x06073c8c - 0x06004000
    table = cue.parent / 'oubu-web.bin'
    webs = table.read_bytes() if table.is_file() else b''
    if hashlib.sha1(webs).hexdigest() != WEB_SHA1:
        raise ValueError('Restore the Ōbu web parameters with port.py prepare-oubu /path/to/oubu.')
    return (WEB_TABLES + f',SOQ:0606B0EC={SHIP_SPEED:04x},SOQ:06073C6C=' +
            data[row:row + 32].hex() + ',SOQ:41001000=' + webs.hex())


SELECT_SHA1 = "c32b8d70a51ac62f6f2607ed5a1950b3352f7555"


def bundled_assets(folder, *, selector=True):
    files = {}
    for name, digest in (("oubu.bin", "1746183261890fc59d944a4f678c3683f277a971"),
                         ("oubu-web.bin", WEB_SHA1),
                         ("oubu-select.bin", SELECT_SHA1)):
        if name == "oubu-select.bin" and not selector:
            continue
        data = (folder / name).read_bytes()
        if hashlib.sha1(data).hexdigest() != digest:
            raise ValueError(f"Invalid imported ship file: {name}")
        files[name] = data
    return files


def prepare_from_ship(saturn_cue, assets, destination):
    saturn_cue = saturn_cue.resolve()
    saturn = Disc(str(saturn_cue))
    track = Path(saturn.data.path)
    spec = json.loads((Path(__file__).resolve().parents[1] / 'disc-rev-a.json').read_text())[0]
    if hashlib.sha1(track.read_bytes()).hexdigest() != spec['sha1']:
        raise ValueError('The Saturn conversion requires the Japanese Rev A data track.')
    files = bundled_assets(assets, selector=False)
    art, webs = files["oubu.bin"], files["oubu-web.bin"]
    images, palette = art[:-30], art[-30:]
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination) as temp:
        work = Path(temp)
        image = work / 'oubu.iso'
        with track.open('rb') as src, image.open('w+b') as out:
            while block := src.read(2352 * 512):
                out.write(b''.join(block[i+16:i+2064] for i in range(0, len(block), 2352)))
            def replace(path, offset, data):
                record = saturn.iso.find(path)
                if offset < 0 or offset + len(data) > record.size:
                    raise ValueError(f'Patch outside {path}.')
                out.seek(2048 * record.lba + offset)
                out.write(data)

            for player in (1, 2):
                replace(f'PLAYER/JIK2_{player}P.BIN', 80 * 8, images)
            for bank in (0x1b24, 0x1b64):
                replace('MAP.BIN', bank + 2, palette)

        lines = saturn_cue.read_text().splitlines()
        tracks = iter(saturn.tracks)
        for i, line in enumerate(lines):
            if line.lstrip().upper().startswith('FILE '):
                t = next(tracks)
                name = 'oubu.iso' if t.number == 1 else str(Path(t.path).resolve())
                lines[i] = f'FILE "{name}" BINARY'
            elif 'TRACK 01 MODE1/2352' in line:
                lines[i] = line.replace('MODE1/2352', 'MODE1/2048')
        cue = work / 'oubu.cue'
        cue.write_text('\n'.join(lines) + '\n')
        (work / 'oubu-web.bin').write_bytes(webs)
        os.replace(work / 'oubu-web.bin', destination / 'oubu-web.bin')
        os.replace(image, destination / image.name)
        os.replace(cue, destination / cue.name)
    return destination / 'oubu.cue'
