# Terra Diver native port

Play the Japanese Sega Saturn Rev A edition of *Soukyuu Gurentai* on Windows, macOS or Linux. The build translates the game's SH-2 program and seven stage overlays into C++ and links them into a native executable. The runtime supplies the Saturn video, sound, CD and controller interfaces. The installed game runs offline, independently of RetroArch, FBNeo, test workstation and a Saturn BIOS.

## ST-V arcade edition

Open the dual-edition desktop build to choose **Sega Saturn** or **ST-V Arcade**. The source launchers **Play Terra Diver.command** and **Play Terra Diver.cmd** also show the optional editions. Use the **D-pad** or **left stick** to highlight a version and press the **bottom face button** or **Start** to launch. The arrow keys and Enter or a mouse click also work.

In ST-V Arcade, use **A** on the keyboard or the controller’s **top face button** to insert a coin, then **Enter** or **Start** to join. Each player uses their own controls. The arcade cabinet performs its original power-on checks before the game appears.

Press **Q** (player one's L binding) to open the ST-V test menu. **W** (R) moves the cursor and **Q** selects. **System Assignments** contains attract-mode sound. The cartridge's **Game Assignments** menu contains difficulty, stock and extends. Exit through the test menus to store changes. In the Saturn edition, press **Start** on the Options screen to save and return to the title.

ST-V keeps cabinet settings in `stv.eep` and cartridge settings in `stv.eep.bram`. Choosing **SET** in Clock Adjustments saves the cabinet date and time in `stv.eep.rtc`. Keep these files together when moving a cabinet profile.

To build the native arcade program from your own Japanese cartridge and BIOS, run these commands from the repository root.

```sh
python3 port.py prepare-stv /path/to/sokyugrt.zip /path/to/stvbios.zip
python3 port.py play stv
```

This build supports the JUET 960821 cartridge and Japanese BIOS `epr-20091.ic8`. The importer verifies all five chips and the BIOS, then translates the SH-2 programs to C++. Cabinet settings and battery-backed memory are saved separately from the Saturn game. In a packaged dual-edition build, `--edition saturn` and `--edition stv` launch each version directly. Pass `--stv-binary` to `tools/package.py` to include the companion executable for the target platform. For a private package with the imported game data, add `--with-disc`.

ST-V uses the arcade sprite-buffer timing by default. In a clean replay of each of the three ships, Stage 1 starts on refresh 2,805 in both the native build and the original cartridge running in Beetle Saturn. Timing, player position, ship, lives, bombs, score, difficulty rank and random state match through all 5,400 measured updates. Of those pictures, 4,960 match in full. Across the three ships, 99.8327% of 425,779,200 visible pixels match. Differences remain during attract mode and some combat effects. Later stage timings also diverge. These measurements use an emulator reference. [Results by ship](qa/stv_accuracy_results.json)

To reproduce the comparison, install Pillow and use a separate reference directory for each ship. The replay inserts a coin and uses movement, shots, the targeting web and a bomb. The compare command fails on any difference by default. Use `--check-baseline` to detect regressions against the recorded results, or `--report-only` to print measurements. Recording with `--all-frames` also measures the total number of differing pixels.

```sh
python3 qa/stv_accuracy.py record /path/to/mednafen_saturn_libretro.so /path/to/bios /path/to/sokyugrt.zip private/stv-pilot-1 --ship 1 --all-frames
python3 qa/stv_accuracy.py compare build/stv/TerraDiverSTV private/variants/stv/cartridge.bin private/stv-pilot-1 --check-baseline
```

The longer test holds spare lives at three so one set of inputs reaches all six stages and the ending. It follows the native game through the staff roll and back to the title and attract demo, for 180,000 refreshes in total. On this route the ending begins on refresh 117,915 in the native build and 118,915 in the reference, about 16.7 seconds apart. Recording the same route in the emulator lets the test report when each stage loads.

The longer route presses fire later during the briefing. Both games enter Stage 1 on refresh 3,085 with the same random seed of 3,057. The cabinet BIOS runs its cold reset and waits through the 100 ms clock change. The regression replay checks the BIOS counter before and after the switch, then compares every refresh through 6,211. The first timing difference is on refresh 6,212, when the original repeats gameplay update 3,127. Scores first differ at update 3,256. Physical ST-V board timing remains unverified. [Sega SMPC User’s Manual, section 2.4](https://antime.kapsi.fi/sega/files/ST-169-R1-072694.pdf#page=28)

```sh
python3 qa/stv_accuracy.py briefing build/stv/TerraDiverSTV private/variants/stv/cartridge.bin
python3 qa/stv_accuracy.py record-campaign /path/to/mednafen_saturn_libretro.so /path/to/bios /path/to/sokyugrt.zip private/stv-campaign.json
python3 qa/stv_accuracy.py campaign build/stv/TerraDiverSTV private/variants/stv/cartridge.bin --reference private/stv-campaign.json
```

## Playtest with other people

Send `dist/Playtest/Terra-Diver-Playtest-Kit.zip`. Add **Saturn** (Japanese Rev A BIN folder), **ST-V Arcade** (`sokyugrt.zip` and `stvbios.zip`), or both. Set controls and sound once. Both games can launch from the same screen. [Build the kit](setup/README.md)

## Play your personal copy

| Platform | Launch |
| --- | --- |
| Apple Silicon Mac | Open `dist/Saturn fidelity/Terra Diver.app`. The app and its SDL3 library target macOS 13 and later. Tested on macOS 26.5.2. |
| Windows x64 | Open `dist/Saturn fidelity/TerraDiver-windows-x64` and double-click `TerraDiver.exe`. |
| Linux x86-64 | Open `dist/Saturn fidelity/TerraDiver-linux-x86_64` and run `./TerraDiver`. Tested on Ubuntu 24.04. |

These personal packages include the 52 verified tracks from the imported disc and their SDL3 library. Keep the extracted folder together when moving the game.

| Control | Keyboard | Xbox-style controller |
| --- | --- | --- |
| Move | Arrow keys | D-pad or left stick |
| Start | Enter | Start / Menu |
| Saturn A, B, C | Z, X, C | Left, bottom, right face buttons |
| Autofire (hold) · Saturn | Q or W | Either shoulder button |
| Autofire (hold) · ST-V Arcade | D | Right trigger |
| Autofire (hold) · PlayStation Special Mode | S | Right face button (Circle) |
| Full screen | F11 or Alt+Enter | |
| Pause menu and display settings | Esc | Back / Guide |

Hold **Autofire** for repeated shots. Hold the regular **Fire / lock-on** button to open the targeting web and release it to attack.

To change a Saturn or ST-V binding, pause with **Esc** or the controller’s **Back / Guide** button. From **Resume**, press **Right** and select **Keyboard & controller**. Click the assignment you want to change, or use the arrows, D-pad or left stick and press **Enter** or the bottom face button. Press the new key, button or trigger. The game saves it immediately. If the input already controls another action, you can confirm the swap or cancel.

The keyboard controls player one. The controller column shows the player number and controller name. With several controllers connected, select the name to switch devices. Assignments follow the controller model when you reconnect it. **Reset keyboard** and **Reset controller** restore their respective button defaults. The Saturn options menu controls what each Saturn button does in the game. If an older keyboard profile uses Esc for gameplay, **Shift+Esc** opens the pause menu.

### Game language

Saturn and ST-V Arcade share one language setting. Japanese is the default. To play in English, pause with **Esc** or **Back / Guide**, highlight **Language on launch**, use **Left** or **Right** to choose **English**, then quit and relaunch the game. In the playtest setup, you can also choose **English (basic)** under **Game language** on the **Play** screen before launching either edition.

English covers pilot profiles and mission briefings in both editions. The Saturn title menu also shows **Launch**, **Training** and **Options**. Some artwork and Saturn submenus still use Japanese. You can switch back to Japanese the same way.

Both editions automatically keep their own high scores and initials after name entry. In the desktop build, Saturn stores its rankings in `saturn-recomp/T-10616G_V2.000/backup.bin` and ST-V Arcade stores its rankings in `TerraDiver/stv.eep.bram`. Keyboard and controller mappings are in `saturn-recomp/settings.ini`. These paths are under `%APPDATA%` on Windows, `~/Library/Application Support` on macOS and `$XDG_DATA_HOME` (default `~/.local/share`) on Linux. In the playtest installer, **Saves & logs** opens the profile containing `backup.bin` and `stv.eep.bram`.

## Input latency and VSync

The Saturn edition defaults to the 4:3 picture and **Reduce input lag** on. On the test workstation RTX 4060, VSync defaults to **Off** and NVIDIA Reflex to **Boost**. Existing display preferences carry over when upgrading. Open the pause menu with **Esc** or the controller’s **Back / Guide** button. Use left and right to change a setting. It takes effect immediately and is saved for the next launch.

| Setting | What it does |
| --- | --- |
| Picture scale | **4:3** fits the Saturn TV aspect ratio with pixel-art scaling. **Integer** centers the active picture and repeats source pixels by whole numbers wherever they fit. It accounts for the change between 224-line gameplay and the 448-line title. |
| CRT filter | **Off** displays the original game pixels. **Lottes Fast** curves the 4:3 picture. In **Integer**, its scanlines follow a flat pixel grid. At 2× each source row has a bright and a dim display row. The RGB grille appears when at least three display pixels fit across a source dot. **Royale** adapts the test workstation Quake preset to the Saturn picture, with horizontal preblur, Rec.709 colour, bloom and diffusion. |
| Rank HUD | **Off** by default. **Number** shows the Saturn difficulty rank. **Graph** shows the last minute of gameplay, and **Both** places the line beside the number on the credits row. |
| VSync Off | Requests immediate presentation. The display may tear, and a desktop compositor can still affect timing. |
| VSync On | Synchronizes presentation with the display to prevent tearing. The game keeps its original speed on high-refresh displays. |
| VSync Adaptive | Synchronizes while rendering keeps up and allows tearing when a frame misses refresh. The option appears on renderers that accept it. A saved Adaptive setting falls back to On when unavailable. |
| Reduce input lag (Saturn) | **On** samples the digital pad during the current combat update and displays completed sprites one refresh earlier. **Off** restores the original controller and sprite timing. |
| Reduce sprite lag (ST-V Arcade) | **Off** uses the original arcade sprite timing. **On** can display completed sprites one refresh earlier. |
| NVIDIA Reflex Off / On / Boost | On lets the NVIDIA driver schedule frame work. Boost also requests higher GPU clocks and can draw more power. The option appears on supported Windows Direct3D 11 and 12 devices. |

Both CRT filters draw one scanline per Saturn image row and one phosphor group per column. When you resize the window or change picture scale, fine details blend according to the available display pixels. The pause menu stays sharp, and F12 captures the unfiltered game picture with the selected rank HUD.

In local Saturn combat, movement and weapons use the same fresh digital-pad sample. The next pad sample retains a press even if the mapped key or digital gamepad button was released between polls. Start follows its held state. Multitaps and network-synchronized play use the original controller sampling. On the Mac the renderer uses two Metal drawables. On supported Windows GPUs, Reflex marks input, simulation, rendering and presentation. [NVIDIA Direct3D latency API](https://docs.nvidia.com/nvapi/group__dx.html)

In Stage 1, all three ships first moved or showed a shot **two refreshes after input** on Windows, macOS and Linux. The previous responsive build took **three refreshes**. Original timing takes **four**. Each refresh is about 16.7 ms. With **Reduce input lag** off, all 683,472 sampled pictures and their refresh numbers matched the previous native build across six full campaign replays.

On a private Linux display, the median time from an injected key transition to the player update fell from **27.03 to 10.41 ms**. The 95th percentile fell from **33.51 to 16.60 ms**. These are the medians of three paired runs per build, each with 160 transitions. The new build registered all 80 two-millisecond keyboard taps in a separate test, up from 5 of 80. It also registered all 80 SDL virtual gamepad taps in a recorded replay test. [Latency measurements](qa/input-latency-results.json)

On the test workstation RTX 4060 in Stage 1, Reflex Boost reported a median **3.16 ms** from the driver's input marker to GPU completion with VSync Off and **14.69 ms** with VSync On. Each test marked 360 presentations and used the most recent 64 driver reports. Display scanout and panel response require a physical measurement.

To repeat the Linux input tests on a private display, install Xvfb, xauth and python-xlib. The short-tap test also needs a C compiler and SDL3 development files.

```sh
xvfb-run -a python3 qa/input_latency.py build/host/TerraDiver "/path/to/game.cue" --pairs 80
xvfb-run -a python3 qa/input_taps.py build/host/TerraDiver "/path/to/game.cue" --pairs 80
```

The frame-response test runs on all three platforms.

```sh
python3 qa/sprite_response.py build/host/TerraDiver "/path/to/game.cue" --all-ships
```

## Build from your disc

Use Git, Python 3.11 or newer, CMake 3.20 or newer, Ninja, a C++20 compiler and SDL3 development files. Builds were exercised with Apple Clang on Apple Silicon, GCC on Linux and MinGW-w64 for the Windows executable. Run the following from the project root; on Windows `py -3` can be used for `python3`.

```sh
git submodule update --init
python3 port.py prepare "/path/to/Soukyuu Gurentai (Japan) (Rev A).cue"
python3 port.py build
```

Preparation checks the layout and SHA-1 of every BIN against `disc-rev-a.json`. The supported disc identifies itself as `T-10616G V2.000`. Keep the CUE and its BIN files together. The first build generates the game code and writes the executable to `build/host/TerraDiver` (or `TerraDiver.exe` on Windows). It opens the registered disc automatically. You can pass `--cue "/path/to/disc.cue"` to choose another copy of the same revision. The standard launch uses Saturn double-speed data reads and seek delays. The game reads its battery clock at stage entry, and streams data during the final stage. The optional `--fast-drive` switch accelerates reads and skips seeks, changing menu timing, random seeds and some final-stage encounters. The historical fixed-field screenshot and host-input tests explicitly select the accelerated mode. The visible-response test runs at Saturn drive speed. If SDL3 is installed outside CMake's search path, append `-- -DSDL3_DIR=/path/to/lib/cmake/SDL3` to the build command.

`tools/package.py` creates the application or portable folder from a built executable and its matching SDL3 shared library. Run it on macOS when creating the signed Mac app. For example, on Linux:

```sh
python3 tools/package.py linux build/host/TerraDiver build/host/lib/libSDL3.so.0 dist/TerraDiver-linux-x86_64 --with-disc
```

Without `--with-disc`, the package uses the absolute path of the imported disc on that machine. Disc images, any reference BIOS, generated game C++, compiled executables and test captures stay outside version control. The repository contains the importer, revision fingerprints, game-specific source and checks. The packages include the runtime and SDL3 notices, and the GPLv2 license for the Mednafen-derived VDP1 rasterizer enabled by this build. The Windows package also includes the NVIDIA NVAPI license.

### Reading the Saturn source

Start with `tools/saturn_symbols.py` for identified Rev A routines such as the player-input handler and web-lock allocator. Each generated name ends with its original SH-2 address, so you can match a debugger trace to a C++ function. `python3 port.py build` writes these functions under `build/generated`. Files starting with `p_soq_` contain the resident game program. The `p_stg_` files contain stage and menu overlays that the Saturn loads into the same address range. Each numbered file groups complete routines.

`src/overlay.cpp` resolves calls into the currently loaded overlay. `src/combat_timing.h` models combat slowdown, and `src/graphics_transfer_timing.h` models sprite and tile upload timing. The code that samples live controls and presents frames is in `src/desktop/`.

## What has been verified

- `qa/high_scores.py` enters initials for a qualifying score in each edition, force-quits both games, then cold-boots each one and checks the first-place entry and the HUD score. It uses a temporary player profile.
- In a cold boot of the Japanese Rev A disc in Beetle Saturn, **1,688 of 1,830 fields** matched every visible RGB pixel. This includes the publisher, title, six pilot-selection fields and every native field from 2,980 through 4,801 in Stage 1. **144,270,353 of 144,370,688 pixels matched (99.9305%)**. The largest difference was 10,769 pixels on field 4,791. At the same points in the original replay, 177 fields improved over the previous pixel baseline and seven became less accurate. The strict historical pixel check flags those seven fields.
- The recompiler now supplies the SH-2 division result registers used by the game's vector math. The VDP1 renderer follows the command list as the Saturn clock advances, allowing uploads to change a texture between two draw commands. Matching the game clock at stage entry reproduces the enemy sequence in the normal-life reference replay.
- A 180,000-field assisted campaign on Windows, macOS and Linux reaches the final battle, ending and ranking. All 31 screenshots match across the three native builds. The eight compiled modules execute. This test holds spare lives at three. The 20 normal-life screenshot checkpoints also match across platforms. Windows and Linux produce identical stereo PCM. Of 7,077,818 channel samples, 19 differ by one unit on macOS.
- In a separate renderer check, the Windows, macOS and Linux VDP2 compositors each reproduced every visible pixel in **55 of 55 sampled fields** across all seven stage overlays and the subsequent attract screens. Each received the completed sprite framebuffer from the reference, then the background video memory, palette and registers just after the last visible line. A 15 × 7 area of the HUD changes between those sampling points in two of the captures. The full-campaign comparison below uses the native sprite framebuffer and checks the composed picture during play. The reference is Beetle Saturn with a Japanese 1.01 BIOS.
- On a private Linux display, integer scaling reproduced every output pixel of the 352 × 224 publisher screen and 352 × 448 title at 704 × 448. Earlier checks exercised all three pilots, two-player join and combat, the Saturn options and training screens, a normal continue and backup memory.

Run the repeatable checks from the repository root, substituting the paths for the host:

```sh
python3 qa/check.py build/host/TerraDiver "/path/to/game.cue" --out private/stage1-check
python3 qa/campaign.py build/host/TerraDiver "/path/to/game.cue" private/campaign-check
```

For the original-versus-native comparison, install Pillow and supply a Beetle Saturn libretro core and a directory containing your Japanese `sega_101.bin`. The verified reference core was built from revision `7126d65b83b65b4316736434ecca2f5ff4f1a3dd`. The comparison creates fresh temporary backup memory, accounts for the BIOS and disc delays at boot, and checks the Stage 1 random seed. The command returns a failure if any compared pixel differs. Add `--report-only` to collect the measurements while differences remain. [Beetle Saturn reference source](https://github.com/libretro/beetle-saturn-libretro/tree/7126d65b83b65b4316736434ecca2f5ff4f1a3dd)

```sh
python3 qa/reference.py /path/to/mednafen_saturn_libretro.so /path/to/bios "/path/to/game.cue" private/stage1-check
```

For the continuous comparison above, add `--all-fields` to both the capture and the reference commands. Keep the capture directory on a volume with at least 500 MB free. Use `--check-baseline` on the reference command to fail if any field gains even one differing pixel over the recorded build. Any field that matched in the recorded baseline has a zero-pixel limit.

To compare the native background and sprite composition across the campaign using captured video memory, build the optional QA executable and run these commands. Recording takes 185,000 Saturn fields and needs about 60 MB for the captured video memory and reference images. Use a separate empty directory for each recording.

```sh
cmake --build build/host --target terra_compare_layers
python3 qa/reference_layers.py record /path/to/mednafen_saturn_libretro.so /path/to/bios "/path/to/game.cue" private/reference-layers
python3 qa/reference_layers.py check build/host/terra_compare_layers private/reference-layers
```

## Compare scoring and boss behavior

The gameplay replay runs each ship from a clean boot through the six combat stages and into the ending. The reference plays the Japanese Rev A disc in Beetle Saturn. Both sides use three spare lives during this campaign. Movement, weapon inputs and bombs go through the controller. The native comparison supplies the clock value read at each stage entry so each side starts that stage with the same random sequence.

On Normal difficulty, the two routes matched all 36 stage-end scores. The score matched at the same SH-2 instruction on every one of the 683,475 updates. [Per-stage scores, enemy records, refresh timing and pictures](qa/campaign-fidelity-results.json)

| Ship | Final score on the standard route | Final score with alternate weapons |
| --- | ---: | ---: |
| S.O.Q.-004 | 3,277,630 | 3,587,170 |
| S.O.Q.-010 | 2,985,150 | 1,728,490 |
| S.O.Q.-025 | 1,487,250 | 2,572,990 |

At the same instruction in both runs, every occupied enemy record matched on 683,384 of 683,475 updates. The remaining 91 updates are consecutive, from 12,749 to 12,839, on the alternate S.O.Q.-004 route against the Stage 5 boss. On a long diagonal, the original aiming routine reads below its lookup table into the SH-2 interrupt stack. Enemy positions, damage, destruction counts, player positions, bomb stock, difficulty rank and random state matched at every paired refresh.

Across consecutive paired updates, the Saturn reference repeated 660 video fields and the native game repeated 479. The interval between updates differed 329 times, down from 533. The native master SH-2 scheduler now accounts for translated instruction work during combat. The CD model reports seek completion and end-of-play at the drive’s subcode checks.

Three separate single-credit runs used normal life stock and ended in Stage 1. All 10,160 updates matched, including score, lives, enemy records and the number of refreshes between updates. After the last death, the ships resumed after 872, 894 and 812 refreshes respectively. Their game-over scores were 305,140, 112,820 and 40,760. The comparison covers graphics loading, ranking-screen saves and the credit reset. On a separate manual-initials replay the score digits matched on the three sampled refreshes. The first matching scenery samples arrived one, three and four refreshes late. On the first unattended ranking screen, 518 of 534 full pictures matched.

The full RGB picture matched on **606,641 of 683,472 paired updates**. At least one pixel differed on 76,831 pictures, and 3 game updates occurred between native refreshes. The macOS and Linux builds produced identical pictures at every sampled update. In a separate count from 1,000 pictures across all six stages on the standard S.O.Q.-004 route, 99.8879% of individual pixels matched the Saturn reference. These comparisons use **Reduce input lag Off**. Physical Saturn video and other difficulty settings remain unverified.

The comparison checks score, player position, spare lives, bomb stock, difficulty rank, random state, spawn and destruction counts, draw count and every byte of each occupied enemy record. It samples at video refreshes and aligns the samples by the game's own update counter. The JSON report identifies the first difference, the number of affected updates and the number of refreshes spent on each update. The strict comparison exits with a failure when any measurement differs. The native QA controller runs on macOS or Linux.

Add `--alternate-weapons` to the recording command for a second route with vertical movement, repeated bombs and C-button switches between the wide and focused targeting webs. The comparison reads the actual controller inputs from the recording. [Japanese Saturn instruction manual, controls on page 5](https://bdjogos.com.br/manuais/244-sokyugurentai-sega-saturn-manual-jpn.pdf)

Add `--unassisted` to both recording and comparison to play one credit with the normal life stock. The replay follows that credit to game over or the ending.

```sh
for ship in 1 2 3; do
    python3 qa/behavior.py record /path/to/mednafen_saturn_libretro.so /path/to/bios "/path/to/game.cue" "$ship" "private/ship-$ship.csv.gz"
    python3 qa/behavior.py compare build/host/TerraDiver "/path/to/game.cue" "private/ship-$ship.csv.gz" "$ship" "private/ship-$ship.json"
done
c++ -std=c++17 qa/division.cpp -o private/check-division && private/check-division
cmake --build build/host --target terra_check_cd_dma && build/host/terra_check_cd_dma
cmake --build build/host --target terra_check_cd_drive && build/host/terra_check_cd_drive
```

To compare every game picture, record the same route from a cold boot of the reference and the native port. Each capture hashes the first refresh that shows an update. The comparison checks image dimensions and all visible RGB bytes, and reports each missing or extra update. Use the disc-speed setting and original sprite buffering. For the alternate route, supply its controller trace and add `--alternate-weapons` to the reference command.

```sh
python3 qa/campaign_video_trace.py reference /path/to/mednafen_saturn_libretro.so /path/to/bios "/path/to/game.cue" private/ship-1.csv.gz private/original-rgb.csv.gz 1
python3 qa/campaign_video_trace.py native build/host/TerraDiver "/path/to/game.cue" private/ship-1.csv.gz private/behavior.json private/native-rgb.csv.gz 1
python3 qa/campaign_video_trace.py report private/original-rgb.csv.gz private/native-rgb.csv.gz private/pictures.json
```

For an instruction-level comparison, build diagnostic copies from the existing Ninja game build and the built reference checkout. The command below uses the macOS core filename. At the instruction that advances the stage counter, both probes capture a SHA-256 of the occupied enemy slots and the score. This samples the same point in an update even when the machines reach video refresh at different points in that update.

```sh
python3 qa/behavior_boundary.py build build/host /path/to/beetle-saturn-libretro private/probes
TERRA_SCORE_LOG="$PWD/private/original-scores.bin" TERRA_BOUNDARY_LOG="$PWD/private/original-enemies.bin" python3 qa/behavior.py record \
    private/probes/mednafen_saturn_libretro.dylib /path/to/bios "/path/to/game.cue" 1 private/ship-1.csv.gz
TERRA_SCORE_LOG="$PWD/private/native-scores.bin" TERRA_BOUNDARY_LOG="$PWD/private/native-enemies.bin" python3 qa/behavior.py compare \
    private/probes/TerraDiver "/path/to/game.cue" private/ship-1.csv.gz 1 private/ship-1.json
python3 qa/behavior_boundary.py compare private/native-enemies.bin private/original-enemies.bin
python3 qa/behavior_boundary.py compare --scores private/native-scores.bin private/original-scores.bin
```

The original implementation milestones and reference criteria are in the [porting plan](PORTING_PLAN.md).
