"""Record and share a two-port tape for each engine, then compare playback frame and RAM."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def verify(engine, media, arcade, work, oubu=False, tables=None, enhanced=False, stv_media=0, track=None, saturn_fixes=False, unified_arcade=None, difficulty=0, final_field=5400, legacy_saturn=None, legacy_version=5):
    tape = work / ('enhanced.tdr' if enhanced else 'arcade.tdr' if arcade else 'saturn.tdr')
    if legacy_saturn:
        assert not arcade
        tape = work / f'saturn-v{legacy_version}.tdr'
    if saturn_fixes:
        tape = work / 'saturn-fixes.tdr'
    if stv_media:
        tape = work / f"arcade-media-{stv_media}.tdr"
    if unified_arcade is not None:
        tape = work / f'unified-{unified_arcade}-media-{stv_media}.tdr'
    if difficulty:
        tape = tape.with_name(tape.stem + f"-level-{difficulty}.tdr")
    command = [engine, '--cartridge' if arcade else '--cue', media, '--headless']
    if unified_arcade is not None:
        command.append('--unified-arcade')
    elif enhanced:
        command.append('--enhanced')
    if stv_media & 16:
        command.extend(['--saturn-data', track])
    if oubu:
        command.append('--oubu')
        if not arcade:
            command.extend(['--cheat', tables])
    save = work / 'personal-save'
    save.write_bytes(b'preserve existing save')
    command.extend(['--save', save])
    score = '060BDA30' if arcade else '060C55B4'
    difficulty_word = '0608DBB8' if arcade else '060901A0'
    pads = ('1950:X,1960:,2050:START,2060:,2300:A,2310:,2700:A,2800:,3000:RIGHT+A,3060:A'
            if arcade else '1450:START,1460:,1670:START,1680:,1850:A,1860:,2050:A,2060:,2290:A,2300:,3000:RIGHT+A,3060:A')
    expected_level = difficulty or (4 if arcade else 5)
    encoded_difficulty = expected_level if not arcade or expected_level != 4 else 0
    # Exercise the revised clock on stock Saturn, and the opt-out on the fixed-rules tape.
    no_slowdown = arcade or saturn_fixes
    results = []
    actions = ['record', 'play']
    if arcade and not enhanced and not oubu and unified_arcade is None:
        actions.append('enhanced-play')
    if enhanced:
        actions.append('unified-play')
    for action in actions:
        folder = work / (tape.stem + '-' + action)
        folder.mkdir()
        settings = folder / 'settings.ini'
        settings.write_text(f'[game]\nlanguage = english\nno_slowdown = {str(no_slowdown).lower()}\nenhanced_no_slowdown = true\n'
                            'enhanced_bonus_step = false\nenhanced_bonus_cap = true\nenhanced_bomb_stock = true\n'
                            'enhanced_saturn_music = true\nenhanced_saturn_bullets = false\n[display]\nearly_sprites = false\n')
        if action != 'record':
            settings.write_text('[game]\nlanguage = japanese\n[display]\nearly_sprites = true\n')
        if enhanced and action == 'record':
            settings.write_text(settings.read_text().replace('[display]', 'scoring_fixes = true\n[display]'))
        if unified_arcade is not None:
            if action == 'record':
                settings.write_text('[game]\nlanguage = english\nno_slowdown = true\n'
                                    f'scoring_fixes = {str(bool(unified_arcade)).lower()}\n'
                                    + ('' if unified_arcade == 7 else
                                       'enhanced_bonus_step = false\nenhanced_bonus_cap = false\n')
                                    + '[display]\nearly_sprites = false\n')
            else:
                setting = not unified_arcade
                settings.write_text('[game]\n'
                                    f'scoring_fixes = {str(setting).lower()}\n[display]\nearly_sprites = true\n')
        if not arcade:
            # Prove playback takes its scoring rules from the tape in both directions.
            setting = saturn_fixes == (action == 'record')
            settings.write_text(settings.read_text().replace('[display]',
                                f'scoring_fixes = {str(setting).lower()}\n[display]'))
        if difficulty or action != 'record':
            # Playback must ignore the viewer's different preferred level.
            option = 'arcade_difficulty' if arcade else 'saturn_difficulty'
            value = difficulty if action == 'record' else (8 if difficulty != 8 else 1)
            settings.write_text(settings.read_text().replace('[game]\n', f'[game]\n{option} = {value}\n'))
        args = [*command, '--settings', settings, '--out', folder, '--shot', str(final_field),
                '--peek', f'{score}:4,{difficulty_word}',
                '--record-replay' if action == 'record' else '--play-replay', tape]
        if legacy_saturn and action == 'record':
            args[0] = legacy_saturn
        if action == 'enhanced-play':
            args.append('--enhanced')
        if action == 'unified-play':
            args.remove('--enhanced')
            args.append('--unified-arcade')
        if action == 'record':
            if arcade and not enhanced and not stv_media:
                # Keep these explicit legacy-format/stock fixtures off. The
                # missing preference now selects Saturn mix in fresh installs.
                text = settings.read_text()
                settings.write_text(text.replace('[display]', 'arcade_saturn_music = false\n[display]'))
            if stv_media:
                text = settings.read_text()
                settings.write_text(text.replace('[display]', f'arcade_saturn_music = {str(bool(stv_media & 8)).lower()}\n'
                               f'arcade_saturn_bullets = {str(bool(stv_media & 16)).lower()}\n[display]'))
            args.extend(['--vblanks', str(final_field), '--input', pads + ',2750:2.A,3950:2.'])
        result = subprocess.run(args, cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', timeout=150)
        log = result.stdout
        assert result.returncode == 0, log[-2000:]
        # The cabinet stores a whole word. Saturn's Options byte is at 060901A3.
        setting = re.search(rf'^  {difficulty_word}: ([0-9A-F]{{8}})$', log, re.MULTILINE)
        assert setting, log[-2000:]
        raw = int(setting[1], 16)
        level = (raw if arcade else raw & 0xff) + 1
        assert level == expected_level, f'{tape.stem} {action}: expected difficulty {expected_level}, got {level}'
        peek = re.search(rf'^  {score}: ([0-9A-F ]+)$', log, re.MULTILINE)
        assert peek, log[-2000:]
        results.append((peek[1], (folder / f"shot-{final_field}.png").read_bytes()))
    assert all(result == results[0] for result in results[1:]), f'{engine.name}: different score state or frame on playback'
    assert int(results[0][0].split()[0], 16) > 0, 'Run did not earn a gameplay score'
    data = tape.read_bytes()
    assert int.from_bytes(data[6:10], 'little') == final_field and data[5] & 4
    assert bool(data[5] & 32) == no_slowdown, "Recording lost its combat timing setting"
    assert bool(data[5] & 2) == oubu
    assert data[5] & 128, "Scripted recordings must stay local"
    stored_enhanced = enhanced or bool(unified_arcade)
    arcade_version = 5 if encoded_difficulty else 2 if stored_enhanced else 3 if stv_media else 1
    assert data[4] == (arcade_version if arcade else legacy_version if legacy_saturn else 7)
    if encoded_difficulty:
        assert data[11] == encoded_difficulty
    assert bool(data[5] & 64) == stored_enhanced
    if unified_arcade:
        assert data[10] == (7 | stv_media)
    elif stv_media:
        assert data[10] == stv_media
    if saturn_fixes:
        assert data[10] == 7 and not data[5] & (1 | 64)
        bad_rules = ((data[5], 3), (data[5], 15), (data[5] | 1, 7), (data[5] | 64, 7))
        for flags, rules in bad_rules:
            malformed = bytearray(data[:-4])
            malformed[5], malformed[10] = flags, rules
            checksum = 2166136261
            for byte in malformed:
                checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
            invalid = work / 'invalid-saturn.tdr'
            invalid.write_bytes(malformed + checksum.to_bytes(4, 'little'))
            rejected = subprocess.run([*command, '--play-replay', invalid], cwd=work, capture_output=True)
            assert rejected.returncode == 2 and b'Invalid replay options' in rejected.stderr
    if enhanced:
        assert data[10] == 15, 'The authoritative aggregate records all bomb fixes and the original media choice'
    assert any(data[i + 6:i + 8] != b'\0\0' for i in range(12 if encoded_difficulty else 11 if stored_enhanced or stv_media or saturn_fixes else 10, len(data) - 4, 9)), 'P2 was not recorded'
    assert save.read_bytes() == b'preserve existing save'
    assert not list(work.glob('personal-save.*'))
    damaged = work / 'damaged.tdr'
    damaged.write_bytes(data[:-1])
    refused = subprocess.run([*command, '--play-replay', damaged], cwd=work, capture_output=True)
    assert refused.returncode == 2 and b'replay' in refused.stderr.lower()
    print(f'{engine.name} (ST-V media flags {stv_media}): both ports, exact frame and score RAM, isolated save, damaged file rejected.')
    return results[0][0]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn', 'cue', 'stv', 'cartridge'):
        parser.add_argument(name, type=lambda s: Path(s).resolve(strict=True))
    parser.add_argument('--saturn-data-track', type=lambda s: Path(s).resolve(strict=True),
                        help='Also test the three optional ST-V media combinations')
    parser.add_argument('--legacy-saturn', type=lambda s: Path(s).resolve(strict=True),
                        help='Record with a v5 Saturn engine and play on the current engine with slowdown on')
    parser.add_argument('--saturn-v6', type=lambda s: Path(s).resolve(strict=True),
                        help='Record with a v6 Saturn engine and verify playback on the current engine')
    parser.add_argument('--saturn-only', action='store_true',
                        help='Test stock and bomb-fixed Saturn without running ST-V scenarios')
    parser.add_argument('--unified-arcade', action='store_true',
                        help='Also verify Original/Fixed and that an explicit aggregate overrides old partial settings')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        verify(args.saturn, args.cue, False, root)
        verify(args.saturn, args.cue, False, root, saturn_fixes=True)
        if args.legacy_saturn:
            verify(args.saturn, args.cue, False, root, legacy_saturn=args.legacy_saturn)
        if args.saturn_v6:
            verify(args.saturn, args.cue, False, root, legacy_saturn=args.saturn_v6, legacy_version=6)
        if args.saturn_only:
            raise SystemExit(0)
        stv_score = verify(args.stv, args.cartridge, True, root)
        if args.saturn_data_track:
            for rules in (8, 16, 24):
                assert verify(args.stv, args.cartridge, True, root, stv_media=rules,
                              track=args.saturn_data_track) == stv_score
        verify(args.stv, args.cartridge, True, root, enhanced=True)
        if args.unified_arcade:
            for mask in (0, 4, 7):
                verify(args.stv, args.cartridge, True, root, unified_arcade=mask)
            if args.saturn_data_track:
                verify(args.stv, args.cartridge, True, root, unified_arcade=0, stv_media=24,
                       track=args.saturn_data_track)
                verify(args.stv, args.cartridge, True, root, unified_arcade=7, stv_media=24,
                       track=args.saturn_data_track)
        wrong = subprocess.run([args.saturn, '--cue', args.cue, '--headless', '--play-replay', root / 'arcade.tdr'],
                               cwd=root, capture_output=True)
        assert wrong.returncode == 2 and b'matching edition' in wrong.stderr
        wrong = subprocess.run([args.stv, '--cartridge', args.cartridge, '--headless', '--play-replay', root / 'enhanced.tdr'],
                               cwd=root, capture_output=True)
        assert wrong.returncode == 2 and b'matching edition' in wrong.stderr
