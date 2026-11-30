# Playtest packages

Send `dist/Playtest/Terra-Diver-Playtest-Kit.zip`, or one platform's installer. Testers supply their Saturn BIN folder and/or the two arcade ZIPs.

## Build

Build the Saturn game and run `port.py prepare-stv` for the arcade engine. Build the wizard with the same SDL3, architecture and deployment target.

```sh
cmake -S setup -B build/setup -DCMAKE_BUILD_TYPE=Release
cmake --build build/setup --config Release
```

Package with Python and Pillow. Mac requires macOS tools, Windows requires NSIS 3, and Linux requires dpkg-deb. The wizard's ZIP reader is linked at build time.

```sh
python3 tools/package_testers.py macos <saturn> <arcade> <wizard> <libSDL3.0.dylib> dist/Playtest
python3 tools/package_testers.py windows <saturn.exe> <arcade.exe> <wizard.exe> <SDL3.dll> dist/Playtest
python3 tools/package_testers.py linux <saturn> <arcade> <wizard> <libSDL3.so.0> dist/Playtest
python3 tools/package_testers.py kit dist/Playtest
```

## Check

Use a fresh account. Add both editions before continuing. Change a binding, finish setup and launch each game. For arcade, try the two ZIPs from separate folders, insert a coin, and start a game. Quitting should return to both launch buttons. **Saves & logs** opens the playtest profile.
