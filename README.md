<p align="center"><img src="online/assets/terra-diver-logo.png" width="320" alt="Terra Diver Enhanced Edition"></p>

# Terra Diver Enhanced Edition

Terra Diver Enhanced Edition is a native PC port and recompilation of Terra Diver (Soukyugurentai) for Sega ST-V arcade and Sega Saturn. It runs on Windows x64, Apple Silicon Macs (macOS 13+) and Ubuntu 24.04 x64 or compatible Linux systems.

**[Download for my computer](https://shmupdev.com/games/terra-diver-enhanced-edition#setup)** · [Setup guide and FAQ](https://shmupdev.com/games/terra-diver-enhanced-edition#faq) · [日本語ガイド](https://shmupdev.com/ja/terra-diver/)

| Platform | Direct download |
| --- | --- |
| Windows x64 | [Windows installer (.exe)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Windows-x64.exe) |
| macOS 13 or later, Apple Silicon | [Mac disk image (.dmg)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Mac-Apple-Silicon.dmg) |
| Linux x64, Ubuntu 24.04 or compatible | [Debian package (.deb)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Linux-x64.deb) · [Portable archive (.tar.gz)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Linux-x64.tar.gz) |

![A player ship fires at a broad-winged enemy aircraft in Terra Diver.](online/assets/terra-diver.webp)

## Timing and scoring accuracy

- **Arcade (ST-V):** Three complete runs with original scoring matched the cartridge's scoring awards, stage exits and credits timing. Some pictures still differ.
- **Sega Saturn:** Three Stage 1 credits matched the disc's scores and gameplay timing. Longer tests still show timing or scoring differences.
- Optional bomb scoring fixes deliberately change the original rules. [Test results and recordings](qa/FIDELITY.md#at-a-glance)

## Getting started

Install the package for your platform and open the launcher. On **Files**, use your own game files:

- **Arcade (ST-V):** choose **Import Arcade ROM and BIOS**. Select `sokyugrt.zip` and `stvbios.zip` (Japanese BIOS), or choose a folder containing both. Keep them zipped.
- **Sega Saturn:** choose **Choose Saturn or ROM folder** and select your extracted Japanese Rev A disc folder with all tracks.
- **Optional Ōbu ship:** choose **Import optional PS1 disc for Obu** and select your Japanese SLPS-01172 ISO, CUE or data BIN.

You only need the files for the edition you want to play. After setup, select **Play Arcade (ST-V)** or **Play Sega Saturn**. In Arcade, press **A** to insert a coin and **Enter** to start.

The launcher never downloads the original game, BIOS or disc images. If a new version is available, choose **Download and install** at startup or **Later** to stay on your current version. If you defer, use the update banner when ready. **What’s new** shows the short changelog when notes are available. [Latest release notes](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest)

Choose **日本語** under **Launcher language** for Japanese setup, file import and Play navigation. This does not change the separate in-game **Language** setting. Some advanced pages still use English.

## Troubleshooting stutter or crackling audio

1. Start with **Graphics → TV filter → Off**, then try the same stage or screen. Change one setting at a time.
2. **Windows:** under **Graphics → Renderer**, **Auto** keeps the usual renderer, **Direct3D 11** supports GPU CRT filters, and **OpenGL** is worth trying if you hear crackles or see stutter. Close and relaunch the game after changing the renderer. Go back to **Auto** if OpenGL doesn’t help.
3. To use a CRT filter, try **Lottes Lite** first, then **Lottes** or **Royale** if performance is smooth. On Windows, use **Direct3D 11** for GPU-accelerated CRT filters on supported hardware. With a compatible NVIDIA GPU, you can separately try **Graphics → NVIDIA Reflex → On** for input delay; it’s not a general fix for stutter.
4. **Windows and Mac:** with a CRT filter on a 4K screen, try **Graphics → Output resolution → 1080p**, then relaunch the game. **Native** is the default. **1080p** caps the game’s internal rendering, not the desktop or monitor mode, and typically makes little difference with the filter off.

If the problem persists, [open a GitHub issue](https://github.com/TheShmupDev/terra-diver-enhanced-edition/issues/new) with your game version, edition (ST-V or Saturn), monitor resolution and refresh rate, renderer, CRT setting and stage or screen. [Website troubleshooting guide](https://shmupdev.com/games/terra-diver-enhanced-edition#troubleshooting)

## Optional scoring fixes

Arcade and Sega Saturn default to their original scoring. On the launcher’s **Play** page, enable **Scoring fixes** to apply the bomb fixes. An active game needs a restart before the setting changes. Arcade’s **Advanced Arcade bomb fixes** allow individual adjustments; Saturn uses the three fixes together.

- **Bomb bonuses.** The seventh bomb earns no bonus. The next six pickups pay 1,000, 2,000, 4,000, 8,000, 16,000 and 32,000 points. The arcade bug skipped every other step.
- **Bonus cap.** Further pickups pay 32,000 each. The original arcade counter could jump to 655,371. Missing a pickup resets the bonus to 1,000. Firing a bomb or losing a life preserves it.
- **Bomb stock.** In the original arcade game, pickups beyond seven only scored points. With the stock fix, they are added to your stock, so you can still fire a tenth bomb even though the display stops at nine.

## Play features

- **Difficulty.** Choose a level from 1–8 below Scoring fixes in the launcher, separately for Arcade and Saturn (normal is 4). The top-level Esc menu has Difficulty for the edition you're playing. Choose Restart to apply changes when you're ready to end the current run. Changes made in the original ST-V Game Assignments or Saturn Options appear in the new selector too.

- **ST-V Arcade presentation.** ST-V Arcade defaults to its original music mix and bullet art. Choose the Saturn mix in **Esc → Sound**, or Saturn bullet graphics in **Esc → Game settings** after importing the Saturn disc. Restart to apply. Neither option changes the ST-V scoring rules or leaderboard.
- **Audio mix.** In Arcade and Saturn, open **Esc → Sound** to adjust background music, sound effects and pause-menu music independently. Pause-menu music defaults to 75% of its previous level.
- **Language options.** Both editions offer three choices in **Game settings**. **Japanese** preserves the original Japanese text. **Raizing English** uses Raizing’s original export translation. **Full English** builds on it by translating the Saturn menus and training dossiers, plus the optional Ōbu pilot card. If you change the language during play, select **Restart to apply**.
- **Live rank graph.** The Rank HUD defaults to Both (current rank and graph) at the bottom left. Change the mode or position in the launcher’s **HUD** tab or under **Esc → HUD**. Turn on **Next extend** in either HUD menu to see the score needed for the next extra life.

  <img src="online/assets/terra-diver-rank-hud.png" width="360" alt="RANK 21 beside the in-game graph showing a brief rise in difficulty.">

- **One-frame input response.** With lag reduction and sprite preview enabled, movement and fire appeared on the next rendered frame in Stage 1 tests on Mac. Controller and display latency add to what you feel.
- **Fast Saturn loading.** On Sega Saturn, enable **Game settings → Fast Saturn loading** to shorten loading screens.
- **Slowdown toggle.** Original slowdown is on by default. In the launcher’s **Game settings**, enable **Prevent arcade slowdown** to keep combat running at one game update per refresh during busy fights.
- **Practise and save states.** Press **F2** to set up a stage or boss and **F3** to retry it. Launching Practise ends your current run. Use **F5** to save your place and **F8** to load it. Each edition and ship variant has 100 slots.
- **Controls and display.** Remap your keyboard or controller, set rapid fire, or play with Lottes Lite, Lottes or Royale CRT filters.
- **Collision overlay.** Press **F10**, or use **Esc → HUD → Hitboxes / Hurtboxes**, to inspect collision shapes mid-run on Arcade and Saturn. Green is the player hurtbox, gold is an enemy, cyan is player fire and pink is enemy fire. Crosshairs mark point checks. Off by default; it does not change the game simulation.
- **Verified leaderboards.** On the in-game score screen, hold Tab or the right stick button to view internet scores. Open **Esc → Online leaderboard** to compare single-credit scores by edition, difficulty or slowdown. Use **Scoring fixes → Off / On** on the website, in the launcher, or in the game. The Arcade board includes old ST-V and Enhanced scores; different fix combinations keep separate ranks. Choose **Watch** beside a score in the launcher to see the run.

[Leaderboard](https://shmupdev.com/games/terra-diver-enhanced-edition?edition=enhanced#rankings) · [Strategy guides and high-score runs](https://shmupdev.com/games/terra-diver-enhanced-edition#how-to-play) · [Fidelity notes](qa/FIDELITY.md)

## Branches and releases

Use `development` for ongoing work. `main` contains the source for the current stable download. Keep generated QA traces on `development` and local build output in ignored directories.

To publish a version, promote its tested source to `main` with the matching `setup/VERSION` and package checksums in `.github/release.sha256`. The release workflow checks the individual platform packages and launcher update manifest against those checksums before publishing. After verifying the replacement, the workflow retires the previous public listing and keeps its version tag.
