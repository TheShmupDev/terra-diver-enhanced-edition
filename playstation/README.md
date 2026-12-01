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

## Music & movies

Choose **Include PlayStation content** on first launch or in **Manage content**, then open **Music & movies**. Choosing **Skip PlayStation content** hides Special Mode, the Ōbu and PlayStation arcade variants, and the PlayStation shelves. Saturn disc audio stays available. Choose a shelf, then a recording or picture. Everything is available from the start, including the endings. Use the seek bar to jump within a recording. **Start** on a controller pauses or resumes. **Esc** or the right face button returns to the launcher. From a source checkout, `python port.py play media` opens the library directly.

| Shelf | Content from the imported discs |
| --- | --- |
| PlayStation movies | The Data East logo, opening, six stage-clear CG scenes and four ending films, with their original stereo XA audio. |
| PlayStation artwork | Five Japanese newspaper illustrations decoded with the disc's own unpacker and palettes at 320×224. |
| PlayStation arranged music | All 21 sequenced cues, including title, pilot selection, stages, bosses, demos, game over, ranking and staff roll. |
| PlayStation radio dialogue | All 30 named stage radio recordings, in disc order. The labels use the stage and cue numbers on the disc. |
| Saturn disc audio | All 51 audio tracks on the Japanese Rev A disc, starting at each track's playback index. Saturn and arcade gameplay also use their original sequenced music. |

The PlayStation campaign plays its own story presentation. The ST-V editions with PlayStation music use the arranged cues during gameplay. The gallery lets you see every film without playing through a campaign and leaves each edition's timing and scores alone.

### Check PlayStation movie timing

On a cold boot with no controller input, the native game takes 17.615 seconds from the Data East movie's soundtrack to the opening movie's soundtrack. The same Japanese disc measured 17.753 seconds in PCSX ReARMed and 18.165 seconds in Beetle PSX. The previous native interval was 15.897 seconds. These runs use different BIOS boot paths, so the interval starts at the first movie.

The replay locates two excerpts from each original XA soundtrack in the game's stereo output. It checks their spacing and the interval between movies. Run it with NumPy, an imported media library and either reference core.

```sh
python qa/playstation/replay_movies.py private/ps-rank/build/TerraDiverSpecial \
  /path/to/pcsx_rearmed_libretro.dylib /path/to/scph5500.bin
```

### Build the offline collection

Import the game discs first. The import computer needs FFmpeg and the Python package `unicorn`.

```sh
python port.py prepare-media --core /path/to/pcsx_rearmed_libretro --bios /path/to/scph5500.bin
python port.py play media
```

If the 21 PlayStation music cues have already been rendered, `python port.py prepare-media` is sufficient. Use `--ffmpeg /path/to/ffmpeg` for an executable outside PATH. The importer verifies the PlayStation movie frame counts and audio durations, checks the Saturn track hashes and writes the media under `private/variants/collection`. A prepared player runs offline with SDL. Playback needs no discs mounted, external decoder, Python or emulator core.

For a private portable package, pass `--with-disc --with-media --stv-binary PATH --playstation-binary PATH` to `tools/package.py`. Use native binaries built for the target OS. The packaged launcher includes the three games, the Sega Ōbu variants and the gallery. PlayStation memory cards use the user's separate TerraDiver/PlayStation profile. Keep the generated media and personal packages private.

To check a prepared library, build the `terra_check_collection` target in the Saturn or ST-V build directory and run it with the path to the `collection` folder. It opens every entry with SDL, checks that each recording contains audio, seeks and pauses playback, uploads the last frame of every movie and opens each illustration at its original dimensions.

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

For a live comparison, supply a PCSX ReARMed libretro core and your Japanese SCPH-5500 BIOS. On Windows, use the executable's `.exe` suffix. Each replay starts from a clean save and selects Ōbu. It uses Special Mode for stage one and the disc's High Score Battle stage selector for stages two through seven. It restores the recorded pilot-entry seeds for each stage in the QA build and synchronizes the disc’s two random generators to those seeds before gameplay. All rank and player state comes from play. To run individual stages, append `--stages 1 7`.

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

Both runs use the same stage-entry random seeds and replenish one spare ship when the stock runs out. The web route records the controller buttons the original disc sampled and replays those presses through the native controller interface. It switches to continuous Rapid for the last boss. Both routes check the buttons the game received. All campaign score changes come from gameplay.

After each credit, the test runs 112 controlled cases against the scoring instructions on the disc. It compares both players’ counters, the multiplier display and the flags on the hit target across four award routines. The cases exercise web counter values one through nine, awards credited to both players, fixed awards and disabled scoring.

The PlayStation build now includes the time for a long seek from a dialogue audio track back to a data file. The stage simulation keeps running during that read. Previously, two early stage transitions shifted the rank timer enough to change the Stage 6 boss’s projectiles and the points earned by the web route.

| Stage cleared | Cumulative score with Rapid | Cumulative score with Shot/Web and Rapid |
| --- | ---: | ---: |
| 1 | 221,150 | 752,980 |
| 2 | 418,620 | 1,350,380 |
| 3 | 751,520 | 2,062,910 |
| 4 | 1,183,440 | 2,405,710 |
| 5 | 1,611,820 | 3,380,350 |
| 6 | 4,293,600 | 5,910,240 |
| 7 | 7,440,560 | 9,057,160 |

The macOS build matched 9,506 score changes on the Rapid route and 5,734 on the Shot/Web route. Both used Ōbu on the default difficulty against the Japanese disc in PCSX ReARMed with the SCPH-5500 BIOS. The replay also checks the final gameplay tick of each stage, including the delay between the last award and the stage change. On both routes, the native stage clock and score carry-over matched the disc through all seven clears.

Stage 3 still plays faster in real time during a busy section. Across the full stage, the native build spent 290 fewer display fields in active play on the Shot/Web route and 313 fewer on Rapid than PCSX ReARMed, about 4.8 and 5.2 seconds respectively. In a separate replay, gameplay ticks 5,001–6,500 took 1,500 display fields in the native build, 1,759 in PCSX ReARMed and 1,943 in Beetle PSX. All three reached 152,890 points at tick 6,500. The original console's duration for that section has yet to be measured.
