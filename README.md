# Terra Diver

Play the original **ST-V arcade game** and **Sega Saturn edition** natively on Windows, Mac and Linux.

- **Extremely low input lag.** All three ships responded in two frames in our Saturn Stage 1 test, down from four with the original timing.
- **[Hardware accuracy](qa/FIDELITY.md).** Both ports model how the original machines draw each frame and slow down during busy fights.
- **Live rank graph.** See the game's hidden difficulty rise and fall over the last minute of play.
- **CRT filters.** Choose Lottes Fast for curved-screen scanlines or Royale for a softer arcade glow.

Play offline with your own game files. Both editions offer rapid fire, custom controls, English briefings and saved high scores.

## Optional PS1 extras

- Play Special Mode’s seventh stage.
- Fly the yellow Ōbu ship on Saturn or Arcade. Add PS1 music and difficulty settings to Arcade.
- Hear the soundtracks and radio calls, browse artwork and watch the endings.

## How it runs natively

We translate the game code from the Saturn disc or ST-V cartridge into C++, then build a program your computer runs directly. The port handles graphics, sound and controls. Your copy supplies the artwork and music.

The PS1 version also runs translated game code and interprets any remaining instructions as you play.
