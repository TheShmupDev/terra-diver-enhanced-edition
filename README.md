# Terra Diver / 蒼穹紅蓮隊

Play *Soukyugurentai*, the Japanese release of Terra Diver, natively on Windows x64, Apple Silicon Macs and Linux x64. The ShmupDev launcher includes both the Sega Saturn and ST-V arcade editions.

[Download the playtest kit](https://shmupdev.com/downloads/Terra-Diver-Playtest-Kit.zip) · [GitHub release](https://github.com/TheShmupDev/terra-diver-recomp/releases/tag/playtest-2026-12-01) · [Terra Diver FAQ](https://shmupdev.com/games/terra-diver#faq) · [ShmupDev home](https://shmupdev.com/)

![A player ship fires at a broad-winged enemy aircraft in Terra Diver.](online/assets/terra-diver.webp)

## Getting started

1. Unzip the playtest kit. On Windows, run the launcher’s `.exe`. On macOS 13 or later, open the `.dmg` and drag **Terra Diver Playtest** to Applications. On Ubuntu 24.04 or a compatible distribution, install the `.deb` or extract the `.tar.gz`.
2. On the **Files** tab, choose **Download both editions**, download one edition, or import your own files.
3. Choose **Play Saturn** or **Play ST-V Arcade**. In the arcade edition, press **A** to insert a coin, then **Enter** to start.

## Our recomp ethos

- **Arcade and console accuracy.** Preserve each edition’s timing, including the slowdown you feel during busy fights. [Fidelity notes](qa/FIDELITY.md)
- **Responsive controls.** Reduce the delay between pressing a button and seeing your ship move or fire.
- **Practise and save states.** Retry a difficult stage or boss, then return to your run. Each edition and ship variant has 100 save slots.
- **Controls and display.** Remap your keyboard or controller, set up rapid fire and choose a Lottes or Royale CRT filter.
- **Visible rank graphs.** Turn on the live graph in **Picture** settings to see how the game’s hidden difficulty changes as you play.
- **Verifiable scores.** Download the replay beside any public leaderboard score to watch the run. [Terra Diver leaderboard](https://shmupdev.com/games/terra-diver#rankings)

<img src="online/assets/terra-diver-rank-hud.png" width="360" alt="The Terra Diver HUD shows RANK 21 beside its live difficulty graph.">

## Game speed and restarting

Open **Esc → No slowdown** to run combat at one game update per video refresh during busy fights. Both editions share the setting. It starts off so each edition keeps its original slowdown. Replays use the timing selected when recording began.

Choose **Restart game** in the same menu to boot the current edition again, or choose **Play ST-V Arcade** or **Play Sega Saturn** to switch to the other installed edition. The game finishes writing save data and any active replay recording before the next game starts.

## Picture settings and the bonus ship

Both editions enable **Reduce sprite lag** and **Preview combat sprites** by default. In the pause menu under **Picture**, you can turn preview off while keeping lag reduction on. With preview enabled, a ship can start moving before its banking animation changes.

In **Video options → Picture size**, **4:3 Fit** gives the largest 4:3 picture. **4:3 Integer** keeps that shape and uses a whole number of display rows per source scanline. **Square Pixels** scales the native pixel grid in whole steps. If the window is too small for 1×, the picture shrinks to fit.

Both editions save high scores. Choose Japanese or English on the launcher’s **Play** tab or under **Language (restart required)** in the Esc menu. Restart the game to apply a change. English enables the cartridge’s export text on ST-V and translates the Saturn Options screen. When you load an ST-V slot saved in another language, a briefing already on screen finishes in its saved language. If you installed Ōbu, open **Esc → Experimental**, enable **Fourth ship (Obu)** and cycle past the third pilot. Each edition remembers its own setting. The launcher’s **Experimental** tab lets you download or import Ōbu and enable it per edition.

## In-game leaderboards

Enable **Show in game** on the launcher’s **Experimental** tab, or **Online leaderboards** under **Esc → Experimental**. After initials entry and during attract mode, the ranking screen then alternates between local high scores and the top ten verified Internet runs. Press **Tab** or click the controller’s **right stick** to switch manually. On the Internet board, **F3 / left shoulder** cycles editions and **F4 / right shoulder** cycles ships. Both filters start on All. If the service is offline, local scores remain available.

## Replays

Open **Replays** in the playtest launcher and choose **Record Saturn** or **Record ST-V Arcade**. Quit through the pause menu or close the game window to save the recording. Select a run and choose **Export replay** to share its `.tdr` file. To watch one, choose **Import replay** or drop the file onto the Replays page, then choose **Play replay**.

Replay and score uploads are off by default. To share a run, enable **Allow replay uploads** on **Experimental**, then select a recording on **Replays** and choose **Share & copy link**. Paste the link into a message, or use **Import copied link** in another launcher. The recipient can also download the original file in a browser. Uploads become downloadable after the verifier plays the entire replay. For a public score, also enable **Allow score uploads** on **Experimental** and select **Include my score on the leaderboard** when sharing. Keep the suggested pilot name or edit it. The launcher remembers your pilot name. You can also upload files exported by older launchers. [Share a replay](https://shmupdev.com/share)

Recordings start from fresh game memory and a fixed clock. Your normal scores stay in your regular save. The file stores both players’ controls, the edition, Ōbu selection, language and lag setting. Playback uses your locally installed game files and ends at the recorded duration. One recording can hold up to six hours.

With a source build, use `python3 port.py play saturn -- --record-replay run.tdr` to record and `python3 port.py play saturn -- --play-replay run.tdr` to watch. Use the same edition for both commands (`saturn`, `stv`, `saturn-oubu` or `stv-oubu`).

## Save states and practise

From the title screen or during a run, open **Esc → Practise**, press **F2**, or click the **right stick**. Choose your ship and stage **1–6** and set **Start at** to **Stage start** or **Boss**. Select your starting rank **0–255**, shot power **0–5**, bombs **0–7** and lives **1–10** (including the current ship). Choose **Start selected stage** or **Start selected boss**.

**After section** defaults to **Repeat**. Clearing the stage or reaching game over restarts your chosen stage, boss or **Practise from here** point with its original loadout. Choose **Continue** to play through subsequent stages and the ending with your remaining resources. You can change this setting during an attempt. Open **Practise** again to retry manually, change stages or return to your original run. You can rebind **Practise setup** in **Controls**.

Press **Esc** or the controller’s **Back** button to pause. During a stage, open **Save states**.

- Select a slot from **0–99**. Left and right move one slot. Page Up and Page Down, or the controller shoulders, move ten. The game remembers your selection. **Load selected slot** resumes that point, including after you quit and reopen the game. Each edition and Ōbu variant has its own slots.
- During play, **F5** saves, **F8** loads, and **F6 / F7** select the previous or next slot. Open **Controls** in the pause menu or setup to change these keys or assign controller buttons.

Practise attempts leave your regular high scores intact. After loading a slot, scores stay in memory until you quit. Relaunch for a fresh scoring run.

## How it runs natively

The build tools translate the game code from the Saturn disc or ST-V cartridge into C++, then compile it into a program your computer runs directly. The port handles graphics, sound and controls.
