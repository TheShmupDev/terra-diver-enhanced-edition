"""Controller inputs for the Japanese disc and the native OpenBIOS boot."""


def menu(stage, *, native=False):
    presses = {280: 'START', 480: 'START', 680: 'START'}
    title = 1600 if native else 1160
    if native:
        # Dismiss the later logo on the native OpenBIOS boot before entering the title.
        presses[1160] = 'START'
    if stage == 1:
        presses.update({title: 'START', title + 490: 'LEFT', title + 550: 'CIRCLE'})
    else:
        presses[title] = 'SELECT'
        sequence = ['DOWN'] * 2 + ['LEFT'] * 3 + ['RIGHT'] * 8 + ['LEFT'] * 5 + ['RIGHT'] * 7 + ['LEFT'] * 4
        presses.update((title + 60 + i * 16, key) for i, key in enumerate(sequence))
        # The original stage-select code leaves the cursor on stage seven.
        steps = 7 - stage
        presses.update((title + 540 + i * 16, 'LEFT') for i in range(steps))
        offset = steps * 16
        presses.update({title + 584 + offset: 'CIRCLE', title + 1040 + offset: 'LEFT',
                        title + 1100 + offset: 'CIRCLE'})
    return {**presses, **{frame + 4: 'NONE' for frame in presses}}
