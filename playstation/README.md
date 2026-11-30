# PlayStation Special Mode and the Sega Ōbu options

Run `python port.py play` from the source checkout to choose an edition. On macOS, double-click **Play Terra Diver.command**. On Windows, use **Play Terra Diver.cmd**.

| Edition | How to fly Ōbu |
| --- | --- |
| Saturn original | Original Saturn campaign and three pilots. |
| Saturn with Ōbu | Choose the second, blue pilot card. It flies the yellow ship in the Saturn campaign. |
| ST-V Arcade with Ōbu | Insert a credit with X, press Start and select the second pilot. |
| ST-V with Ōbu, PlayStation music and rank | The same pilot flies the six arcade stages with the PlayStation sequencer music and difficulty tables. |
| PlayStation Special Mode | Press Start at the title. Press Left once from the red pilot to reach S.O.Q.-026 Ōbu, then confirm with Circle. Special Mode includes the PlayStation seventh stage. |

For a direct launch, use `python port.py play saturn`, `python port.py play saturn-oubu`, or `python port.py play playstation`. Use `python port.py play stv-ps-rules` for the combined arcade options. The Sega conversions keep their scores separate from each original edition.

In **PlayStation Special Mode**, hold **Circle** (**S** on the keyboard, right face button on a controller) for **Rapid** autofire. **Square** (**Z**, left face button) is **Shot/Web**. The game's control settings show both assignments for each player.

To jump straight to stage seven on the PlayStation disc, press **Select** at the title. Move down twice to **High Score Battle Mode**. Tap **Left ×3, Right ×8, Left ×5, Right ×7, Left ×4**. The row shows **7面**. Press **Circle**, select your pilot and confirm.

## Import on another computer

From this checkout, with Python 3.11+, Git, CMake, Ninja and a C/C++ compiler installed:

```sh
git submodule update --init --recursive
python port.py prepare "/path/to/Saturn Rev A.cue"
python port.py build
python port.py prepare-playstation "/path/to/SLPS-01172.cue"
python port.py play
```

Use the Japanese PlayStation release *Soukyuu Gurentai – Oubu Shutsugeki*. Keep the split-track CUE and its 32 BIN files together. The importer can also unpack a CHD using the framework’s bundled disc reader. The first PlayStation build downloads the pinned PSXRecomp framework and compiler dependencies. The importer verifies the PlayStation data track, generates native code and reads the ship art from that disc. The original disc files stay at their imported locations.

## What each edition runs

**PlayStation** runs the original PS1 game from its own disc. The native build includes the boot program and statically recompiled code from the shared gameplay module, stage modules, title and pilot selection. The runtime can interpret code outside its verified native coverage. The PlayStation edition uses its own renderer and controller settings.

Special Mode uses the PlayStation disc's rank routines. On the default difficulty, the stage table supplies base ranks of **16, 24, 40, 56, 72, 88, 0**. The seventh entry is zero on all eight difficulties. Player power and accumulated rank can still raise the final value on stage seven. The original also accounts for both players' power in co-op and caps the final rank at 255.

**Saturn and ST-V with Ōbu** use the second pilot card, the 80 PlayStation ship frames and its palette. Both players can acquire nine targets. Ōbu moves 4.5 pixels per tick horizontally. All 41 moving ticks in a Stage 1 replay with horizontal and diagonal inputs match the PlayStation in both Sega builds. The shot lists, projectile templates and all six firing schedules match the original Ōbu tables. HO-SEN and OUKA use their PlayStation release families, damage and lock ordinals. The projectile comparison checks 72 initializations per Sega build, covering both players, both webs, all nine locks and switching webs during release. Full attack trajectories, collision timing, bomb behavior and scoring across an entire credit still need a synchronized PlayStation comparison. The Saturn conversion uses gameplay-table overrides, which disable achievements for this edition.

**ST-V PlayStation options** use the cabinet’s controls, rank HUD and display settings. Choose **ST-V Arcade with PlayStation music** to keep the original ships and rank. From the command line, `--oubu`, `--arranged-music` and `--special-rank` can be combined independently after `python port.py play stv --`. Special rank reads the seven-column difficulty table on your PlayStation disc. The six playable stages are the arcade campaign. The PlayStation seventh stage is currently playable in the separate PlayStation edition.

The soundtrack importer uses the original PlayStation sequencer, instruments and SPU to render stereo audio and determine loop positions. It requires the imported disc, a PCSX ReARMed libretro library for your computer, and the Japanese SCPH-5500 BIOS. The ST-V executable streams the prepared cues and mixes the cabinet’s sound effects during gameplay. Cues without a mapped replacement use the cartridge music.

```sh
python tools/arranged_music.py "/path/to/SLPS-01172.cue" "/path/to/pcsx_rearmed_libretro.dylib" "/path/to/scph5500.bin"
python port.py play stv-ps-rules
```

The graphics and executable code are generated locally from the discs. The launcher's PlayStation framework is pinned to [PSXRecomp c6d850a](https://github.com/RetroPortingToolKit/psxrecomp/tree/c6d850a17e7e6365840cdf50a30df12861cb8d24).

## Verify the Sega conversions

Build the probe in each configured build directory. The web and rank tests require Python's `unicorn` package.

```sh
cmake --build build/host --target terra_check_oubu
cmake --build build/stv --target terra_check_oubu terra_check_special_rank
python qa/playstation/web_projectiles.py "/path/to/SLPS-01172.cue" build/host/terra_check_oubu build/stv/terra_check_oubu
python qa/playstation/stv_rank.py "/path/to/SLPS-01172.cue" build/stv/terra_check_special_rank
python qa/playstation/ship_motion.py "/path/to/SLPS-01172.cue" /path/to/pcsx_rearmed_libretro.dylib /path/to/scph5500.bin \
  build/host/TerraDiver private/variants/saturn-oubu/oubu.cue build/stv/TerraDiverSTV private/variants/stv/cartridge.bin
```

The ST-V rank comparison matched 443 reads from the PlayStation routines. This covers all difficulty and course columns, co-op power, timer increments, rank loss and saturation. The default Stage 1 base rank in the combined ST-V edition is 16.

Append `--shot-power 0` through `--shot-power 5` to the movement command to compare the primary shot at each power level. Each comparison starts at the first active projectile in the entity pool. Both Sega builds matched the number of live shots, their three position coordinates and their damage over the first 14 ticks of each volley. Special Mode adds one to each projectile's base damage and alternates the bounds check with collision registration.

## Verify PlayStation rank

After importing the PlayStation disc, build a separate QA executable. Run these commands from the checkout in a POSIX shell with the project's Python 3.11+ environment active.

```sh
cmake -S private/psx-special/TerraDiverSpecial -B private/ps-rank/build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PROJECT_INCLUDE=$PWD/qa/playstation/rank.cmake"
cmake --build private/ps-rank/build --target psx-runtime
python -m pip install unicorn
python qa/playstation/rank.py private/ps-rank/build/TerraDiverSpecial
```

The test executes the original MIPS instructions directly from the verified disc, then feeds the same inputs to the native dispatch functions. It checks every stage and difficulty, both columns of the original stage table, two-player power, timer rollovers, rank changes, resets and saturation. It also checks all 256 rank values against the shared routines that set enemy parameters in 16- and 32-point bands. The production build verifies that all eleven required entry points compiled.

For a live comparison, supply a PCSX ReARMed libretro core and your Japanese SCPH-5500 BIOS. On Windows, use the executable's `.exe` suffix. Each replay starts from a clean save and selects Ōbu. It uses Special Mode for stage one and the disc's High Score Battle stage selector for stages two through seven. It synchronizes the two random generators before gameplay. All rank and player state comes from play. To run individual stages, append `--stages 1 7`.

```sh
python qa/playstation/replay_rank.py private/ps-rank/build/TerraDiverSpecial \
  /path/to/pcsx_rearmed_libretro.dylib /path/to/scph5500.bin
```

To repeat the independent stage-one check, pass the Beetle PSX libretro library in place of PCSX ReARMed and append `--beetle`. Both comparisons check the gameplay random generator on every stage-one tick.

On macOS, the native build matched all **1,723** reads in **483** controlled cases. Across seven Ōbu replays, rank and player state matched on **14,435** gameplay ticks, including the exact tick of each last ship loss. On stage one, the native build, PCSX ReARMed and Beetle PSX all lost the last ship at tick **2,651**, at rank **22**. These checks cover one route per stage on the default difficulty.

The stage-one boss reads flags at `parent + 0xB0` even when its parent pointer is zero. On the Japanese PlayStation this reads the first instruction of the BIOS B0 syscall vector. The port gives that instruction the same encoding in the bundled OpenBIOS vector, which keeps boss movement and its random draws in sync with the disc.

Start a new credit after upgrading from the build with the 23-tick difference. Its in-stage save states carry the previous runtime's execution profile and fail the compatibility check.

## Verify Special Mode scoring

Use the same QA executable, PCSX ReARMed core and Japanese SCPH-5500 BIOS as the rank check. This replay selects Ōbu at the title and plays one continuous credit through all seven stages. It compares the first score sampled at every game tick, the sequence of score changes, each stage-clear bonus and the total carried into the next stage. Use `--route rapid` or `--route web` to run one route.

```sh
python qa/playstation/replay_score.py private/ps-rank/build/TerraDiverSpecial \
  /path/to/pcsx_rearmed_libretro.dylib /path/to/scph5500.bin
```

Both runs use the same stage-entry random seeds and replenish one spare ship when the stock runs out. The web route records the controller buttons the original disc sampled, replays those presses through the native controller interface and checks the buttons the game received. It switches to continuous Rapid for the last boss. All score changes come from gameplay.

| Stage cleared | Cumulative score with Rapid | Cumulative score with Shot/Web and Rapid |
| --- | ---: | ---: |
| 1 | 221,150 | 752,980 |
| 2 | 418,620 | 1,350,380 |
| 3 | 751,520 | 2,062,910 |
| 4 | 1,183,440 | 2,405,710 |
| 5 | 1,611,820 | 3,380,350 |
| 6 | 4,293,600 | 5,910,240 |
| 7 | 7,440,560 | 9,057,160 |
