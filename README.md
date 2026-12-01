# Terra Diver

Play the original **ST-V arcade game** and **Sega Saturn edition** natively on Windows, Mac and Linux.

- **Low input lag.** Compared with the port’s original-timing settings, the defaults cut Saturn input delay from 4 frames to 1 (**3 frames saved**, about 50 ms) and ST-V Arcade from 3 frames to 1 (**2 frames saved**, about 33 ms). We measured from sampled input to the first visible movement or shot in Stage 1 with all three original ships. [Input timing results](qa/FIDELITY.md#stage-1-combat-input-response-1-december-2026)
- **[Hardware accuracy](qa/FIDELITY.md).** Both ports model the original machines, including slowdown during busy fights.
- **Live rank graph.** See how the game's hidden difficulty changes over time.
- **CRT filters.** Lottes and Royale draw one scanline per game-image row at the final display resolution. The phosphor mask keeps its physical pixel spacing as the picture changes size.

Both editions enable lag reduction and **Preview combat sprites** by default. In the pause menu under **Picture**, turn preview off for a two-refresh response while keeping lag reduction on. The preview uses the newest sprite positions with the artwork currently in video memory, so a ship can start moving one refresh before its banking animation catches up. Original game speed and slowdown are preserved.

Both editions offer rapid fire, custom controls, English briefings and saved high scores.

- To fly the bundled yellow Ōbu ship, check **Use Oubu ship** at startup, launch either game and select the second pilot.

In **Video options → Picture size**, **4:3 Fit** gives the largest 4:3 picture. **4:3 Integer** keeps that shape and uses a whole number of display rows per source scanline. **Square Pixels** scales the native pixel grid in whole steps. If the window is too small for 1×, the picture shrinks to fit.

## Replays

Open **Replays** in the playtest launcher and choose **Record Saturn** or **Record ST-V Arcade**. Quit through the pause menu or close the game window to save the recording. Select a run and choose **Export replay** to share its `.tdr` file. To watch one, choose **Import replay** or drop the file onto the Replays page, then choose **Play replay**.

Recordings start from fresh game memory and a fixed clock. Your normal scores stay in your regular save. The file stores both players’ controls, the edition, Ōbu selection, language and lag setting. Playback uses your locally installed game files and ends at the recorded duration. One recording can hold up to six hours.

With a source build, use `python3 port.py play saturn -- --record-replay run.tdr` to record and `python3 port.py play saturn -- --play-replay run.tdr` to watch. Use the same edition for both commands (`saturn`, `stv`, `saturn-oubu` or `stv-oubu`).

## Save states and practise

Press **Esc** or the controller’s **Back** button to pause. During a stage, open **Save states & practise**.

- Choose one of three slots and save. **Load selected slot** resumes that point, including after you quit and reopen the game. Each edition and Ōbu variant has its own slots.
- Choose **Practise from here** to mark a section. Pause and choose **Retry practise point** as often as you like. **Finish practise and return to run** takes you back to where you started practising.

Practise attempts leave your regular high scores intact. After loading a slot, scores stay in memory until you quit. Relaunch for a fresh scoring run.

## How it runs natively

The build tools translate the game code from the Saturn disc or ST-V cartridge into C++, then compile it into a program your computer runs directly. The port handles graphics, sound and controls. You supply the Saturn disc image or arcade ROMs for the edition you play.
