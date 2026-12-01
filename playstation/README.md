# Ōbu in the Sega editions

Check **Use Oubu ship** at startup, launch Saturn or ST-V Arcade and select the second, blue pilot card. The checkbox starts off and remembers your choice. Each game uses its own six-stage Sega campaign, sound and difficulty, and keeps separate scores when Ōbu is enabled.

From a source checkout, run `python port.py play` to open the same ship choice. To install the two prepared ship files into a fresh checkout, run `python port.py prepare-oubu /path/to/oubu` using the **oubu** folder in a playtest installation. You can import the Saturn disc or ST-V cartridge before or after this step.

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

Run the headless replay with the two Sega executables and prepared Sega game files. It compares the installed artwork and gameplay measurements to recorded PS1 ship data. These checks run offline without a PS1 ISO, core or BIOS.

```sh
python qa/oubu_replay.py build/host/TerraDiver private/variants/saturn-oubu/oubu.cue \
  build/stv/TerraDiverSTV private/variants/stv/cartridge.bin
```

To include the 72 web release cases on each platform, build the `terra_check_oubu` target in each configured build directory and append `--lock-probes /path/to/saturn/terra_check_oubu /path/to/stv/terra_check_oubu`.

Append `--full-game` to fly Ōbu through both six-stage Sega campaigns. The replay holds three spare lives, checks that the second pilot has nine locks in every stage, and prints each cumulative score through the ending.
