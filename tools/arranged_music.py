"""Render SLPS-01172's music with the disc's own sequencer for native ST-V playback."""
import argparse
import ctypes as C
import hashlib
from pathlib import Path
import shutil
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'vendor/saturn-recomp/src')]
from saturnrecomp.disc import ISO9660
from saturnrecomp.reference import Core, DEVICE_JOYPAD, MEMORY_SYSTEM_RAM
from tools.oubu import PlayStationTrack

# These addresses are in the original Japanese executable and its sound work RAM.
DRIVER, STATUS = 0x80160000, 0x8015ff00
SEQ, VH, VB = 0x80168000, 0x80170000, 0x80180000
CURSOR = 0x800be320
SCENES = ('DEMO_A', 'DEMO_B', 'OPTITLE', 'OVER', 'RANKING', 'SELECT', 'STAFF')
STAGES = tuple(f'STG{i:02d}' for i in range(1, 7))
BOSSES = tuple(f'BOSS{i:02d}' for i in range(1, 6)) + ('BOSS06A', 'BOSS06B', 'BOSS06C')


class Reader(Core):
    capture = False
    samples = None

    def _input(self, port, device, index, ident):
        if port or device != DEVICE_JOYPAD:
            return 0
        if ident == 256:
            return sum(1 << key for key in self.pads[0])
        return int(ident in self.pads[0])

    def _video(self, *args):
        pass

    def _batch(self, data, frames):
        if self.capture:
            self.samples.extend(C.string_at(data, frames * 4))
        return frames

    def _sample(self, left, right):
        if self.capture:
            self.samples.extend(struct.pack('<hh', left, right))

    def put(self, address, data):
        C.memmove(self.ram + (address & 0x1fffff), data, len(data))

    def word(self, address):
        return C.c_uint32.from_address(self.ram + (address & 0x1fffff)).value

    def code(self, address, words):
        self.put(address, struct.pack(f'<{len(words)}I', *words))


def load(register, value):
    return [0x3c000000 | register << 16 | value >> 16,
            0x34000000 | register << 21 | register << 16 | (value & 0xffff)]


def call(address):
    return [0x0c000000 | ((address >> 2) & 0x03ffffff), 0]


def jump(address):
    return 0x08000000 | ((address >> 2) & 0x03ffffff)


def move(destination, source):
    return (source << 21) | (destination << 11) | 0x21


def install_player(core):
    # Use a separate stack for VAB allocation. Silence CD dialogue and release
    # old voices. VBlank and SPU interrupts continue in the game's own driver.
    setup = (load(29, 0x801dc000) + call(0x8001ddd0) + load(4, 0x1f801d8c)
             + load(5, 0xffff) + [0xa4850000, 0xa4850002, 0xa4800024, 0xa4800026]
             + load(16, STATUS) + load(2, 1) + [0xae020000])
    start = DRIVER + 0x100
    # Wait for the host to finish settling the SPU and supply the requested bank.
    setup += [0x8e02000c, 0, 0x1040fffd, 0, jump(start), 0]
    core.put(STATUS, bytes(16))
    core.code(DRIVER, setup)
    core.code(0x800d9f2c, [jump(DRIVER), 0])
    for _ in range(180):
        core.run()
    if core.word(STATUS) != 1:
        raise ValueError('The original PlayStation audio driver did not reach the render point.')

    # Original SsVabOpenHead, SsVabTransBody, SsVabTransCompleted, SsSeqOpen,
    # SsSeqSetVol, SsSeqPlay and SsSetMVol with the game's playback levels.
    player = (load(4, VH) + load(5, 0xffffffff) + call(0x8002f5ac) + [move(17, 2), 0xae020004]
              + load(4, VB) + [move(5, 17)] + call(0x8002fcdc) + load(4, 1) + call(0x8002fe8c)
              + load(4, SEQ) + [move(5, 17)] + call(0x8002626c) + [move(18, 2), 0xae020008]
              + [move(4, 18)] + load(5, 63) + load(6, 63) + call(0x8002a97c)
              + [move(4, 18)] + load(5, 1) + load(6, 1) + call(0x800288fc)
              + load(4, 127) + load(5, 127) + call(0x80028cec) + load(2, 2) + [0xae020000])
    core.code(start, player + [jump(start + len(player) * 4), 0])


def snapshot(core):
    core.lib.retro_serialize_size.restype = C.c_size_t
    size = core.lib.retro_serialize_size()
    state = C.create_string_buffer(size)
    if not core.lib.retro_serialize(state, C.c_size_t(size)):
        raise ValueError('The PlayStation core could not save its audio state.')
    return state


def render(core, state, track, seq, vh, vb, dest):
    if not core.lib.retro_unserialize(state, C.c_size_t(len(state))):
        raise ValueError('The PlayStation core could not restore its audio state.')
    if len(seq) > VH - SEQ or len(vh) > VB - VH or len(vb) > 0x801d8000 - VB:
        raise ValueError(f'{track} exceeds the reserved music buffers.')
    for address, data in ((SEQ, seq), (VH, vh), (VB, vb)):
        core.put(address, data)
    core.code(STATUS + 12, [1])
    core.samples = bytearray()
    core.capture = True
    previous = 0
    loop_start = None
    end_field = None
    # The original sequencer stores both its live cursor and its repeat pointer.
    # For looping cues keep one full repeated pass, including its reverb tail.
    if b'\xff\x2f' not in seq[15:]:
        raise ValueError(f'{track} has no end-of-sequence event.')
    started = False
    for field in range(60 * 600):
        before = len(core.samples) // 4
        core.run()
        pos = core.word(CURSOR) - SEQ
        if core.word(STATUS) == 2 and (core.word(STATUS + 4) > 15 or core.word(STATUS + 8) != 0):
            raise ValueError(f'The disc driver rejected {track}.')
        # SsSeqPlay sets bit 0 of the sequence status. A one-shot resets
        # its cursor to the beginning when it clears the bit at end of track.
        active = bool(core.word(CURSOR + 0x98) & 1)
        if active:
            started = True
            if 0 <= pos <= len(seq):
                if previous > pos + 128:
                    if loop_start is not None:
                        del core.samples[before * 4:]
                        break
                    loop_start = before
                previous = pos
        elif started and end_field is None:
            end_field = field
            loop_start = None
        if end_field is not None and field - end_field >= 120:
            break
    else:
        raise ValueError(f'The disc driver did not finish {track}.')
    core.capture = False
    if core.word(STATUS) != 2 or not any(core.samples):
        raise ValueError(f'No PlayStation music captured for {track}.')
    with (dest / f'{track}.pcm').open('wb') as file:
        file.write(struct.pack('<4sII', b'TDM1', len(core.samples) // 4, 0xffffffff if loop_start is None else loop_start))
        file.write(core.samples)
    print(f'{track}   {len(core.samples) // 4 / 44100:.1f} seconds', flush=True)
    core.samples = None


def prepare(cue, library, bios, destination, names):
    disc = PlayStationTrack(cue)
    iso = ISO9660(disc)

    def asset(path):
        f = iso.find(path)
        return disc.read(f.lba, f.size)

    executable = asset('SLPS_011.72')
    # Check the original path table instead of inferring banks from CD track order.
    from tools.editions import verify_cue
    verify_cue(cue)
    if hashlib.sha1(bios.read_bytes()).hexdigest() != 'b05def971d8ec59f346f2d9ac21fb742e3eb6917':
        raise ValueError('Supply the Japanese SCPH-5500 BIOS.')
    name_by_id = {}
    for i in range(21):
        bank, seq_ptr = struct.unpack_from('<II', executable, 0x800442fc - 0x8000f800 + 8 * i)
        vh_ptr, = struct.unpack_from('<I', executable, 0x800443a4 - 0x8000f800 + 4 * bank)
        def filename(ptr):
            return executable[ptr - 0x8000f800:].split(b'\0', 1)[0].decode().strip('\\').split(';')[0].replace('\\', '/')
        seq_name, vh_name = filename(seq_ptr), filename(vh_ptr)
        name_by_id[Path(seq_name).stem] = (seq_name, vh_name)
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination) as tmp:
        work = Path(tmp)
        shutil.copyfile(bios, work / 'scph5500.bin')
        core = Reader(str(library), str(work), str(cue), ports=1, save_dir=str(work),
                      options={'pcsx_rearmed_bios': 'auto', 'pcsx_rearmed_drc': 'disabled',
                               'pcsx_rearmed_show_bios_bootlogo': 'disabled', 'pcsx_rearmed_region': 'NTSC'})
        try:
            core.ram = core.lib.retro_get_memory_data(MEMORY_SYSTEM_RAM)
            pads = {280: 3, 480: 3, 680: 3, 1160: 3, 1650: 6, 1710: 8}
            for field in range(4500):
                if field in pads: core.pads[0] = {pads[field]}
                elif field - 4 in pads: core.pads[0] = set()
                core.run()
                if field > 2200 and core.word(0x8004e010) == 100:
                    break
            else:
                raise RuntimeError('The original disc did not enter stage one.')
            install_player(core)
            state = snapshot(core)
            for name in names:
                seq_name, vh_name = name_by_id[name]
                render(core, state, name, asset(seq_name), asset(vh_name), asset(vh_name[:-2] + 'VB'), work)
            for name in names:
                (work / f'{name}.pcm').replace(destination / f'{name}.pcm')
        finally:
            core.close()


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('cue', type=Path)
    cli.add_argument('core', type=Path, help='PCSX ReARMed libretro library for the import')
    cli.add_argument('bios', type=Path)
    cli.add_argument('--output', type=Path, default=ROOT / 'private/variants/stv/music')
    cli.add_argument('--tracks', nargs='+', choices=SCENES + STAGES + BOSSES, default=SCENES + STAGES + BOSSES)
    args = cli.parse_args()
    prepare(args.cue.resolve(), args.core.resolve(), args.bios.resolve(), args.output.resolve(), args.tracks)
