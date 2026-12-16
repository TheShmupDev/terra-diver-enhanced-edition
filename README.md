<p align="center"><img src="online/assets/terra-diver-logo.png" width="320" alt="Terra Diver Enhanced Edition"></p>

# Terra Diver Enhanced Edition

An unofficial native port of Terra Diver (蒼穹紅蓮隊 / Soukyugurentai) for Sega ST-V Arcade and Sega Saturn.

**[Download for my computer](https://shmupdev.com/games/terra-diver-enhanced-edition#setup)** · [Setup guide and FAQ](https://shmupdev.com/games/terra-diver-enhanced-edition#faq) · [日本語ガイド](https://shmupdev.com/ja/terra-diver/)

| Platform | Direct download |
| --- | --- |
| Windows x64 | [Windows installer (.exe)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Windows-x64.exe) |
| macOS 13+, Apple Silicon | [Mac disk image (.dmg)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Mac-Apple-Silicon.dmg) |
| Ubuntu 24.04 x64 or compatible Linux | [Debian package (.deb)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Linux-x64.deb) · [Portable archive (.tar.gz)](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest/download/Terra-Diver-Enhanced-Edition-Linux-x64.tar.gz) |

![A player ship fires at a broad-winged enemy aircraft in Terra Diver.](online/assets/terra-diver.webp)

## Timing and scoring accuracy

- **Arcade (ST-V):** Whole-run comparisons on Original matched scoring awards and key timing, but some visuals still differ.
- **Sega Saturn:** Some comparisons matched the original scoring and gameplay timing, but differences remain in longer runs.
- Fixed bomb scoring deliberately changes the original rules. [Test results and recordings](qa/FIDELITY.md#at-a-glance)

## Getting started

Install and open the launcher. On Windows, keep the default **Games** folder or choose an empty one. Game files aren't included or downloaded. In **Files**, set up either edition:

- **Arcade (ST-V):** Use **Choose BIOS ZIP** for the Japanese `stvbios.zip` and **Choose Arcade Game ZIP** for `sokyugrt.zip`. Keep them zipped. A valid matching ZIP in the same folder is found automatically.
- **Sega Saturn:** Use **Choose Saturn disc folder** for your extracted Japanese Rev A disc with all tracks. You don't need Arcade files.
- **Optional Ōbu ship:** Use **Choose PlayStation disc** for your Japanese SLPS-01172 ISO, CUE or data BIN. It isn't needed to play.

Select your edition and press the **Play** button. Set **Difficulty** on **Game**. Choose **Bomb scoring bugs** and **Slowdown** on **Play**. Arcade defaults to level 4; Saturn defaults to level 5, which matches Arcade level 4. Saved difficulty choices stay in place. In Arcade, press **A** or **LB/L1** for a coin, then **Enter** or **Start**.

**Language → 日本語** changes the launcher, not the game. Some advanced screens remain in English. In the game, choose **Japanese**, **Raizing English** or **Full English** separately.

**Updating?** Choose **Download and install** or **Later**. **What's new** opens the notes for that update. [Latest release notes](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/latest).

## Troubleshooting stutter or crackling audio

If sound crackles or cuts out, change **Sound buffering** from **Normal** (the default) to **High**. You’ll find it under **Sound** in the launcher or **Esc → Options → Sound** in the game. Higher buffering may slightly delay sound effects. In-game changes take effect when you resume.

If the FPS counter turns red, your system isn’t keeping up with the game’s normal pace. Original slowdown can lower the number without turning it red.

1. Set **Graphics → TV filter → Off** and retry the same section.
2. On Windows, try **Graphics → Renderer → OpenGL** and relaunch. Switch back to **Auto** if it doesn't help.
3. CRT filters run from lightest to heaviest on our Windows test system. Choose **Lottes Lite**, **Lottes**, **PVM** or **Royale**. PVM pairs crisp scanlines with a subtle RGB grille. Direct3D 11 and OpenGL can run filters on the GPU on Windows; unsupported filters fall back to the CPU. NVIDIA Reflex can reduce input delay, but isn't a stutter fix.
4. On a 4K screen in Borderless or Fullscreen, try **Graphics → Fullscreen resolution → 1920x1080** if listed. **Native** is the default and fallback. This changes the game's rendering, not the monitor signal.

[Website troubleshooting guide](https://shmupdev.com/games/terra-diver-enhanced-edition#troubleshooting) · [Report a problem on GitHub](https://github.com/TheShmupDev/terra-diver-enhanced-edition/issues/new)

## Optional scoring fixes

In **Play → Bomb scoring bugs**, choose **Original** for the released Arcade/Saturn rules or **Fixed** for all three changes below. Original is the default for fresh profiles. Existing choices and replay rules stay unchanged. Original and Fixed rank separately. Restart after changing the setting.

- **Bomb bonuses.** The seventh bomb earns no bonus. The next six pay 1,000, 2,000, 4,000, 8,000, 16,000 and 32,000 points. The Arcade bug skipped every other step.
- **Bonus cap.** Further pickups pay 32,000 each. The Arcade counter could jump to 655,371. Missing a pickup resets the bonus to 1,000; firing a bomb or losing a life preserves it.
- **Bomb stock.** Pickups beyond seven add to your stock, not just your score. You can still fire a tenth bomb even though the display stops at nine.

Raizing programmer Yuichi Toyama regretted the Arcade scoring bug. Fixed is this project's interpretation, not an official patch. [Developer interview (English translation)](https://shmuplations.com/raizing/)

## Play features

- **Pause menus.** Press **Esc** to pause. Use **↑ / ↓** to move, **← / →** to change a setting, **Enter** to select and **Esc** to go back or resume. On a controller, press **Back / Select** to pause. Tap the D-pad or tilt the left stick to move one item. Hold to keep scrolling. Controller input hides the mouse pointer until you move the mouse.

- **Rank.** The current rank and graph appear at bottom left by default. In **HUD**, **Absolute** is the default for new or unset profiles and shows the raw rank from **0–255**. **Percentage** rounds the same rank to a whole number from **0–100**, with no percent sign. For example, raw ranks 127 and 128 both display as 50, so Absolute shows finer changes. This is a percentage of the rank scale, not of game difficulty. Only the number changes, not gameplay or the graph. Existing choices stay set.

  <img src="online/assets/terra-diver-rank-hud.png" width="360" alt="RANK 21 beside the in-game graph showing a brief rise in difficulty.">

- **Hitbox visibility.** In **HUD → Hitboxes**, turn **Visibility** on and choose **Wireframe**, **Thick outline** or **Filled**. **F10** toggles the overlay. It is off by default and does not change collisions.

  [<img src="online/assets/terra-diver-saturn-crt-hud.webp" width="480" height="360" alt="Saturn Stage 1 with filled hitboxes, Rank 16 at bottom left and rose point labels above tanks.">](online/assets/terra-diver-saturn-crt-hud.webp)

  <sub>Saturn Stage 1 in version 0.4.42 with Filled Hitboxes, Rank and enemy points, captured with Lottes Lite. Capture: ShmupDev. Original game imagery: Raizing/Eighting and the respective rights holders.</sub>

- **FPS counter.** In **HUD**, choose a position to see gameplay updates per second inside the picture, independent of display refresh. Off by default.
- **HUD positions.** Rank, Next Extend and FPS can use Bottom center when it’s free. Credits starts there; move or hide it to free the spot. Turning P2 prompt Off frees Top right when it isn’t needed for Player 2.
- **Point Display.** In **HUD → Point Display**, show supported enemies’ base points, points earned on defeat, or how many points a bomb is worth right now. Living enemy points are steel blue and stay apart where there’s room. Defeat points are teal and briefly brighten before fading; a verified multiplier can appear in text, for example `+5k (×1/2)`. Bomb points are lime green. Point labels use exact k notation starting at 500, for example `0.5k`. An enemy defeated just off-screen can show its award at the edge of the playfield. The three options are off by default; zero and unknown values are hidden.
- **Show Lock-On Points.** Optional mint diamonds mark targets you can lock onto in Arcade and Saturn, including individual boss parts. The original radar shows acquired locks.

- **Next Extend.** In **HUD → Next Extend**, choose a position that Rank isn't using. **EXT** shows the total score needed for your next extra life, not the points left. It is off by default.

  [<img src="online/assets/terra-diver-next-extend-detail.webp" width="216" alt="EXT 3000000 at the bottom right of the Arcade gameplay HUD.">](online/assets/terra-diver-next-extend.webp)

  <sub>Next Extend showing a target of 3,000,000 points. Capture: ShmupDev. Original game imagery: Raizing/Eighting and the respective rights holders.</sub>

- **Practise.** Choose **Practise** in the launcher or press **Esc → Practise** or **F2** in game. Choosing a stage or boss sets the starting rank to an estimate from a 4,290,670-point clear. You can adjust it from 0 to 255, then choose your ship, shot power, lives and bombs. The launcher remembers your last setup. Practise runs are unranked.
- **Retry or continue.** **Repeat** restarts the section after a clear or game over. Switch **Esc → After clear** to **Continue** to play on with your remaining lives and bombs. Use **F3** or **Esc → Retry** to try again at any time.
- **Record replay.** On **Play**, select the red circle below the Play button to turn **Record replay** on or off. A filled circle means recording is on. Recording is required for replay uploads. Recording defaults on with a pilot or leaderboard profile. Your choice is remembered. With sharing off, recordings stay local. Turning off recording also prevents score submission for that run.
- **Save states.** Open **Esc** to save, choose a slot or load. **F5** saves even during a live recording. Turn off recording before launching or start Practise to load with **F8**. In Practise, use **F3** to retry from the loaded point.
- **Options.** Open **Esc → Options** for Gameplay, Graphics, Sound and HUD. Change **Difficulty** under **Gameplay**. New profiles use **Slowdown → None**. To restore the original combat slowdown for the next launch, choose **Original** on the launcher’s **Play** tab or in **Options → Gameplay**. **Reduce input delay** helps movement and firing show up sooner. Your controller and display still affect response time.
- **Arcade and Saturn options.** Arcade defaults to the Saturn music balance without needing the disc. Saturn bullet art does require a Saturn import. Saturn also has optional fast loading.
- **Display.** Choose **Custom** or a **1x–10x** window size where it fits. In Borderless or Fullscreen, use **Fullscreen resolution** instead.

## Leaderboards and replays

Browse without an account. Each pilot has one best eligible score per rule set within the selected filters, across Arcade and Saturn. Browse **Original** by default or select **Fixed** to compare. Standard difficulty matches Arcade 4 with Saturn 5. In the launcher, choose **Watch** beside a verified run. In game, open **Esc → Online Leaderboards** and choose **View Replay** when available. Confirm before ending your current run. Record your own runs from **Replays**.

In **Leaderboards → Pilot**, enter a name and choose **Create**. Sharing scores and replays is optional and applies only to future eligible runs. No browser or passkey is needed. Your pilot is tied to this launcher profile. **Change pilot name** keeps the same pilot and scores. You can turn sharing off at any time.

[Leaderboard](https://shmupdev.com/games/terra-diver-enhanced-edition?edition=enhanced#rankings) · [Strategy guides and high-score runs](https://shmupdev.com/games/terra-diver-enhanced-edition#how-to-play) · [Fidelity notes](qa/FIDELITY.md)

## Branches and releases

`development` is for ongoing work; `main` is the current stable source. Releases use matching `setup/VERSION` and `.github/release.sha256` checksums. [Previous releases and downloads](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases)
