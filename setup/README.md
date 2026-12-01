# Playtest packages

The player imports either their Japanese Rev A Saturn disc or the ST-V cartridge and BIOS. The installers include Ōbu's ship graphics, palette and lock-on data. Check **Use Oubu ship** on the Play screen, launch either game and select the second pilot. An existing Sega installation also gets the ship when the player upgrades.

## Build

Build the Saturn game and run `port.py prepare-stv` for the arcade engine. Build the wizard with the same SDL3, architecture and deployment target.

```sh
cmake -S setup -B build/setup -DCMAKE_BUILD_TYPE=Release
cmake --build build/setup --config Release
```

Package on the target platform with the prepared `oubu.bin` and `oubu-web.bin` in `private/variants/stv`. The packager checks both hashes. These are the only assets from the PlayStation game in the installers. Mac requires macOS packaging tools, Windows requires NSIS 3, and Linux requires dpkg-deb.

```sh
python3 tools/package_testers.py macos <saturn> <arcade> <wizard> <libSDL3.0.dylib> dist/Playtest
python3 tools/package_testers.py windows <saturn.exe> <arcade.exe> <wizard.exe> <SDL3.dll> dist/Playtest
python3 tools/package_testers.py linux <saturn> <arcade> <wizard> <libSDL3.so.0> dist/Playtest
python3 tools/package_testers.py kit dist/Playtest
```

## Check

Start with a fresh profile and import one Sega edition. Launch the game with **Use Oubu ship** unchecked. Check it, launch the same game, select the second pilot and verify its separate save. Repeat with the other Sega edition. Check an existing Sega profile after upgrading.
