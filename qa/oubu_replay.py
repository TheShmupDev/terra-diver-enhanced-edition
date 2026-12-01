"""Check the installed Sega Ōbu against the recorded SLPS-01172 ship traces, without a PS1 disc."""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path
import tempfile

from playstation.ship_motion import LAUNCH, attack, displacements, sega
from saturnrecomp import agent
from saturnrecomp.disc import Disc
from tools.oubu import saturn_tables

# SHA-256 of compact JSON arrays of gameplay measurements. Positions and
# velocities are signed 16.16 values. The missile includes the returned range.
SHOT = (22, '1dfffbc0cc10846788debcc64f473504629204bbb860b265fa42b57f7d9e9c2f')
REFERENCE = {
    'movement': (41, '074efafd6d14d24dc3665b31f910f32baea62a6526f648c75a81598a2f654dfd'),
    **{level: SHOT for level in range(5)},
    5: (20, '32fd6d2c1e5f298c8cd76e16c2034126df503b7e2cb80d147903e84d2338c4e5'),
    'bomb': (114, '326ba1621805349f11e5ec2b306c33a514c6b9597b88dd369f50024f77cd5750'),
    'homing': (154, 'ec850b2b1affaa1bce03732d431f6f7d4c97df8262a5c618207bba46307ebcf1'),
    # OUKA state, lock flag and six motion words from the isolated SLPS-01172
    # callback at 800E6F78, including its target validator at 800E2874.
    'beam': (32, 'e5b7360b07900ca5da4cab0dbfa9204d086c8abeff1419e0b44b035f87d91a2f'),
}


def art(cue, arcade):
    ship = (arcade / 'oubu.bin').read_bytes()
    webs = (arcade / 'oubu-web.bin').read_bytes()
    if hashlib.sha1(ship).hexdigest() != '1746183261890fc59d944a4f678c3683f277a971':
        raise ValueError('Arcade ship art or palette differs from the recorded PS1 conversion.')
    if hashlib.sha1(webs).hexdigest() != '5b5b85f673607273b7b40a8d306bbb5a4f97503e':
        raise ValueError('Arcade web tables differ from the recorded PS1 conversion.')
    disc = Disc(str(cue))

    def asset(name):
        entry = disc.iso.find(name)
        return disc.read(entry.lba, entry.size)

    for player in (1, 2):
        if asset(f'PLAYER/JIK2_{player}P.BIN')[640:640 + 128000] != ship[:-30]:
            raise ValueError(f'Saturn player {player} ship graphics differ.')
    colours = asset('MAP.BIN')
    if any(colours[start:start + 30] != ship[-30:] for start in (0x1b26, 0x1b66)):
        raise ValueError('Saturn ship palette differs.')
    if (cue.parent / 'oubu-web.bin').read_bytes() != webs:
        raise ValueError('Saturn web tables differ.')


def digest(values):
    return hashlib.sha256(json.dumps(values, separators=(',', ':')).encode('ascii')).hexdigest()


def locks(probe, table):
    lines = subprocess.check_output([probe, table], text=True).splitlines()
    rows = [[int(word, 10 if i < 5 else 16) for i, word in enumerate(line.split()[1:])]
            for line in lines if line.startswith('web ')]
    if len(rows) != 72 or digest(rows) != 'eec0100b14bbe6aca69e3d00a043c614ac3a798ed82604849d1c7358341a2ce5':
        raise ValueError(f'{probe} differs from the PS1 web releases.')
    print(f'{probe} matched all 72 web releases.')


def check(binary, data, arcade, directory):
    for mode, expected in REFERENCE.items():
        samples = sega(binary, data, arcade, directory, mode if isinstance(mode, int) else None,
                       bomb=mode == 'bomb', tracking=mode if mode in ('homing', 'beam') else None)
        if mode == 'movement':
            values = displacements(samples)
        elif mode == 'homing':
            values = [samples[t] for t in range(LAUNCH + 1, LAUNCH + 155)]
            if samples[LAUNCH + 155][0] != 3:
                raise ValueError('HO-SEN kept tracking after the target crossed Y = 384.')
        elif mode == 'beam':
            values = [samples[t] for t in range(LAUNCH + 1, LAUNCH + 33)]
        else:
            values = attack(samples, mode == 'bomb')
        observed = (len(values), digest(values))
        label = f'primary shot at power {mode}' if isinstance(mode, int) else mode
        if observed != expected:
            raise ValueError(f'{binary.name} differs from the PS1 ship on {label}: {observed}.')
        print(f'{binary.name} matched {label} on {len(values)} updates.', flush=True)


def full_credit(binary, data, arcade, directory):
    """Follow Ōbu through its host campaign and sample the score at each transition."""
    from campaign import LAST_FRAME, campaign_input
    from stv_accuracy import CLOCK, campaign_buttons, stage_signatures

    if arcade:
        stages = stage_signatures(data)
        tape = campaign_buttons(2)
        args = ['--oubu', '--cartridge', str(data), '--cheat', 'STV:060BDA28=03']
        pilot, capacity, score = 0x060bd9f6, 0x060c1076, 0x060bda30
    else:
        stages = {}
        disc = Disc(str(data))
        for number, name in enumerate(('STG_B', 'STG_O', 'STG_C', 'STG_A', 'STG_S', 'STG_L', 'STG_E'), 1):
            entry = disc.iso.find(f'{name}/{name}.BIN')
            stages[disc.read(entry.lba, 16)] = number
        tape = campaign_input(alternate_weapons=True).split(',') + ['1970:RIGHT', '1980:']
        tape.sort(key=lambda event: int(event.partition(':')[0]))
        args = ['--cue', str(data), '--fast-drive', '--cheat', saturn_tables(data) + ',SOQ:060C55AC=03']
        pilot, capacity, score = 0x060c5576, 0x060c8bfa, 0x060c55b4
    directory.mkdir(parents=True, exist_ok=True)
    inputs = directory / 'credit.input'
    inputs.write_text(','.join(tape))
    args += ['--headless', '--settings', '-', '--save', '-', '--clock', CLOCK, '--input', '@' + str(inputs)]
    confirmed = set()
    scores = []
    current = 0
    with agent.start(str(binary), args, str(directory)) as game:
        game.step(2980)
        for _ in range(2981, LAST_FRAME, 8):
            stage = stages.get(game.read(0x060e0000, 16))
            if stage == current + 1:
                if current:
                    scores.append(game.read32(score))
                current = stage
                if current == 7:
                    if arcade:
                        raise ValueError('Arcade started its post-credit demo before the ending was observed.')
                    break
            if current == stage and game.read(pilot, 1) == b'\x02' and game.read(capacity, 2) == b'\x00\x09':
                confirmed.add(stage)
            if arcade and current == 6 and game.read(0x0608da80, 1) == b'\x05':
                scores.append(game.read32(score))
                break
            game.step(8)
    if confirmed != set(range(1, 7)) or len(scores) != 6 or not scores[0] or scores != sorted(scores):
        raise ValueError(f'{binary.name} Ōbu credit ended with confirmed stages {sorted(confirmed)} and scores {scores}.')
    print(f'{binary.name} reached the Ōbu ending. Cumulative scores: {scores}.', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('saturn_binary', 'saturn_ship_cue', 'stv_binary', 'cartridge'):
        parser.add_argument(name, type=lambda value: Path(value).resolve())
    parser.add_argument('--lock-probes', type=Path, nargs=2, metavar=('SATURN', 'ARCADE'),
                        help='also test both players and all nine locks with the terra_check_oubu executables')
    parser.add_argument('--full-game', action='store_true',
                        help='also play all six stages with Ōbu in each Sega game, holding three spare lives')
    args = parser.parse_args()
    art(args.saturn_ship_cue, args.cartridge.parent)
    print('All 80 ship frames, both Saturn player palettes and both web tables match the imported ship.')
    for probe in args.lock_probes or ():
        locks(probe.resolve(), args.cartridge.parent / 'oubu-web.bin')
    with tempfile.TemporaryDirectory() as tmp:
        for binary, data, arcade in ((args.saturn_binary, args.saturn_ship_cue, False),
                                     (args.stv_binary, args.cartridge, True)):
            directory = Path(tmp) / ('arcade' if arcade else 'saturn')
            check(binary, data, arcade, directory)
            if args.full_game:
                full_credit(binary, data, arcade, directory)
