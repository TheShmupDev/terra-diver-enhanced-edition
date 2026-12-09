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

Install the package for your platform and open the launcher. On Windows, you can keep the default install folder or choose a new or empty one.

On **Files**, choose either edition. You only need files for one:

- **Arcade (ST-V):** use **Choose BIOS ZIP** for the Japanese BIOS (`stvbios.zip`) and **Choose Arcade Game ZIP** for the game (`sokyugrt.zip`). Keep them zipped. Choose either one first; a valid second ZIP in the same folder is found automatically.
- **Sega Saturn:** use **Choose Saturn disc folder** and select your extracted Japanese Rev A disc folder with all tracks. No Arcade ROM or BIOS is needed.

After import, **Files** shows what’s ready. Select an edition and press the green **Play** button at the top right, or use the **Play** tab to choose difficulty and **Launch Terra Diver (Arcade)** or **Launch Terra Diver (Saturn)**. In Arcade, insert a coin with **A** on the keyboard or **LB/L1** (left shoulder) on a controller. Use **Enter** or **Start** to begin. Existing custom bindings are kept; you can change **Coin (arcade)** in **Controls**.

For the optional Ōbu ship, go to **Files → Ōbu (optional) → Choose PlayStation disc** and select your Japanese SLPS-01172 ISO, CUE or data BIN. This is not required to play.

The launcher never downloads the original game, BIOS or disc images. If a new version is available, choose **Download and install** at startup or **Later** to stay on your current version. If you defer, use the update banner when ready. **What’s new** shows the short changelog when notes are available. [Latest release notes](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest)

Choose **日本語** under **Language** for Japanese setup, file import and Play navigation. This does not change the separate in-game **Language** setting. Some advanced pages still use English.

## Troubleshooting stutter or crackling audio

1. Start with **Graphics → TV filter → Off**, then try the same stage or screen. Change one setting at a time.
2. **Windows:** under **Graphics → Renderer**, **Auto** keeps the usual renderer, try **OpenGL** if you hear crackles or see stutter, or select **Direct3D 11** to compare. Close and relaunch the game after changing the renderer. Go back to **Auto** if OpenGL doesn’t help.
3. To use a CRT filter, try **Lottes Lite** first, then **Lottes** or **Royale** if performance is smooth. On Windows, both **Direct3D 11** and **OpenGL** can run the filters on the GPU. If your driver does not support a filter, the game falls back to CPU filtering. With a compatible NVIDIA GPU, you can separately try **Graphics → NVIDIA Reflex → On** for input delay; it’s not a general fix for stutter.
4. With a CRT filter on a 4K screen, try **Graphics → Fullscreen resolution → 1920x1080** if it’s listed. **Native** is the default. The list comes from the display you’re using, and an unavailable saved size falls back to Native. You can also change it in **Esc → Graphics → Fullscreen resolution** while playing in fullscreen. This caps the game’s rendering; it does not switch the monitor’s output mode or change the physical signal sent to a CRT.

If the problem persists, [open a GitHub issue](https://github.com/TheShmupDev/terra-diver-enhanced-edition/issues/new) with your game version, edition (ST-V or Saturn), monitor resolution and refresh rate, renderer, CRT setting and stage or screen. [Website troubleshooting guide](https://shmupdev.com/games/terra-diver-enhanced-edition#troubleshooting)

## Optional scoring fixes

Fresh profiles use **Fixed** bomb scoring in both Arcade and Sega Saturn. On the launcher’s **Play** page, choose **Original** to keep the released rules or **Fixed** to restore the intended bomb scoring. Existing choices stay as they are, and Original and Fixed runs rank separately. An active game needs a restart before the setting changes. Arcade’s **Advanced Arcade bomb fixes** allow individual adjustments; Saturn uses the three fixes together.

- **Bomb bonuses.** The seventh bomb earns no bonus. The next six pickups pay 1,000, 2,000, 4,000, 8,000, 16,000 and 32,000 points. The arcade bug skipped every other step.
- **Bonus cap.** Further pickups pay 32,000 each. The original arcade counter could jump to 655,371. Missing a pickup resets the bonus to 1,000. Firing a bomb or losing a life preserves it.
- **Bomb stock.** In the original arcade game, pickups beyond seven only scored points. With the stock fix, they are added to your stock, so you can still fire a tenth bomb even though the display stops at nine.

## Play features

- **Window size.** In **Graphics**, **Window size** offers **Custom** and **1x–10x** for windowed play. Presets that don’t fit the current display are greyed out. This is separate from **Fullscreen resolution**, which controls rendering in fullscreen.

- **Difficulty.** Choose a level from 1–8 on the launcher’s **Play** page, separately for Arcade and Saturn (normal is 4). The top-level Esc menu has Difficulty for the edition you're playing. Choose Restart to apply changes when you're ready to end the current run. Changes made in the original ST-V Game Assignments or Saturn Options appear in the new selector too.

- **ST-V Arcade presentation.** ST-V Arcade uses the Saturn music balance by default unless you’ve saved another mix. It adjusts music volumes in the Arcade ROM; no Saturn disc is needed. Change the mix in **Esc → Sound**. Arcade bullet art is still the default; Saturn bullet graphics require the imported Saturn disc. Restart to apply. Neither option changes the ST-V scoring rules or leaderboard.
- **Audio mix.** In Arcade and Saturn, open **Esc → Sound** to adjust background music, sound effects and pause-menu music independently. Pause-menu music defaults to 75% of its previous level.
- **Language options.** Both editions offer three choices under **Gameplay** in the launcher or **Game settings** in the pause menu. **Japanese** preserves the original Japanese text. **Raizing English** uses Raizing’s original export translation. **Full English** builds on it by translating the Saturn menus and training dossiers, plus the optional Ōbu pilot card. If you change the language during play, select **Restart to apply**.
- **Live rank graph.** The Rank HUD defaults to Both (current rank and graph) at the bottom left. Change the mode or position in the launcher’s **HUD** tab or under **Esc → HUD**. In either **HUD** menu, choose a **Next Extend** position to see the score needed for the next extra life. It cannot share Rank’s position.

  Under **Rank units**, **Percentage** is the default if you haven’t chosen a unit. It displays the raw rank (0–255) on a 0–100 scale, without a percent sign. **Absolute** displays the raw 0–255 value; if you’ve already selected Absolute, it stays selected. `RANK 100` in Percentage and `RANK 255` in Absolute mean the same maximum rank. Only the digits change, not game difficulty or the graph.

  <img src="online/assets/terra-diver-rank-hud.png" width="360" alt="RANK 21 beside the in-game graph showing a brief rise in difficulty.">

- **Hitbox visibility.** Open **HUD → Hitboxes**, turn **Visibility** on and choose **Filled** under **Style** for translucent colors. **F10** toggles the overlay during play. It is off by default and does not change collisions.

  <img src="online/assets/terra-diver-filled-hitboxes.webp" width="480" alt="Filled hitboxes in Arcade Stage 1, with gold enemy areas, cyan shots and violet pickups.">

  <sub>Filled hitboxes in Arcade Stage 1. Capture: ShmupDev. Original game imagery: Raizing/Eighting and the respective rights holders.</sub>

- **Next Extend.** In **HUD → Next Extend**, choose a free position. **EXT** shows the total score needed for your next extra life, not the points left to earn. It is off by default.

  [<img src="online/assets/terra-diver-next-extend-detail.webp" width="216" alt="EXT 3000000 at the bottom right of the Arcade gameplay HUD.">](online/assets/terra-diver-next-extend.webp)

  <sub>Next Extend showing a target of 3,000,000 points. Capture: ShmupDev. Original game imagery: Raizing/Eighting and the respective rights holders.</sub>

- **One-frame input response.** With lag reduction and sprite preview enabled, movement and fire appeared on the next rendered frame in Stage 1 tests on Mac. Controller and display latency add to what you feel.
- **Fast Saturn loading.** On Sega Saturn, enable **Gameplay → Fast Saturn loading** in the launcher to shorten loading screens.
- **Slowdown toggle.** Original slowdown is on by default. In the launcher’s **Gameplay** tab, enable **Prevent arcade slowdown** to keep combat running at one game update per refresh during busy fights.
- **Practise and save states.** Press **F2** to set up a stage or boss and **F3** to retry it. Launching Practise ends your current run. Use **F5** to save your place and **F8** to load it. Each edition and ship variant has 100 slots.
- **Controls and display.** Remap your keyboard or controller, set rapid fire, or play with Lottes Lite, Lottes or Royale CRT filters.
- **Collision overlay.** Turn on **HUD → Hitboxes** in the launcher, or press **F10** during play. **Style** in the **Hitboxes** section lets you choose **Wireframe** (the original thin lines), **Thick outline** or **Filled** (translucent colour). Green marks the player hurtbox, gold enemies, cyan player shots, pink enemy shots, and violet an active item’s collection area. Crosshairs mark point checks. The overlay is off by default and does not change the game simulation.
- **Verified leaderboards.** On the in-game score screen, hold Tab or the right stick button to view internet scores. Open **Esc → Online leaderboard** to compare single-credit scores by edition, difficulty or slowdown. Use **Scoring fixes → Off / On** on the website, in the launcher, or in the game. The Arcade board includes old ST-V and Enhanced scores; different fix combinations keep separate ranks. Choose **Watch** beside a score in the launcher to see the run.

[Leaderboard](https://shmupdev.com/games/terra-diver-enhanced-edition?edition=enhanced#rankings) · [Strategy guides and high-score runs](https://shmupdev.com/games/terra-diver-enhanced-edition#how-to-play) · [Fidelity notes](qa/FIDELITY.md)

## Branches and releases

Use `development` for ongoing work. `main` contains the source for the current stable download. Keep generated QA traces on `development` and local build output in ignored directories.

To publish a version, promote its tested source to `main` with the matching `setup/VERSION` and package checksums in `.github/release.sha256`. The release workflow checks the individual platform packages and launcher update manifest against those checksums before publishing. The new version becomes the latest release. Previously published releases and their download links stay available.
