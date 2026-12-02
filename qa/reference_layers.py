"""Check Saturn layer composition separately from game execution, using video memory from an original-disc replay."""
import argparse
from array import array
import ctypes
from io import BytesIO
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops
from campaign import campaign_input, CHECKPOINTS
from reference import Core, INTRO, OPTIONS, ROOT, presses
from saturnrecomp.reference import INPUT_POLL


def record(core_path, bios, cue, directory, until):
    if until < 5201 or until > 185000:
        raise ValueError('--until must be between 5201 and 185000.')
    directory.mkdir(parents=True, exist_ok=True)
    modules = {p.read_bytes()[:32]: p.stem for p in (ROOT / 'private/modules').glob('STG_*.BIN')}
    if len(modules) != 7:
        raise RuntimeError('Prepare the Rev A disc before recording reference stages.')
    intro, route = presses(INTRO), presses(campaign_input())
    seen = set()
    # Long-running campaign and attract screens, with additional samples after each stage load.
    fields = {n + 1890 for n in CHECKPOINTS} | {5200, 6200, 8000}
    with tempfile.TemporaryDirectory() as saves:
        (Path(saves) / (cue.stem + '.smpc')).write_bytes(bytes.fromhex('01 19 97 21 28 11 59 33 00 00 00 00'))
        options = dict(OPTIONS, beetle_saturn_autortc='disabled', beetle_saturn_midsync='enabled')
        core = Core(str(core_path), str(bios), str(cue), options=options, save_dir=saves)
        lib = core.lib
        lib.retro_serialize_size.restype = ctypes.c_size_t
        lib.retro_serialize.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
        lib.retro_serialize.restype = ctypes.c_bool
        state = ctypes.create_string_buffer(lib.retro_serialize_size())
        sprite_plane = None
        polls = 0
        captured_layers = False

        # The core polls at field entry and again as the beam enters the bottom
        # border, before the VBlank handler can change the next field's tiles.
        @INPUT_POLL
        def sample_displayed_layers():
            nonlocal polls, captured_layers
            polls += 1
            if polls == 2 and sprite_plane is not None:
                captured_layers = lib.retro_serialize(state, len(state))

        lib.retro_set_input_poll(sample_displayed_layers)
        try:
            for field in range(1, until + 1):
                for port, buttons in (intro.get(field, []) if field < 4871 else route.get(field - 1891, [])):
                    core.pads[port] = buttons
                if field >= 4870:
                    core.write(0x060C55AC, b'\x03')
                polls = 0
                captured_layers = False
                core.run()
                core.audio.clear()
                if sprite_plane is not None:
                    if not captured_layers:
                        raise RuntimeError(f'Missing bottom-border video state at field {field}.')
                    _, layers = video_sections(state.raw)
                    (directory / f'video-{field}.bin').write_bytes(sprite_plane + background_snapshot(layers))
                    frame = core.frame
                    Image.frombytes('RGB', (frame.width, frame.height), frame.rgb).save(directory / f'{field}.png')
                    sprite_plane = None
                if field == 4410 and core.read32(0x0607AD6C) != 0x28120038:
                    raise RuntimeError('Stage 1 seed differs from the normal-life comparison.')
                if field < 4870:
                    continue
                module = modules.get(core.read(0x060E0000, 32))
                if module and module not in seen:
                    seen.add(module)
                    fields.update(field + offset for offset in (750, 2100, 3800))
                if field in fields and field < until:
                    if not lib.retro_serialize(state, len(state)):
                        raise RuntimeError(f'Could not capture the sprite plane at field {field}.')
                    sprites, _ = video_sections(state.raw)
                    sprite_plane = sprite_snapshot(sprites)
        finally:
            core.close()
    if until == 185000 and seen != set(modules.values()):
        raise RuntimeError(f'Missing reference stages: {set(modules.values()) - seen}')


def state_sections(data, names):
    # The pinned core serializes each section as a sized list of named byte arrays.
    pos = 32
    end, = struct.unpack_from('<I', data, 20)
    if not 32 <= end <= len(data):
        raise ValueError('Invalid reference save length')
    sections = {}
    while pos < end:
        name = data[pos:pos + 32].split(b'\0')[0]
        length, = struct.unpack_from('<I', data, pos + 32)
        pos += 36
        limit = pos + length
        if limit > end:
            raise ValueError('Truncated reference section')
        if name in names:
            fields = sections[name] = {}
            while pos < limit:
                n = data[pos]
                key = data[pos + 1:pos + n + 1]
                pos += n + 1
                size, = struct.unpack_from('<I', data, pos)
                pos += 4
                fields[key] = data[pos:pos + size]
                pos += size
            if pos != limit:
                raise ValueError('Truncated reference field')
        pos = limit
    return sections


def video_sections(data):
    sections = state_sections(data, (b'VDP1', b'VDP2'))
    return sections[b'VDP1'], sections[b'VDP2']


def bus_bytes(words):
    result = bytearray(words)
    result[::2], result[1::2] = words[1::2], words[::2]
    return result


def sprite_snapshot(sprites):
    if sprites[b'VDP1_TVMR'][0] & 7:
        raise ValueError('Expected a 16-bit sprite framebuffer.')
    # At field entry the upcoming scanout plane still has its draw-buffer index.
    fb = sprites[b'&FB[0][0]']
    offset = sprites[b'FBDrawWhich'][0] * 0x40000
    return bus_bytes(fb[offset:offset + 0x40000])


def background_snapshot(layers):
    if int.from_bytes(layers[b'RawRegs'][:2], 'little') >> 6 & 3:
        raise ValueError('Expected progressive campaign video.')
    cram = layers[b'CRAM']
    if layers[b'CRAM_Mode'][0] == 2:
        # The reference keeps the high and low words of each RGB entry in separate banks.
        halves = [array('H', bank) for bank in (cram[:0x800], cram[0x800:])]
        cram = array('H', (word for pair in zip(*halves) for word in pair)).tobytes()
    return b''.join(bus_bytes(v) for v in (layers[b'VRAM'], cram, layers[b'RawRegs']))


def check(compositor, directory):
    states = sorted(directory.glob('video-*.bin'), key=lambda p: int(p.stem[6:]))
    if not states:
        raise ValueError('No reference video states were found.')
    exact = 0
    for path in states:
        field = int(path.stem[6:])
        result = subprocess.run([compositor], input=path.read_bytes(), stdout=subprocess.PIPE, check=True)
        native = Image.open(BytesIO(result.stdout)).convert('RGB')
        with Image.open(directory / f'{field}.png') as png:
            ref = png.convert('RGB')
        x, y = (ref.width - native.width) // 2, (ref.height - native.height) // 2
        red, green, blue = ImageChops.difference(ref.crop((x, y, x + native.width, y + native.height)), native).split()
        same = ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()[0]
        different = native.width * native.height - same
        exact += different == 0
        if different:
            print(f'Saturn field {field}: {different} pixels differ.')
    print(f'{exact}/{len(states)} original-disc compositions match every visible pixel.')
    return exact == len(states)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    capture = sub.add_parser('record')
    for name in ('core', 'bios_directory', 'cue', 'directory'):
        capture.add_argument(name, type=Path)
    capture.add_argument('--until', type=int, default=185000, help='final Saturn field to play')
    replay = sub.add_parser('check')
    replay.add_argument('compositor', type=Path)
    replay.add_argument('directory', type=Path)
    replay.add_argument('--report-only', action='store_true')
    opts = parser.parse_args()
    if opts.command == 'record':
        record(opts.core.resolve(), opts.bios_directory.resolve(), opts.cue.resolve(), opts.directory, opts.until)
    elif not check(opts.compositor.resolve(), opts.directory) and not opts.report_only:
        sys.exit(1)
