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

For the lowest latency on test workstation, use **VSync Off**, **Early sprites On** and **NVIDIA Reflex Boost**. These are the defaults on its RTX 4060. Open the pause menu with **Esc** or the controller’s **Back / Guide** button. Use left and right to change a setting. It takes effect immediately and is saved for the next launch.

| Setting | What it does |
| --- | --- |
| VSync Off | Requests immediate presentation. The display may tear, and a desktop compositor can still affect timing. |
| VSync On | Synchronizes presentation with the display to prevent tearing. The game keeps its original speed on high-refresh displays. |
| VSync Adaptive | Synchronizes while rendering keeps up and allows tearing when a frame misses refresh. The option appears on renderers that accept it. A saved Adaptive setting falls back to On when unavailable. |
| Early sprites On / Off | On shows the completed sprite buffer as soon as it is ready for an automatic swap. Ships, bullets and other sprites can appear one field ahead of the scrolling background. Off reproduces the original Saturn layer timing. |
| NVIDIA Reflex Off / On / Boost | On lets the NVIDIA driver schedule frame work. Boost also requests higher GPU clocks and can draw more power. The option appears on supported Windows Direct3D 11 and 12 devices. |

All three platforms poll controls at the point the Saturn game reads them. CPU workers draw separate scanlines of the current frame. The Mac build uses two Metal drawables. On Windows, each measured Reflex frame carries input, simulation, render submission and presentation markers. [NVIDIA Direct3D latency API](https://docs.nvidia.com/nvapi/group__dx.html)

In a paired Stage 1 replay, movement and firing first changed the picture **three fields after input** with Early sprites On and **four fields** with it Off. That saves **16.7 ms** in those scenes. Collision, enemy movement and scoring follow the same game code with either setting.

In a Stage 1 Linux comparison, 160 injected key transitions took **18.15 ms median** to reach the game in the previous executable and **10.34 ms** in the shipped build. The 95th percentile fell from **27.61 to 16.64 ms**. On test workstation, the RTX 4060 reported run medians of **3.99 to 5.89 ms from the game’s input sample to GPU completion** with Boost and VSync Off. Timings overlapped across the three Reflex modes. The two tests cover different intervals. Physical controller, display scanout and panel response require a hardware measurement.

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

Preparation checks the layout and SHA-1 of every BIN against `disc-rev-a.json`. The supported disc identifies itself as `T-10616G V2.000`. Keep the CUE and its BIN files together. The first build generates the game code and writes the executable to `build/host/TerraDiver` (or `TerraDiver.exe` on Windows). It opens the registered disc automatically. You can pass `--cue "/path/to/disc.cue"` to choose another copy of the same revision. If SDL3 is installed outside CMake's search path, append `-- -DSDL3_DIR=/path/to/lib/cmake/SDL3` to the build command.

`tools/package.py` creates the application or portable folder from a built executable and its matching SDL3 shared library. Run it on macOS when creating the signed Mac app. For example, on Linux:

```sh
python3 tools/package.py linux build/host/TerraDiver build/host/lib/libSDL3.so.0 dist/TerraDiver-linux-x86_64 --with-disc
```

Without `--with-disc`, the package uses the absolute path of the imported disc on that machine. Disc images, any reference BIOS, generated game C++, compiled executables and test captures stay outside version control. The repository contains the importer, revision fingerprints, game-specific source and checks. The packages include the runtime and SDL3 notices. The Windows package also includes the NVIDIA NVAPI license.

## What has been verified

- A normal-life replay boots, selects a pilot and flies Stage 1. Eight screenshot checkpoints use original sprite timing for comparison with the reference captures. The test also checks 44.1 kHz stereo audio. The Windows and Linux PCM match exactly. Of more than seven million interleaved samples, 36 differ by one unit on macOS.
- A 180,000-VBlank replay exercises all eight compiled modules, reaches the final battle, ending and ranking, and collects 31 screenshots. All 31 captures matched across the three operating systems with Early sprites On. All 31 also matched across systems with original sprite timing. The test holds the spare-life counter at three so scripted movement can finish the route. Normal launches use the game's original lives.
- All three pilots reached an ending on macOS. Two-player join and combat were checked in Stage 1. The options and training screens, a normal continue and battery-save persistence across cold boots were also checked.
- Against the original disc in Beetle Saturn, the publisher screen and title match pixel for pixel. The VDP2 bitmap rotation layer restores the opening mist, and line scrolling reproduces the pilot-selection artwork more closely. During active play, sampled scores and some visual effects still diverge from the reference. Physical controller, speaker and display timing checks remain open.

Run the repeatable checks from the repository root, substituting the paths for the host:

```sh
python3 qa/check.py build/host/TerraDiver "/path/to/game.cue" --out private/stage1-check
python3 qa/campaign.py build/host/TerraDiver "/path/to/game.cue" private/campaign-check
```

For the original-versus-native comparison, install Pillow and supply a Beetle Saturn libretro core and a directory containing your Japanese `sega_101.bin`. The verified reference core was built from revision `7126d65b83b65b4316736434ecca2f5ff4f1a3dd`. The comparison creates fresh temporary save memory and sets the clock. [Beetle Saturn reference source](https://github.com/libretro/beetle-saturn-libretro/tree/7126d65b83b65b4316736434ecca2f5ff4f1a3dd)

```sh
python3 qa/reference.py /path/to/mednafen_saturn_libretro.so /path/to/bios "/path/to/game.cue" private/stage1-check
```

The original implementation milestones and reference criteria are in the [porting plan](PORTING_PLAN.md).
