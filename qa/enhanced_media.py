"""Compare Enhanced music cues against both original engines and exercise all four media selections."""
import argparse
from itertools import product
from pathlib import Path
from shutil import copyfile
import tempfile
import wave

from enhanced_bombs import MENU, agent


def sound_records(game, pointer):
    return game.read(game.read32(pointer), 0x6e * 12)


def verify(saturn, cue, stv, cart, track, work, arcade_options=False):
    common = ['--headless', '--save', '-', '--clock', '1997-01-28T12:00:00']
    with agent.start(str(saturn), [*common, '--settings', '-', '--cue', str(cue)], str(work / 'saturn')) as game:
        game.step(2000)
        saturn_table = sound_records(game, 0x060d82c8)
    with agent.start(str(stv), [*common, '--settings', '-', '--cartridge', str(cart)], str(work / 'stv')) as game:
        game.step(2000)
        default_table = sound_records(game, 0x060d0768)
    original = work / 'arcade-original.ini'
    original.write_text('[game]\narcade_saturn_music = false\n')
    with agent.start(str(stv), [*common, '--settings', str(original), '--cartridge', str(cart)], str(work / 'original')) as game:
        game.step(2000)
        arcade_table = sound_records(game, 0x060d0768)
    assert default_table == arcade_table[:12 * 0x5a] + saturn_table[12 * 0x5a:]

    music_start = 12 * 0x5a
    assert saturn_table[music_start:] != arcade_table[music_start:]
    audio, pictures = {}, set()
    option_prefix = "arcade" if arcade_options else "enhanced"
    # Exercise the source importer's CUE lookup with a literal backslash and a space.
    imported = work / 'variants' / 'stv'
    imported.mkdir(parents=True)
    copyfile(cart, imported / 'cartridge.bin')
    copyfile(cart.parent / 'firmware.bin', imported / 'firmware.bin')
    track_name = r'Tracks\Saturn Stage One.bin'
    # Use a different root for cases that must not resolve any Saturn assets.
    arcade_only = work / 'arcade-only' / 'stv'
    arcade_only.mkdir(parents=True)
    copyfile(cart, arcade_only / 'cartridge.bin')
    copyfile(cart.parent / 'firmware.bin', arcade_only / 'firmware.bin')
    track_copy = work / track_name
    track_copy.parent.mkdir(exist_ok=True)
    copyfile(track, track_copy)
    sheet = work / 'imported.cue'
    sheet.write_text(f'FILE "{track_name}" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n')
    (work / 'disc-location.txt').write_text(str(sheet))
    for music, bullets in [(None, False), *product([False, True], repeat=2)]:
        folder = work / f'enhanced-{music}-{bullets}'
        folder.mkdir()
        config = folder / 'settings.ini'
        music_setting = '' if music is None else f'{option_prefix}_saturn_music = {str(music).lower()}\n'
        config.write_text(f'[game]\n{music_setting}'
                          f'{option_prefix}_saturn_bullets = {str(bullets).lower()}\n')
        wav = folder / 'sound.wav'
        media = ['--cartridge', str(arcade_only / 'cartridge.bin')] if not bullets else [
            '--cartridge', str(cart), '--saturn-data', str(track)]
        if bullets and not music:
            media = ['--cartridge', str(imported / 'cartridge.bin')]
        args = [*common, *([] if arcade_options else ['--enhanced']), '--settings', str(config), *media, '--input', MENU, '--wav', str(wav)]
        with agent.start(str(stv), args, str(folder)) as game:
            game.step(3200)
            records = sound_records(game, 0x060d0768)
            assert records[:music_start] == arcade_table[:music_start]
            assert records[music_start:] == (saturn_table if (music if music is not None else True) else arcade_table)[music_start:]
            # Inspect the actual texture source used by the enemy-shot descriptor.
            assert game.read32(0x22d7b0dc) == (0x2325c1b0 if bullets else 0x22d7b158)
            pictures.add(game.frame().rgb)
        with wave.open(str(wav), 'rb') as recording:
            audio[music, bullets] = recording.readframes(recording.getnframes())
    assert audio[None, False] == audio[True, False]
    assert len(pictures) == 1
    assert audio[False, False] and audio[True, False] != audio[False, False]
    for music in (False, True):
        assert audio[music, False] == audio[music, True]
    print('All four combinations passed for the resident cue tables, projectile source, picture and audio.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn', 'cue', 'stv', 'cartridge', 'saturn_data_track'):
        cli.add_argument(name, type=lambda value: Path(value).resolve(strict=True))
    cli.add_argument('--arcade-options', action='store_true', help='Test ST-V Arcade defaults and switches')
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        verify(args.saturn, args.cue, args.stv, args.cartridge, args.saturn_data_track, Path(tmp), args.arcade_options)
