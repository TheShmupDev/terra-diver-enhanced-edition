"""Match recorded pad activity to the verifier's independently observed game scenes."""
from itertools import chain

from replay_format import CONFIRM, START, changes, controls_mask


def scene_rows(path):
    with path.open() as rows:
        for row in rows:
            field, scene, slots = row.split()
            yield int(field), int(scene, 16), int(slots[:2], 16), int(slots[2:], 16)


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
    for following in chain(scene_rows(scene_trace), [(fields + 1, 0, 0, 0)]):
        first, scene, slot1, slot2 = current
        end = following[0]
        if not first <= end <= fields + 1:
            raise ValueError("Invalid scene trace")
        mode = scene >> 8
        if mode == 2 and scene == 0x0200:
            started = selected = False
        if mode == (10 if arcade else 11):
            selected = started
        if mode in (14, 15, 7 if arcade else 9):  # Attract loop or rankings.
            started = selected = False
        combat = selected and (scene == 0x0602 or (not arcade and scene == 0x0702))
        first_p1 = None
        at = first
        while at < end:
            while change is not None and change[0] <= at:
                _, p1, p2, connected = change
                pads = p1, p2 if connected else 0
                change = next(inputs, None)
            if mode == 2 and (pads[0] | pads[1]) & start_mask:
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
