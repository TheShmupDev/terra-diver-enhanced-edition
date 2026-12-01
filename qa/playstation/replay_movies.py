"""Measure the logo and opening soundtrack on a cold, unskipped SLPS-01172 boot."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import tomllib
import wave

import numpy as np
from rank import ROOT, qa_executable
from replay_rank import PlayStation
from saturnrecomp.reference import Core
from tools.editions import verify_cue


class Recording(PlayStation):
    _sample = Core._sample
    _batch = Core._batch


def wav(path):
    with wave.open(str(path)) as stream:
        if stream.getsampwidth() != 2 or stream.getnchannels() != 2:
            raise ValueError(f'Expected 16-bit stereo PCM from {path}.')
        return stream.readframes(stream.getnframes()), stream.getframerate()


def analysis_channel(stereo, rate):
    # The disc uses 18.9/37.8 kHz XA and both game runs output 44.1 kHz.
    # A common analysis rate preserves time without trusting host VBlank numbers.
    if rate % 6300:
        raise ValueError(f'Unexpected soundtrack sample rate {rate}.')
    stride = rate // 6300
    left = np.frombuffer(stereo, dtype='<i2')[::2]
    return left[:len(left) // stride * stride].reshape(-1, stride).mean(axis=1)


def locate(recording, cue):
    # Two independent, audible one-second excerpts from the same movie. Both
    # must identify the same start time or the movie skipped or changed speed.
    offsets = []
    size = 6300
    energy = np.r_[0., np.cumsum(recording ** 2)]
    scale = np.maximum(1., energy[size:] - energy[:-size])
    nfft = 1 << (len(recording) + size - 2).bit_length()
    signal = np.fft.rfft(recording, nfft)
    for seconds in (1, 4):
        sample = cue[seconds * 6300:seconds * 6300 + size]
        if len(sample) != size or not np.any(sample):
            raise ValueError('Missing authored XA audio landmark.')
        corr = np.fft.irfft(signal * np.fft.rfft(sample[::-1], nfft), nfft)
        quality = corr[size - 1:len(recording)] / np.sqrt(scale * (sample @ sample))
        peak = int(quality.argmax())
        if quality[peak] < .85:
            raise ValueError(f'Missing soundtrack landmark at {seconds}s ({quality[peak]:.3f}).')
        offsets.append(peak / 6300 - seconds)
    if abs(offsets[0] - offsets[1]) > 1 / 15:
        raise ValueError(f'Movie soundtrack drifted by {offsets[1] - offsets[0]:.3f}s.')
    return sum(offsets) / len(offsets)


def run(args):
    config = args.project.resolve() / 'game.toml'
    disc = config.parent / tomllib.loads(config.read_text())['game']['disc']
    verify_cue(disc)
    assets = {}
    for line in (args.library / 'index.tsv').read_text(encoding='utf-8').splitlines():
        shelf, _, stem, *_ = line.split('\t')
        path = args.library / stem
        if shelf == 'PlayStation movies' and path.name in ('DELOGO', 'OP_240'):
            assets[path.name] = analysis_channel(*wav(path.with_suffix('.wav')))
    if assets.keys() != {'DELOGO', 'OP_240'}:
        raise ValueError('Import the disc movies with port.py prepare-media.')
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        bios = args.bios.read_bytes()
        if hashlib.sha1(bios).hexdigest() != 'b05def971d8ec59f346f2d9ac21fb742e3eb6917':
            raise ValueError('Expected the Japanese SCPH-5500 BIOS.')
        (work / 'scph5500.bin').write_bytes(bios)
        with (work / 'game.log').open('w') as log:
            proc = subprocess.run([qa_executable(args.binary, work), '--no-launcher', '--hidden-window',
                                   '--game', config, '--disc', disc, '--memcard-dir', work / 'cards',
                                   '--capture-wav', work / 'native.wav', '--exit-at-frame', '2800'],
                                  cwd=work, env={**os.environ, 'SDL_AUDIODRIVER': 'dummy'},
                                  stdout=log, stderr=subprocess.STDOUT)
        if proc.returncode:
            raise RuntimeError((work / 'game.log').read_text(errors='replace')[-2000:])
        native = analysis_channel(*wav(work / 'native.wav'))
        options = {'pcsx_rearmed_bios': 'auto', 'pcsx_rearmed_show_bios_bootlogo': 'disabled',
                   'pcsx_rearmed_drc': 'disabled', 'pcsx_rearmed_region': 'NTSC',
                   'beetle_psx_skip_bios': 'enabled', 'beetle_psx_cd_access_method': 'precache'}
        ref = Recording(str(args.core.resolve()), str(work), str(disc), save_dir=str(work), options=options)
        try:
            for _ in range(2800):
                ref.run()
            retail = analysis_channel(ref.audio, int(ref.av.timing.sample_rate))
        finally:
            ref.close()
    gaps = []
    for who, audio in [('native', native), ('original disc', retail)]:
        logo, opening = (locate(audio, assets[key]) for key in ('DELOGO', 'OP_240'))
        gaps.append(opening - logo)
        print(f'{who}: logo at {logo:.3f}s, opening at {opening:.3f}s, interval {gaps[-1]:.3f}s.')
    if abs(gaps[0] - gaps[1]) > args.tolerance:
        raise ValueError(f'The opening transition differs by {gaps[0] - gaps[1]:+.3f}s.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary', type=Path)
    cli.add_argument('core', type=Path, help='PCSX ReARMed or Beetle PSX libretro core')
    cli.add_argument('bios', type=Path)
    cli.add_argument('--library', type=Path, default=ROOT / 'private/variants/collection')
    cli.add_argument('--project', type=Path, default=ROOT / 'private/psx-special/TerraDiverSpecial')
    cli.add_argument('--tolerance', type=float, default=.65, help='maximum transition difference in seconds')
    run(cli.parse_args())
