"""Compare Enhanced music cues against both original engines and exercise all four media selections."""
import argparse
from itertools import product
from pathlib import Path
import tempfile
import wave

from enhanced_bombs import MENU, agent


def sound_records(game, pointer):
    return game.read(game.read32(pointer), 0x6e * 12)


def verify(saturn, cue, stv, cart, track, work):
    common = ['--headless', '--save', '-', '--clock', '1997-01-28T12:00:00']
    with agent.start(str(saturn), [*common, '--settings', '-', '--cue', str(cue)], str(work / 'saturn')) as game:
        game.step(2000)
        saturn_table = sound_records(game, 0x060d82c8)
    with agent.start(str(stv), [*common, '--settings', '-', '--cartridge', str(cart)], str(work / 'stv')) as game:
        game.step(2000)
        arcade_table = sound_records(game, 0x060d0768)

    music_start = 12 * 0x5a
    assert saturn_table[music_start:] != arcade_table[music_start:]
    audio, pictures = {}, set()
    for music, bullets in product([False, True], repeat=2):
        folder = work / f'enhanced-{int(music)}-{int(bullets)}'
        folder.mkdir()
        config = folder / 'settings.ini'
        config.write_text(f'[game]\nenhanced_saturn_music = {str(music).lower()}\n'
                          f'enhanced_saturn_bullets = {str(bullets).lower()}\n')
        wav = folder / 'sound.wav'
        args = [*common, '--enhanced', '--settings', str(config), '--cartridge', str(cart),
                '--saturn-data', str(track), '--input', MENU, '--wav', str(wav)]
        with agent.start(str(stv), args, str(folder)) as game:
            game.step(3200)
            records = sound_records(game, 0x060d0768)
            assert records[:music_start] == arcade_table[:music_start]
            assert records[music_start:] == (saturn_table if music else arcade_table)[music_start:]
            # Inspect the actual texture source used by the enemy-shot descriptor.
            assert game.read32(0x22d7b0dc) == (0x2325c1b0 if bullets else 0x22d7b158)
            pictures.add(game.frame().rgb)
        with wave.open(str(wav), 'rb') as recording:
            audio[music, bullets] = recording.readframes(recording.getnframes())
    assert len(pictures) == 1
    assert audio[False, False] and audio[True, False] != audio[False, False]
    for music in (False, True):
        assert audio[music, False] == audio[music, True]
    print('All four combinations passed for the resident cue tables, projectile source, picture and audio.')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn', 'cue', 'stv', 'cartridge', 'saturn_data_track'):
        cli.add_argument(name, type=lambda value: Path(value).resolve(strict=True))
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        verify(args.saturn, args.cue, args.stv, args.cartridge, args.saturn_data_track, Path(tmp))
