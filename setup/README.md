# Terra Diver Enhanced Edition

On the launcher's **Files** tab, choose either edition. Use **Choose BIOS ZIP** for the Japanese BIOS (`stvbios.zip`) and **Choose Arcade Game ZIP** for the game (`sokyugrt.zip`). Keep them zipped. Choose either one first; a valid second ZIP in the same folder is found automatically. For Sega Saturn, use **Choose Saturn disc folder** and select the extracted Japanese Rev A disc folder with all tracks. No Arcade ROM or BIOS is needed.

After import, select your edition and press green **Play** at top right. Set difficulty for the selected edition on **Game**. On **Play**, choose slowdown and bomb scoring, then choose **Launch Terra Diver (Arcade)** or **Launch Terra Diver (Saturn)**.

For the optional fourth ship, use **Choose PlayStation disc** to select a Japanese SLPS-01172 ISO, CUE or data BIN. The launcher does not download game files.

Use the D-pad or left stick to move and the shoulder buttons to change tabs. The button guide at the bottom shows Select and Back for your controller. Select the public name to open the on-screen keyboard, or choose an import or export button to browse folders with the controller.

Open **Leaderboards** for the top ten in Enhanced Edition, ST-V Arcade or Sega Saturn. Under **Leaderboards → Full leaderboard** or **Replays → Online leaderboard**, choose **Watch** beside a high score or the Stage 1 sample. The launcher downloads the replay, plays it and keeps a copy for later. You can watch with uploads turned off.

When the game saves an eligible credit, one bottom-right popup shows its total score, the pilot’s place on the edition leaderboard, and places gained over their previous best with that ship. A first entry is labelled separately. If the board is unavailable, the popup still shows the score. Upload and playback verification run in the background. Slowdown on and off share that board. The settings filter keeps each run’s edition rank visible.

Choose **Japanese**, **Raizing English**, or **Full English** under **Gameplay**. Both editions use the selection on their next launch. When changing the language in the pause menu, select **Restart to apply** or press **R**. Raizing English uses the original export translation. Full English adds the translated Saturn menus and dossiers and the optional Ōbu pilot card. On **Files**, import the Japanese PS1 ISO, CUE or data BIN (SLPS-01172). Choose **Gameplay → Enable Ōbu** to enable the optional ship in both editions. The default is off.

Browsing **Leaderboards** doesn't require an account. To share future eligible scores and replays, choose **Set up pilot**, enter a name and select **Create pilot and share** in the launcher. No browser or passkey is needed. You can turn **Share scores and replays** off under **Pilot** at any time. New pilots are tied to this launcher profile. Keep a backup; the name alone cannot recover it.

**Reduce input delay**, **Slowdown** and **Enable Ōbu** are shared across editions. On **Play**, **Slowdown** is above **Bomb scoring bugs**. On upgrade, conflicting old options resolve to Off until you change the shared switch. Recorded replays still use their recorded settings.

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

Start with a fresh profile. Confirm setup is idle until you choose local files, then import the two Arcade ZIPs and the Saturn folder. Check that each pilot selector cycles through three ships. Import the optional PS1 disc, then choose **Enable Ōbu** in **Esc → Game settings** and select the fourth pilot. Reopen the game and check that the setting persists. The other editions should now also offer the fourth pilot.

## Launcher upgrades

Starting with 0.4.4, opening the installed launcher checks for a newer release. Choose **Download and install** in the startup prompt or update banner (called **Upgrade** in older versions). The launcher checks every five minutes while open; **What’s new** shows the release notes without starting the download. Downloads can be cancelled. Linux .deb installations use the system authorisation prompt. On Mac, move the app out of its disk image before upgrading. Saved games, replays, imported media and pilot settings stay in the player’s profile.

For each release, set the three-part version in `setup/VERSION` before building the launchers and packages. The archive command also writes `terra-diver-updates.txt` with the byte length and SHA-256 of each platform package. Upload all four packages to `/downloads/v<version>/` on shmupdev.com and verify them before publishing the generated manifest at `/downloads/terra-diver-updates.txt`. Serve the files directly over HTTPS. The manifest publishes the upgrade offer, so replace it last and revalidate or purge its cache. Players on 0.4.3 or earlier need to install an update-capable launcher once. On the release host, stage the verified files together in `/srv/terra-downloads/v<version>/`. Atomically switch the `/srv/terra-downloads/current` symlink to that directory after checking the versioned public downloads. This switches the website download and the launcher feed together.

On Mac or Linux, build the `terra_check_launcher_update` target and run `python3 qa/launcher_update.py build/setup/terra_check_launcher_update`. It checks version ordering, offline startup, consent before download, cancellation, integrity failures and installation using a private HTTPS fixture and disposable profile.

The launcher defaults to English. Choose 日本語 under **Language** to translate the setup and
import screens, the controller file picker, and the main Play navigation. This does not change
the in-game language. Some advanced pages and diagnostic details still use English.
