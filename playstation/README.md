# Ōbu in the Sega editions

Tick **Include Obu ship (PS1, 232 MiB)** during setup, or add it later under **Options → Manage downloads**. One download unlocks the ship for both games. To use your own Japanese PS1 disc (SLPS-01172), open **Advanced → Use local files → Obu (PS1)** and choose an ISO, CUE or data BIN.

Launch Saturn or ST-V Arcade, open the Escape menu and enable **Fourth ship (Obu)**. Cycle past the third pilot to select S.O.Q-026 Ōbu. Each edition saves its own choice, initially off. Turn the option off to return to three ships.

## Ship accuracy

Both Sega versions use the 80 original Ōbu animation frames and palette. Both players can acquire nine targets. A three-part movement replay matched all 41 moving updates, including Ōbu’s horizontal speed of 4.5 pixels per update. Primary shots matched the original projectile count, three-dimensional positions and damage at all six power settings, from launch until the last projectile disappeared.

HO-SEN now uses the PS1 game’s fixed-point steering and drops a lock when the target reaches Y = 384. For a moving target that changes direction, both Sega games matched the original distance, position and velocity on all 154 updates tested. An untargeted bomb with the original random seed matched for all 114 updates, down to the position, velocity, phase and damage of each fragment. Separate release tests cover both players, both webs, all nine locks and switching webs during release.

The tested ship uses each Sega game's enemies, collision system and stage bonuses. The original three ships’ six-stage score replays are documented in the [Sega fidelity report](../qa/FIDELITY.md). Full OUKA beam trajectories and enemy hit timing across an entire Ōbu credit remain unverified. The Saturn ship conversion uses gameplay-table overrides, which disable achievements in that edition.

Ōbu reached both Sega endings on macOS and Linux. On the fixed controller replay with three spare lives held, both hosts produced these cumulative scores.

| Ōbu campaign | Stage 1 | Stage 2 | Stage 3 | Stage 4 | Stage 5 | Final score |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Saturn | 378,360 | 858,240 | 1,480,580 | 1,840,910 | 2,135,280 | 3,831,160 |
| ST-V Arcade | 588,110 | 881,720 | 1,487,030 | 1,656,980 | 2,147,570 | 4,546,660 |

## Verify the installed ship

Run `python qa/oubu_roster.py SATURN_EXE SATURN_CUE STV_EXE CARTRIDGE` to cycle through the three- and four-ship selections in both games and fly Ōbu alongside the blue ship on either controller. Pass `--output DIRECTORY` to keep the pilot screen captures.

Setup reads the original selector graphics directly from the PlayStation disc. To reproduce the selector capture independently, run `python tools/oubu_select_art.py --disc SLPS-01172.cue --core PCSX_REARMED_LIBRETRO --bios BIOS_DIRECTORY --font "Times New Roman Bold.ttf" oubu-select.bin` with Pillow installed. The tool checks the complete packed artwork against the shipped digest.

### Legacy ship conversion

Run the headless replay with the two Sega executables and prepared Sega game files. It compares the installed artwork and gameplay measurements to recorded PS1 ship data. These checks run offline without a PS1 ISO, core or BIOS.

```sh
python qa/oubu_replay.py build/host/TerraDiver private/variants/saturn-oubu/oubu.cue \
  build/stv/TerraDiverSTV private/variants/stv/cartridge.bin
```

To include the 72 web release cases on each platform, build the `terra_check_oubu` target in each configured build directory and append `--lock-probes /path/to/saturn/terra_check_oubu /path/to/stv/terra_check_oubu`.

Append `--full-game` to fly Ōbu through both six-stage Sega campaigns. The replay holds three spare lives, checks that the second pilot has nine locks in every stage, and prints each cumulative score through the ending.
