# Terra Diver native port

Play the Japanese Sega Saturn Rev A edition of *Soukyuu Gurentai* on Windows, macOS or Linux. The build translates the game's SH-2 program and seven stage overlays into C++ and links them into a native executable. The runtime supplies the Saturn video, sound, CD and controller interfaces. The installed game runs offline, independently of RetroArch, FBNeo, test workstation and a Saturn BIOS.

## Play

| Platform | Launch |
| --- | --- |
| Apple Silicon Mac | Open `dist/Terra Diver.app`. The app and its SDL3 library target macOS 13 and later. Tested on macOS 26.5.2. |
| Windows x64 | Extract `dist/TerraDiver-windows-x64.zip`, open the extracted folder and double-click `TerraDiver.exe`. |
| Linux x86-64 | Extract `dist/TerraDiver-linux-x86_64.tar.gz`, open the extracted folder and run `./TerraDiver`. Tested on Ubuntu 24.04. |

These personal packages include the 52 verified tracks from the imported disc and their SDL3 library. Keep the extracted folder together when moving the game.

| Control | Keyboard | Xbox-style controller |
| --- | --- | --- |
| Move | Arrow keys | D-pad or left stick |
| Start | Enter | Start / Menu |
| Saturn A, B, C | Z, X, C | Left, bottom, right face buttons |
| Full screen | F11 or Alt+Enter | |
| Pause menu and display settings | Esc | Back / Guide |

The Saturn options menu lets you adjust the game's controls and settings. The host keeps keyboard and controller mappings in `saturn-recomp/settings.ini` and the game's backup memory in `saturn-recomp/T-10616G_V2.000/backup.bin`. These paths are under `%APPDATA%` on Windows, `~/Library/Application Support` on macOS and `$XDG_DATA_HOME` (default `~/.local/share`) on Linux.

## Input latency and VSync

The default picture uses the original Saturn sprite timing and 4:3 aspect ratio. On the test workstation RTX 4060, VSync defaults to **Off** and NVIDIA Reflex to **Boost**. For the earliest visible movement and firing, turn **Early sprites On**. Existing display preferences carry over when upgrading. Open the pause menu with **Esc** or the controller’s **Back / Guide** button. Use left and right to change a setting. It takes effect immediately and is saved for the next launch.

| Setting | What it does |
| --- | --- |
| Picture scale | **4:3** fits the Saturn TV aspect ratio with pixel-art scaling. **Integer** centers the active picture and repeats source pixels by whole numbers wherever they fit. It accounts for the change between 224-line gameplay and the 448-line title. |
| VSync Off | Requests immediate presentation. The display may tear, and a desktop compositor can still affect timing. |
| VSync On | Synchronizes presentation with the display to prevent tearing. The game keeps its original speed on high-refresh displays. |
| VSync Adaptive | Synchronizes while rendering keeps up and allows tearing when a frame misses refresh. The option appears on renderers that accept it. A saved Adaptive setting falls back to On when unavailable. |
| Early sprites On / Off | Off is the default. On shows the completed sprite buffer as soon as it is ready for an automatic swap. Ships, bullets and other sprites can appear one field ahead of the scrolling background. Off reproduces the original Saturn layer timing. |
| NVIDIA Reflex Off / On / Boost | On lets the NVIDIA driver schedule frame work. Boost also requests higher GPU clocks and can draw more power. The option appears on supported Windows Direct3D 11 and 12 devices. |

All three platforms poll controls at the point the Saturn game reads them. CPU workers draw separate scanlines of the current frame. The Mac build uses two Metal drawables. On Windows, each measured Reflex frame carries input, simulation, render submission and presentation markers. [NVIDIA Direct3D latency API](https://docs.nvidia.com/nvapi/group__dx.html)

In a paired Stage 1 replay, movement and firing first changed the picture **three fields after input** with Early sprites On and **four fields** with it Off. With Early sprites Off, both responses appear on the same field as on the original disc in Beetle. Early sprites On saves **16.7 ms** in those scenes. Collision, enemy movement and scoring follow the same game code with either setting.

On a private Linux Stage 1 run, 160 injected key transitions took **9.84 ms median** and **16.47 ms at the 95th percentile** to reach the game. On the test workstation RTX 4060 with VSync Off and Reflex Boost, the driver confirmed 360 marked presentations. Its median input-sample-to-GPU-completion time was **4.20 ms** over the latest 64 reports. These measurements end before display scanout and panel response.

To repeat the keyboard-to-game test on Linux, install Xvfb, xauth and python-xlib, then run this command on a private display. Use the same host and build configuration for a comparison.

```sh
xvfb-run -a python3 qa/input_latency.py build/host/TerraDiver "/path/to/game.cue"
```

The frame-response comparison runs on all three platforms with `python3 qa/sprite_response.py build/host/TerraDiver "/path/to/game.cue"`.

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

## What has been verified

- In a cold boot of the Japanese Rev A disc in Beetle Saturn, **1,561 of 1,830 fields** matched every visible RGB pixel. The test covers the publisher, 448-line title, six pilot-selection fields, and **every field from 2,979 through 4,800** in Stage 1. **144,192,597 of 144,370,688 pixels matched (99.8766%)**. The worst field was 3,846 during the bomb effect, with 12,507 of 78,848 pixels different. During a separate check, all 101 consecutive pilot-selection fields from 1,950 through 2,050 matched. The remaining visible differences include the field when a ship banking texture or bomb animation first appears.
- The recompiler now supplies the SH-2 division result registers used by the game's vector math. The VDP1 renderer follows the command list as the Saturn clock advances, allowing uploads to change a texture between two draw commands. Matching the game clock at stage entry reproduces the enemy sequence in the normal-life reference replay.
- A 180,000-field assisted campaign on Windows, macOS and Linux reaches the final battle, ending and ranking. All 31 screenshots match across the three native builds. The eight compiled modules execute. This test holds spare lives at three. The 20 normal-life screenshot checkpoints also match across platforms. Windows and Linux produce identical stereo PCM. Of 7,076,344 channel samples, 25 differ by one unit on macOS.
- In a separate renderer check, the Windows, macOS and Linux VDP2 compositors each reproduced every visible pixel in **55 of 55 sampled fields** across all seven stage overlays and the subsequent attract screens. Each received the completed sprite framebuffer from the reference, then the background video memory, palette and registers just after the last visible line. A 15 × 7 area of the HUD changes between those sampling points in two of the captures. A full independently played campaign can diverge in loading, clock seeds and gameplay. Later-stage gameplay and physical Saturn output remain unverified for pixel parity.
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

For the continuous comparison above, add `--all-fields` to both the capture and the reference commands. Keep the capture directory on a volume with at least 500 MB free. Use `--check-baseline` on the reference command to fail if any field gains even one differing pixel over the recorded build. Every currently exact field has a zero-pixel limit.

To compare the native background and sprite composition across the campaign using captured video memory, build the optional QA executable and run these commands. Recording takes 185,000 Saturn fields and needs about 60 MB for the captured video memory and reference images. Use a separate empty directory for each recording.

```sh
cmake --build build/host --target terra_compare_layers
python3 qa/reference_layers.py record /path/to/mednafen_saturn_libretro.so /path/to/bios "/path/to/game.cue" private/reference-layers
python3 qa/reference_layers.py check build/host/terra_compare_layers private/reference-layers
```

## Compare scoring and boss behavior

The gameplay replay runs each ship from a clean boot through the six combat stages and into the ending. The reference plays the Japanese Rev A disc in Beetle Saturn. Both sides use three spare lives during this campaign. Movement, weapon inputs and bombs go through the controller. The native comparison supplies the clock value read at each stage entry so each side starts that stage with the same random sequence.

On Normal difficulty, both routes matched all 36 stage-end scores. The score matched at the same SH-2 instruction on every one of the 683,475 game updates, including 13 final-stage updates that fell between native refreshes. [Per-stage scores, enemy records and timing results](qa/behavior-results.json)

| Ship | Final score on the standard route | Final score with alternate weapons |
| --- | ---: | ---: |
| S.O.Q.-004 | 3,277,630 | 3,587,170 |
| S.O.Q.-010 | 2,985,150 | 1,728,490 |
| S.O.Q.-025 | 1,487,250 | 2,572,990 |

At the same instruction in both runs, every occupied enemy record matched on 683,364 of 683,475 updates. Enemy positions, damage, destruction counts, player positions, bomb stock, rank and random state matched at every paired refresh. The 111 remaining updates fall into four targeting differences in Stages 3 and 5 on the alternate route. At long diagonals the original angle calculation can overflow and read below its lookup table. Some values left on the Saturn stack differ in the native runtime.

Busy scenes also have different slowdown. Across consecutive updates sampled at refresh on both systems, Beetle Saturn repeated 639 video fields and the native game repeated six. The interval between updates differed 533 times. Timing on physical Saturn hardware remains unverified.

Three separate single-credit runs used the normal life stock. All three ended in Stage 1. Scores, life losses, respawns and enemy records matched on all 10,160 paired updates. The scores at game over were 305,140, 112,820 and 40,760 in the ship order above. At Saturn drive speed the port accounts for the time the SH-2 spends unpacking the ranking graphics. After the last death, S.O.Q.-004 resumed three fields early, S.O.Q.-010 resumed on the same field, and S.O.Q.-025 resumed four fields early. S.O.Q.-004 advanced three additional updates before the credit reset. Fast-drive playback retains accelerated loading for these graphics.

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
