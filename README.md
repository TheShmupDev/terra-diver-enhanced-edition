# Terra Diver

Play the original **ST-V arcade game** and **Sega Saturn edition** natively on Windows, Mac and Linux.

- **Low input lag.** Compared with the port’s original-timing settings, the defaults cut Saturn input delay from 4 frames to 1 (**3 frames saved**, about 50 ms) and ST-V Arcade from 3 frames to 1 (**2 frames saved**, about 33 ms). We measured from sampled input to the first visible movement or shot in Stage 1 with all three original ships. [Input timing results](qa/FIDELITY.md#stage-1-combat-input-response-1-december-2026)
- **[Hardware accuracy](qa/FIDELITY.md).** Both ports model the original machines, including slowdown during busy fights.
- **Live rank graph.** See how the game's hidden difficulty changes over time.
- **CRT filters.** Lottes and Royale draw one scanline per game-image row at the final display resolution. The phosphor mask keeps its physical pixel spacing as the picture changes size.

Both editions enable lag reduction and **Preview combat sprites** by default. In the pause menu under **Picture**, turn preview off for a two-refresh response while keeping lag reduction on. The preview uses the newest sprite positions with the artwork currently in video memory, so a ship can start moving one refresh before its banking animation catches up. Original game speed and slowdown are preserved.

Both editions offer rapid fire, custom controls, English briefings and saved high scores.

- To unlock Ōbu, tick **Include Obu ship (PS1, 232 MiB)** during setup or add it later under **Options → Manage downloads**. In either game, open the Escape menu and turn on **Fourth ship (Obu)**. Cycle past the third pilot to choose Ōbu. Each edition remembers its own setting and starts with the three original pilots.

In **Video options → Picture size**, **4:3 Fit** gives the largest 4:3 picture. **4:3 Integer** keeps that shape and uses a whole number of display rows per source scanline. **Square Pixels** scales the native pixel grid in whole steps. If the window is too small for 1×, the picture shrinks to fit.

## In-game leaderboards

After initials entry and during attract mode, the ranking screen alternates between local high scores and the top ten verified Internet runs. Press **Tab** or click the controller’s **right stick** to switch manually. On the Internet board, **F3 / left shoulder** cycles editions and **F4 / right shoulder** cycles ships. Both filters start on All. If the service is offline, local scores remain available.

## Replays

Open **Replays** in the playtest launcher and choose **Record Saturn** or **Record ST-V Arcade**. Quit through the pause menu or close the game window to save the recording. Select a run and choose **Export replay** to share its `.tdr` file. To watch one, choose **Import replay** or drop the file onto the Replays page, then choose **Play replay**.

Select a recording and choose **Share & copy link**. Paste the link into a message, or use **Import copied link** in another launcher. The recipient can also download the original file in a browser. Uploads become downloadable after the verifier plays the entire replay. For a public score, select **Submit my score to the public leaderboard**. Keep the suggested pilot name or edit it. The launcher remembers your name for the [online leaderboard](https://shmupdev.com/leaderboard), where scores are checked by replaying the recording. The [replay website](https://shmupdev.com/) also accepts files exported by older launchers.

Recordings start from fresh game memory and a fixed clock. Your normal scores stay in your regular save. The file stores both players’ controls, the edition, Ōbu selection, language and lag setting. Playback uses your locally installed game files and ends at the recorded duration. One recording can hold up to six hours.

With a source build, use `python3 port.py play saturn -- --record-replay run.tdr` to record and `python3 port.py play saturn -- --play-replay run.tdr` to watch. Use the same edition for both commands (`saturn`, `stv`, `saturn-oubu` or `stv-oubu`).

## Save states and practise

Select **Practise** on the title screen, press **F2**, or click the **right stick**. Choose stage **1–6** and set **Start at** to **Stage start** or **Boss**. Select your starting rank **0–255**, shot power **0–5**, bombs **0–7** and lives **1–10** (including the current ship). Choose **Start selected stage** or **Start selected boss**. From the title, select your ship when prompted. During a run, you keep your current pilot.

**After section** defaults to **Repeat**. Clearing the stage or reaching game over restarts your chosen stage, boss or **Practise from here** point with its original loadout. Choose **Continue** to play through subsequent stages and the ending with your remaining resources. You can change this setting during an attempt. Open **Practise** again to retry manually, change stages or return to your original run. You can rebind **Practise setup** in **Controls**.

Press **Esc** or the controller’s **Back** button to pause. During a stage, open **Save states & practise**.

- Select a slot from **0–99**. Left and right move one slot. Page Up and Page Down, or the controller shoulders, move ten. The game remembers your selection. **Load selected slot** resumes that point, including after you quit and reopen the game. Each edition and Ōbu variant has its own slots.
- During play, **F5** saves, **F8** loads, and **F6 / F7** select the previous or next slot. Open **Controls** in the pause menu or setup to change these keys or assign controller buttons.

Practise attempts leave your regular high scores intact. After loading a slot, scores stay in memory until you quit. Relaunch for a fresh scoring run.

## How it runs natively

The build tools translate the game code from the Saturn disc or ST-V cartridge into C++, then compile it into a program your computer runs directly. The port handles graphics, sound and controls. Choose **Start download** in the playtest wizard to install both Sega editions. Local imports are under **Advanced → Use local files**. The optional PlayStation disc unlocks Ōbu in both editions.
