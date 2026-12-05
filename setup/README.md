# Terra Diver Enhanced Edition

Open the launcher, choose **Download**, then **Play Terra Diver Enhanced Edition**. Enhanced Edition shares the ST-V Arcade files. Play becomes available as soon as those are installed, while Sega Saturn finishes downloading. To add Ōbu, tick **Include PS1 fourth ship** before downloading, or add it later on the **Files** tab. For individual downloads and local files, open **More install options** during first setup or visit **Files** after installation. Saturn uses the Japanese Rev A disc folder. ST-V uses `sokyugrt.zip` and `stvbios.zip`. On **Play**, Enhanced Edition is selected first when the arcade files are installed. Choose **Play Sega Saturn** for the original Saturn version. If its disc is missing, **Set up Sega Saturn** opens the download and local import options.

Use the D-pad or left stick to move and the shoulder buttons to change tabs. The button guide at the bottom shows Select and Back for your controller. Select the public name to open the on-screen keyboard, or choose an import or export button to browse folders with the controller.

Open **Leaderboards** for the top ten in Enhanced Edition, ST-V Arcade or Sega Saturn. Under **Leaderboards → Full leaderboard** or **Replays → Online leaderboard**, choose **Watch** beside a high score or the Stage 1 sample. The launcher downloads the replay, plays it and keeps a copy for later. You can watch with uploads turned off.

When the game saves an eligible credit, one bottom-right popup shows its total score, the pilot’s place on the edition leaderboard, and places gained over their previous best with that ship. A first entry is labelled separately. If the board is unavailable, the popup still shows the score. Upload and playback verification run in the background. Slowdown on and off share that board. The settings filter keeps each run’s edition rank visible.

Choose **Japanese**, **Raizing English**, or **Full English** under **Game settings**. All three editions use the selection on their next launch. When changing the language in the pause menu, select **Restart to apply** or press **R**. Raizing English uses the original export translation. Full English adds the translated Saturn menus and dossiers and the optional Ōbu pilot card. On **Files**, download Ōbu or import the Japanese PS1 ISO, CUE or data BIN (SLPS-01172). Choose **Game settings → Enable Ōbu** to enable the optional ship in all three editions. The default is off. Open **Leaderboards → Pilot → Create or link pilot**. The browser fills in the launcher code. Create a pilot with a passkey or sign in, then approve the matching code. Save the single-use recovery code in your password manager. Eligible scores wait on this device until it is linked. Use **Leaderboards → Pilot** to manage your pilot and set replay and score upload permissions.

**Reduce input delay**, **Prevent arcade slowdown** and **Enable Ōbu** are shared across the three editions. On upgrade, conflicting old options resolve to Off until you change the shared switch. Recorded replays still use their recorded settings.

## Download sources

Each of the four downloads has three public URLs. Setup tries each row from left to right. If a server is unreachable, a transfer fails, or an archive differs from its expected size or SHA-1, setup discards that attempt and tries the next URL. Cancelling or running out of writable space stops the download.

| Game file | Primary | Backup 1 | Backup 2 |
| --- | --- | --- | --- |
| Saturn Japanese Rev A | [Saturn Redump](https://archive.org/download/sega-saturn-redump/Soukyuu%20Gurentai%20%28Japan%29%20%28Rev%20A%29.zip) | [Alternate Saturn collection](https://archive.org/download/ef_sega_stturn_redump_2374/Soukyuu%20Gurentai%20%28Japan%29%20%28Rev%20A%29.zip) | [Storage mirror](https://ia800904.us.archive.org/30/items/ef_sega_stturn_redump_2374/Soukyuu%20Gurentai%20%28Japan%29%20%28Rev%20A%29.zip) |
| ST-V cartridge | [MAME 0.221](https://archive.org/download/mame-0.221-roms-merged/sokyugrt.zip) | [MDK](https://mdk.cab/download/split/sokyugrt.zip) | [MAME 0.224](https://ia600608.us.archive.org/30/items/MAME_0.224_ROMs_merged/sokyugrt.zip) |
| Japanese ST-V BIOS | [MAME 0.221](https://archive.org/download/mame-0.221-roms-merged/stvbios.zip) | [MDK](https://mdk.cab/download/split/stvbios.zip) | [MAME 0.224](https://ia600608.us.archive.org/30/items/MAME_0.224_ROMs_merged/stvbios.zip) |
| PS1 Japanese SLPS-01172 | [PlayStation Redump](https://archive.org/download/ef_Sony_PlayStation1_Redump_Collection_4of4/Soukyuu%20Gurentai%20-%20Oubu%20Shutsugeki%20%28Japan%29.zip) | [Storage mirror A](https://ia801909.us.archive.org/12/items/ef_Sony_PlayStation1_Redump_Collection_4of4/Soukyuu%20Gurentai%20-%20Oubu%20Shutsugeki%20%28Japan%29.zip) | [Storage mirror B](https://ia601909.us.archive.org/12/items/ef_Sony_PlayStation1_Redump_Collection_4of4/Soukyuu%20Gurentai%20-%20Oubu%20Shutsugeki%20%28Japan%29.zip) |

The two PS1 backups are storage replicas of the same Internet Archive item. Saturn also depends on Internet Archive. MDK provides a separate host for the two ST-V files.

## Build

Build the Saturn game and run `port.py prepare-stv` for the arcade engine. Build the wizard with the same SDL3, architecture and deployment target.

```sh
cmake -S setup -B build/setup -DCMAKE_BUILD_TYPE=Release
cmake --build build/setup --config Release
```

The Terra Diver Enhanced Edition installers contain the setup wizard, game programs and runtime dependencies. Mac requires macOS packaging tools, Windows requires NSIS 3, and Linux requires dpkg-deb.

```sh
python3 tools/package_testers.py macos <saturn> <arcade> <wizard> <libSDL3.0.dylib> dist/Release
python3 tools/package_testers.py windows <saturn.exe> <arcade.exe> <wizard.exe> <SDL3.dll> dist/Release
python3 tools/package_testers.py linux <saturn> <arcade> <wizard> <libSDL3.so.0> dist/Release
python3 tools/package_testers.py archive dist/Release
```

## Check

Start with a fresh profile. Confirm setup is idle, choose **Download** with the PS1 option off, then let both Sega editions install. Check that each pilot selector cycles through three ships. Download or import the optional PS1 disc, then choose **Enable Ōbu** in **Esc → Game settings** and select the fourth pilot. Reopen the game and check that the setting persists. The other editions should now also offer the fourth pilot.

## Launcher upgrades

Starting with 0.4.4, opening the installed launcher checks for a newer release. Choose **Upgrade** to download the package for this installation and reopen the updated launcher. Downloads can be cancelled. Linux .deb installations use the system authorisation prompt. On Mac, move the app out of its disk image before upgrading. Saved games, replays, imported media and pilot settings stay in the player’s profile.

For each release, set the three-part version in `setup/VERSION` before building the launchers and packages. The archive command also writes `terra-diver-updates.txt` with the byte length and SHA-256 of each platform package. Upload all four packages to `/downloads/v<version>/` on shmupdev.com and verify them before publishing the generated manifest at `/downloads/terra-diver-updates.txt`. Serve the files directly over HTTPS. The manifest publishes the upgrade offer, so replace it last and revalidate or purge its cache. Players on 0.4.3 or earlier need to install an update-capable launcher once. On the release host, stage the verified files together in `/srv/terra-downloads/v<version>/`. Atomically switch the `/srv/terra-downloads/current` symlink to that directory after checking the versioned public downloads. This switches the website download and the launcher feed together.

On Mac or Linux, build the `terra_check_launcher_update` target and run `python3 qa/launcher_update.py build/setup/terra_check_launcher_update`. It checks version ordering, offline startup, consent before download, cancellation, integrity failures and installation using a private HTTPS fixture and disposable profile.
