# Terra Diver / 蒼穹紅蓮隊

Play *Soukyugurentai*, the Japanese release of Terra Diver, natively on Windows x64, Apple Silicon Macs and Linux x64. The ShmupDev launcher includes both the Sega Saturn and ST-V arcade editions.

[Download the playtest kit](https://shmupdev.com/downloads/Terra-Diver-Playtest-Kit.zip?v=leaderboards-2db96d1) · [GitHub release](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/tag/playtest-2026-12-01) · [Terra Diver FAQ](https://shmupdev.com/games/terra-diver-enhanced-edition#faq) · [ShmupDev home](https://shmupdev.com/)

![A player ship fires at a broad-winged enemy aircraft in Terra Diver.](online/assets/terra-diver.webp)

## Getting started

1. Unzip the playtest kit. On Windows, run the launcher’s `.exe`. On macOS 13 or later, open the `.dmg` and drag **Terra Diver Playtest** to Applications. On Ubuntu 24.04 or a compatible distribution, install the `.deb` or extract the `.tar.gz`.
2. On the **Files** tab, choose **Download both editions**, download one edition, or import your own files.
3. Choose **Play Enhanced Edition** (selected by default when installed), **Play ST-V Arcade**, or **Play Saturn**. In ST-V and Enhanced, click the **left stick (L3)** to insert a coin, then press **Start / Menu** to play. On the keyboard, use **A** for Coin and **Enter** for Start. The cabinet operator controls are keyboard-only (**Q** for Test and **W** for Service).

## Enhanced Edition (source build)

Open **Play Terra Diver.command** and select **Enhanced Edition**, or run `python3 port.py play enhanced`. With the PlayStation ship imported, cycle past the third pilot to select Ōbu.

### Why start from the Japanese arcade version?

Programmer Yuichi Toyama wanted scores to reflect how efficiently a pilot destroyed enemies. He singled out the enormous arcade bomb bonus as a mistake he regretted. Raizing fixed arcade bugs for the Saturn port, he recalled, but that version had hardware problems of its own. He left the choice to players. [2010 Raizing developer interview](https://shmuplations.com/raizing/)

Enhanced is our closest match to that scoring goal. It corrects the bomb awards on the Japanese ST-V cartridge, keeping the arcade default difficulty and explosion sounds. The Saturn port starts one difficulty step lower, slows down more in busy scenes and drops some explosion sounds, particularly at the second boss, Shinsen. [Shmups Wiki version comparison](https://shmups.wiki/library/Soukyugurentai)

### What happens after the seventh bomb?

The pickup that takes you from six bombs to seven gives no bonus. The next pickup is worth 1,000 points. From there, three independent fixes govern the score and the bombs you can actually fire.

| Switch | Original Japanese arcade behaviour | Enhanced behaviour |
| --- | --- | --- |
| Advance bomb bonuses one step per pickup | The counter advances twice. Consecutive awards jump from 1,000 to 4,000 to 16,000 and then 655,371. | Each pickup advances one tier. The full sequence is 1,000 → 2,000 → 4,000 → 8,000 → 16,000 → 32,000 with the cap enabled. |
| Cap bomb bonuses at 32,000 points | The counter can go one entry past the six bonuses. The game reads the next table’s data as a score and awards 655,371 points. | The counter stops on the sixth entry. Further qualifying pickups each pay 32,000. |
| Stockpile bombs beyond seven | Extra pickups score points, but the player can only hold seven bombs. | Extra pickups also add usable bombs. The HUD shows up to nine. Collect a tenth and fire once, and the HUD still shows nine because you spent the reserve first. |

Let a bomb pickup leave the screen and the next qualifying pickup starts again at 1,000. Firing a bomb or losing a life preserves the bonus tier. All three fixes are on by default. Change them separately under **Esc → Bug fixes**, then choose **Restart to apply changes** when you’re ready for a new run. [Bomb mechanics documented by trap15](https://shmups.wiki/library/Soukyugurentai) · [Pickup regression test](qa/enhanced_bombs.py)

**Esc → Enhancements** offers **Saturn soundtrack mix** and **Saturn bullet graphics** independently. The music option uses the Saturn volume levels for the 20 shared game cues. The graphics option reads projectile art from the imported Japanese Rev A disc. The 16 common enemy-bullet frames match the ST-V art pixel for pixel on the media tested. Both options default to ST-V. After changing the soundtrack or bullet graphics, choose **Restart to apply changes** in **Enhancements** or **Bug fixes**.

**Esc → No slowdown** has its own Enhanced setting. Choose the game text under **Language**. **Practise** offers all six stages and bosses, ship selection, rank, shot power, lives and retries. With extended stock enabled you can start with up to 99 bombs. Enhanced has separate local scores and save slots. To load a slot, use the bomb and media settings it was saved with. Use **Replays → Record Enhanced Edition** to record both pads and the active rules. Playback restores those options. Verified scores appear under **Enhanced Edition** on the website and in-game Internet board.

In a rebuilt setup launcher, the **Play** tab includes **Play Enhanced Edition**, its settings and **Fast ST-V startup**. Fast startup accelerates the original boot sequence up to the coin-ready screen for both arcade editions.

## Our recomp ethos

- **Arcade and console accuracy.** Preserve each edition’s timing, including the slowdown you feel during busy fights. [Fidelity notes](qa/FIDELITY.md)
- **Responsive controls.** Reduce the delay between pressing a button and seeing your ship move or fire.
- **Practise and save states.** Retry a difficult stage or boss, then return to your run. Each edition and ship variant has 100 save slots.
- **Controls and display.** Remap your keyboard or controller, set up rapid fire and choose a Lottes or Royale CRT filter.
- **Visible rank graphs.** Turn on the live graph in **Picture** settings to see how the game’s hidden difficulty changes as you play.
- **Verifiable scores.** Download the replay beside any public leaderboard score to watch the run. [Terra Diver leaderboard](https://shmupdev.com/games/terra-diver-enhanced-edition#rankings)

<img src="online/assets/terra-diver-rank-hud.png" width="360" alt="The Terra Diver HUD shows RANK 21 beside its live difficulty graph.">

## Game speed and restarting

Open **Esc → No slowdown** to run combat at one game update per video refresh during busy fights. Both editions share the setting. It starts off so each edition keeps its original slowdown. Replays use the timing selected when recording began.

Choose **Restart game** in the same menu to boot the current edition again, or choose **Play ST-V Arcade** or **Play Sega Saturn** to switch to the other installed edition. The game finishes writing save data and any active replay recording before the next game starts.

## Picture settings and the bonus ship

All three editions start with lag reduction and **Preview combat sprites** enabled. Under **Esc → Picture**, the switch is called **Reduce input lag** on Saturn and **Reduce sprite lag** on ST-V and Enhanced. During combat it also catches brief keyboard, controller button, trigger and stick inputs between game samples. You can turn sprite preview off independently. With preview enabled, a ship can start moving before its banking animation changes.

In **Video options → Picture size**, **4:3 Fit** gives the largest 4:3 picture. **4:3 Integer** keeps that shape and uses a whole number of display rows per source scanline. **Square Pixels** scales the native pixel grid in whole steps. If the window is too small for 1×, the picture shrinks to fit.

All three editions save high scores. Choose **Japanese**, **Raizing English**, or **Full English** on the launcher’s **Play** tab or under **Esc → Language**. Restart the game to apply a change. Raizing English uses the original export text and artwork. Full English also translates the Saturn title menu, Training and its dossiers, Options, Special Settings, Sound History, and the optional Ōbu pilot card in all three editions. The regular ST-V Arcade and Enhanced campaigns use the same cartridge text in both English modes. When you load an ST-V slot saved in another language, a briefing already on screen finishes in its saved language. If you installed Ōbu, open **Esc → Experimental**, enable **Fourth ship (Obu)** and cycle past the third pilot. Each edition remembers its own setting. The launcher’s **Experimental** tab lets you download or import Ōbu and enable it per edition.

## In-game leaderboards

Open **Esc → Online leaderboard** at any time to browse the verified scores while the game is paused. Press **Esc** or controller **B** to return to the pause menu. Raizing’s original ranking table and initials are local. **Show in game** defaults to off. If enabled under **Experimental** in the launcher, the game alternates between that table and an online overlay after initials entry and during attract mode. Press **Tab** or click the controller’s **right stick** to switch manually. On the Internet board, **F3 / left shoulder** cycles editions and **F4 / right shoulder** cycles ships. The board opens on the current edition. Use **Left / Right** or the controller’s **D-pad** to show all runs, slowdown on, or slowdown off. Each row keeps its rank within the edition. If the service is offline, local scores remain available.

## Replays

Open **Replays** in the playtest launcher and choose **Record Saturn** or **Record ST-V Arcade**. Quit through the pause menu or close the game window to save the recording. Select a run and choose **Export replay** to share its `.tdr` file. Open **Replays → Online leaderboard** to browse verified high scores. Choose **Watch** beside a score or the 90-second ST-V sample to download and start playback. Watched runs stay in your replay library for offline playback. For a file someone sent you, choose **Import replay** or drop it onto Replays, then choose **Play replay**.

During launcher setup, leave **Online highscores** on and enter your public leaderboard name. Play any edition normally. When your first credit ends or you leave the game, the launcher sends your single-credit highscore and replay. ST-V Arcade, Sega Saturn and Enhanced Edition have separate boards. The server plays back the run to verify the score. Offline submissions retry while the launcher is open. Change your public name or opt out under **Play → Leaderboard settings** or **Replays → Leaderboard settings**.

To share a recording by link, enable **Allow replay uploads** in **Experimental**, select the recording under **Replays** and choose **Share & copy link**. Anyone with the link can download it after verification or open it using **Import copied link**. You can also upload recordings exported by older launchers. [Share a replay](https://shmupdev.com/share)

Recordings start from fresh game memory and a fixed clock. Your normal scores stay in your regular save. The file stores both players’ controls, the edition, Ōbu selection, language and lag setting. Playback uses your locally installed game files and ends at the recorded duration. One recording can hold up to six hours.

With a source build, use `python3 port.py play saturn -- --record-replay run.tdr` to record and `python3 port.py play saturn -- --play-replay run.tdr` to watch. Use the same edition for both commands (`saturn`, `stv`, `saturn-oubu` or `stv-oubu`).

## Save states and practise

From the title screen or during a run, open **Esc → Practise setup**, press **F2**, or click the **right stick**. Use the D-pad or left stick to move up and down and change values left and right. Choose a stage, stage start or boss, and ship. **Starting loadout** sets rank, shot power, bombs and lives. The shoulder buttons change rank or extended bomb stock by ten. Press **Start / Menu** anywhere in setup to launch, or select the **Launch stage** action for your chosen stage or boss. The right face button goes back one screen.

**After section** defaults to **Repeat**. Clearing the stage or reaching game over restarts your chosen stage, boss or **Practise from here** point with its original loadout. Choose **Continue** to play through subsequent stages and the ending with your remaining resources. You can change this setting during an attempt. Press **F3** to retry immediately. Open **Practise** to change stages or return to your original run. You can rebind **Practise setup** in **Controls**.

Press **Esc** or the controller’s **Back** button to pause. If the Saturn disc audio is installed, **Menu music** toggles its quieter CD track 03 during the pause. On the main pause menu, choose a **Save slot**, then **Save state** during a stage. Open the menu again and choose **Load state** to return to that point.

- Select a slot from **0–99**. Left and right move one slot. Page Up and Page Down, or the controller shoulders, move ten. New saves show the stage, gameplay update and rank so you can recognise the point. The game remembers your selection. **Load state** stays visible for empty slots and works with occupied slots, including after you quit and reopen the game. Each edition and Ōbu variant has its own slots.
- During play, **F5** saves, **F8** loads, and **F6 / F7** select the previous or next slot. These shortcuts also work during Practise. For example, save just before a boss pattern with **F5**, then press **F8** to make that point your retry point. **F3** repeats it, and **Finish practise** still takes you back to your original run. Open **Controls** to change the keys or assign controller buttons.
- If you overwrite a checkpoint, open the pause menu and choose **Load previous save in slot**. Each slot remembers one previous save across restarts. **F8** still loads the newest one.
- New saves restore the **No slowdown** setting used when you captured the point. Older saves use your current setting.

Practise keeps your regular high scores intact, including when you load a different slot during a drill. Loading a slot outside Practise makes scores session-only until you quit. Relaunch for a fresh scoring run.

## How it runs natively

The build tools translate the game code from the Saturn disc or ST-V cartridge into C++, then compile it into a program your computer runs directly. The port handles graphics, sound and controls.
