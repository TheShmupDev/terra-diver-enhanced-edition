# Terra Diver

Play the original **ST-V arcade game** and **Sega Saturn edition** natively on Windows, Mac and Linux.

- **Extremely low input lag.** Two frames in the Saturn test, down from four.
- **[Hardware accuracy](qa/FIDELITY.md).** Both ports model the original machines, including slowdown during busy fights.
- **Live rank graph.** See how the game's hidden difficulty changes over time.
- **CRT filters.** Lottes and Royale draw their scanlines and phosphor masks directly in screen pixels at every picture size.

Both editions offer rapid fire, custom controls, English briefings and saved high scores.

- To fly the bundled yellow Ōbu ship, check **Use Oubu ship** at startup, launch either game and select the second pilot.

## How it runs natively

The build tools translate the game code from the Saturn disc or ST-V cartridge into C++, then compile it into a program your computer runs directly. The port handles graphics, sound and controls. You supply the Saturn disc image or arcade ROMs for the edition you play.
