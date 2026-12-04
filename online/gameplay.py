"""Match recorded pad activity to the verifier's independently observed game scenes."""
from itertools import chain

from replay_format import CONFIRM, START, changes, controls_mask


def scene_rows(path):
    with path.open() as rows:
        for row in rows:
            field, scene, slots = row.split()
            yield int(field), int(scene, 16), int(slots[:2], 16), int(slots[2:], 16)


def start_screen(mode, arcade):
    # The cabinet accepts Start directly from its attract and ranking screens.
    return mode == 2 or (arcade and mode in (7, 12, 14, 15))


def played_combat(data, scene_trace, fields, arcade):
    """Return whether anyone played, and P1's eligible [start, end) score intervals."""
    inputs = iter(changes(data))
    change = next(inputs, None)
    pads = (0, 0)
    started = selected = played = False
    eligible = []
    play_mask = controls_mask(arcade)
    start_mask = START if arcade else START | CONFIRM
    # The first keep range changes at each guest scene transition.
    current = (0, 0, 0, 0)
    previous_mode = None
    for following in chain(scene_rows(scene_trace), [(fields + 1, 0, 0, 0)]):
        first, scene, slot1, slot2 = current
        end = following[0]
        if not first <= end <= fields + 1:
            raise ValueError("Invalid scene trace")
        mode = scene >> 8
        if start_screen(mode, arcade) and mode != previous_mode:
            started = selected = False
        if mode == (10 if arcade else 11):
            selected = started
        if start_screen(mode, arcade):
            selected = False
        elif not arcade and mode in (9, 12, 14, 15):
            selected = started = False
        previous_mode = mode
        combat = selected and (scene == 0x0602 or (not arcade and scene == 0x0702))
        first_p1 = None
        at = first
        while at < end:
            while change is not None and change[0] <= at:
                _, p1, p2, connected = change
                pads = p1, p2 if connected else 0
                change = next(inputs, None)
            if start_screen(mode, arcade) and (pads[0] | pads[1]) & start_mask:
                started = True
            if combat:
                if 1 <= slot1 <= 4 and pads[0] & play_mask:
                    played = True
                    if first_p1 is None:
                        first_p1 = at
                if 1 <= slot2 <= 4 and pads[1] & play_mask:
                    played = True
            at = min(end, change[0]) if change is not None else end
        if scene == 0x0602 and first_p1 is not None:
            eligible.append((first_p1, end))
        current = following
    return played, eligible


def single_credit_score(data, rows, fields, arcade):
    """Measure P1's first credit in the most recent game started from the title."""
    inputs = iter(changes(data))
    change = next(inputs, None)
    pad = 0
    started = selected = active = controlled = False
    best, ship, difficulty, stage_reached = 0, None, None, None
    previous_scene = previous_field = 0
    for line in rows:
        field, _, scene, stage, score, tick, slots, locks, state, players, lives, base = line.split()
        field = int(field)
        # The arcade counter can repeat once during the initial hardware reset.
        if field != previous_field + 1 and not (arcade and previous_field == 1 and field == 3):
            raise ValueError("Incomplete single-credit playback trace")
        previous_field = field
        scene, stage, points, tick, slots, locks, state, players, lives = (
            int(x, 16) for x in (scene, stage, score, tick, slots, locks, state, players, lives))
        while change is not None and change[0] <= field:
            pad = change[1]
            change = next(inputs, None)
        mode = scene >> 8
        if start_screen(mode, arcade) and previous_scene >> 8 != mode:
            started = False
        previous_scene = scene
        if start_screen(mode, arcade):
            active = selected = False
            started |= bool(pad & (START if arcade else START | CONFIRM))
        elif mode == (10 if arcade else 11):
            active = False
            selected = started
        elif mode in (5, 7 if arcade else 9, 12, 14, 15) or (not arcade and mode == 7):
            active = selected = started = False
        elif scene == 0x0602:
            p1 = slots >> 8
            if selected and stage == 0 and 1 <= p1 <= 4:
                active, controlled = True, False
                selected = started = False
                best, ship, difficulty, stage_reached = 0, None, None, None
            # Both originals set bit 3 when the ship dies. With no
            # spare and P1 inactive this is the final death, including
            # the countdown before a continue can respawn the ship.
            # ST-V keeps the demo's P2 ship in the selection word during
            # the next solo game. The live P2 flag identifies an actual join.
            if (not arcade and slots & 255) or players & 255 or (state & 8 and not lives and not (players >> 8)):
                active = False
            if active and 1 <= p1 <= 4 and tick:
                controlled |= bool(pad & controls_mask(arcade))
                # Record progress even when no more points are earned, but not
                # on continue, co-op, or the post-clear stage index.
                if controlled and 0 <= stage < 6:
                    stage_reached = max(stage_reached or 0, stage + 1)
                if controlled and points > best:
                    best = points
                    level = int(base, 16)
                    difficulty = level + 1 if level < 8 else None
                    ship = 4 if p1 == 2 and (data[5] & 2 or (data[5] & 16 and locks == 9)) else p1
    if previous_field != fields:
        raise ValueError("Incomplete single-credit playback trace")
    return best, ship, difficulty, stage_reached
