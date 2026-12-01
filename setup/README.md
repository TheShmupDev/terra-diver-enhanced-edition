# Playtest packages

Send `dist/Playtest/Terra-Diver-Playtest-Kit.zip`, or one platform's installer. Players can complete setup with any one edition. The optional PlayStation import accepts the Japanese SLPS-01172 CHD, a CUE with its BIN tracks, or a folder of BIN tracks. The wizard verifies the 32 tracks and extracts the boot program from the player's disc. **Manage games** can add PlayStation later or turn **Show in Play** off and on while preserving the imported files and memory cards.

The playtest installs the native Special Mode runtime. The disc supplies its campaign, ships, music and movies during play. The personal Collection also has prepared gallery shelves and Saturn/ST-V crossover editions. Its **Manage content** setting hides those PlayStation editions and shelves together while keeping Saturn disc audio available.

## Build

Build the Saturn game and run `port.py prepare-stv` for the arcade engine. Build the wizard with the same SDL3, architecture and deployment target.

```sh
cmake -S setup -B build/setup -DCMAKE_BUILD_TYPE=Release
cmake --build build/setup --config Release
```

Package with Python and Pillow. Mac requires macOS tools, Windows requires NSIS 3, and Linux requires dpkg-deb. The wizard links its ZIP and CHD readers at build time. Pass the matching platform's prepared `playstation` directory from a personal Collection using `--playstation`. Omit the flag to build a Sega-only installer. Packaging takes the runtime and configuration from the selected directory. The tester's game tracks and boot program are supplied at setup.

```sh
python3 tools/package_testers.py macos <saturn> <arcade> <wizard> <libSDL3.0.dylib> dist/Playtest --playstation <platform-playstation-dir>
python3 tools/package_testers.py windows <saturn.exe> <arcade.exe> <wizard.exe> <SDL3.dll> dist/Playtest --playstation <platform-playstation-dir>
python3 tools/package_testers.py linux <saturn> <arcade> <wizard> <libSDL3.so.0> dist/Playtest --playstation <platform-playstation-dir>
python3 tools/package_testers.py kit dist/Playtest
```

## Check

Use a fresh profile. Verify that you can continue with each edition alone. With only a Sega edition present, verify that Play has no PlayStation launch button. Import the PlayStation disc in Manage games, launch Special Mode, then hide and re-enable it. Check that a cancelled or invalid replacement leaves the verified disc playable. Change a binding, finish setup and launch each game. For arcade, try the two ZIPs from separate folders, insert a coin, and start a game. Quitting should return to both launch buttons. **Saves & logs** opens the playtest profile.
