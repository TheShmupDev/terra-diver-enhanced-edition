# How closely the native games match the originals

These comparisons use the Japanese Rev A Saturn disc and the JUET 960821 ST-V cartridge in Beetle Saturn with their Japanese BIOSes. They measure the rendered game and guest state. Physical-console output, display latency, other difficulty settings and other controller routes remain unverified.

## At a glance

- **Arcade (ST-V):** Three one-credit runs on original rules, one per ship, matched the Japanese cartridge on award amounts and their timing, stage exits, the ending and the return from the credits. The Windows, macOS and Linux 0.4.24 packages reproduced the award and timing checks. Full image comparisons still found differences, including a Stage 6 laser picture appearing a refresh early on one recording. [Reference recordings and replay commands](https://github.com/TheShmupDev/terra-diver-enhanced-edition/blob/7df8b6eaf4fdb912f17c44f8c71e3471bee8b42b/qa/FIDELITY.md#three-ships-from-power-on-through-the-credits-5-december-2026) · [Raw scores, timings and frame counts](https://raw.githubusercontent.com/TheShmupDev/terra-diver-enhanced-edition/9fb6a1678dfbb12f2da1a6694e22800cac75b291/qa/stock-score-replays/three-ship-clear-results.json)
- **Sega Saturn** matched the Rev A disc's scores, controls and update timing through all six stages and the ending on seven routes. The S.O.Q.-004 primary route also matched all 8,025 pictures from the ending through the return to the title sequence. Three credits with normal lives matched through game over. [Saturn timing results](saturn-rev-a-timing.json)
- **Scope:** These are comparisons against the original media running in Beetle Saturn. They do not establish frame-perfect rendering, physical-console input latency, or parity for every route. Optional bomb scoring fixes intentionally change the released rules and are not part of the original-scoring claim.

## Saturn 0.4.59 campaigns through the ending, 11 December 2026

The score, sampled controls and refresh number matched on every gameplay update through the final boss and stage results for all six moving routes. That covers **36 of 36 stages** on both Linux x64 and Apple Silicon macOS, up from 24 of 36 in the previous development build and 13 of 36 in Linux 0.4.54. The steady-fire route also matched. Across those seven campaigns, each build reproduced all **798,624** update scores, controller samples and refresh numbers, all 42 opening random states and every ending score and refresh. [Recordings, build hashes and results](saturn-rev-a-timing.json)

| Ship | Route | Exact stages in 0.4.54 | Exact stages now | Updates | Ending score | Ending refresh |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | Primary | 2/6 | 6/6 | 114,617 | 3,277,630 | 121,403 |
| S.O.Q.-010 | Primary | 4/6 | 6/6 | 115,144 | 2,985,150 | 121,995 |
| S.O.Q.-025 | Primary | 1/6 | 6/6 | 118,272 | 1,487,250 | 125,099 |
| S.O.Q.-004 | Alternate | 1/6 | 6/6 | 109,759 | 3,587,170 | 116,494 |
| S.O.Q.-010 | Alternate | 4/6 | 6/6 | 115,413 | 1,728,490 | 122,129 |
| S.O.Q.-025 | Alternate | 1/6 | 6/6 | 110,270 | 2,572,990 | 117,071 |
| S.O.Q.-004 | Steady fire | 1/6 | 6/6 | 115,149 | 865,800 | 121,936 |

The reference is the Japanese Rev A disc in Beetle Saturn with data-only caching. The comparison uses Normal difficulty (4), stock scoring, original sprite timing and the accurate drive. Each run starts at power-on, aligns once at the first playable update to account for BIOS boot time and replays the original controller schedule. The game generates its own stage seeds. The campaigns hold three spare lives so that every route reaches the ending.

On the S.O.Q.-004 primary route the two builds also reproduced **8,025 consecutive pictures** after Stage 6, starting on the first refresh with the ending overlay resident. The comparison releases all controls, stops holding spare lives and checks each unscaled 352 × 224 RGB picture. The final sample is the first field of the title scene, before its interlaced animation.

| Sequence | Refreshes from ending load | Exact pictures |
| --- | ---: | ---: |
| Ending and credits | 0–5,594 | 5,595 |
| Initials entry | 5,595–6,679 | 1,085 |
| High-score table | 6,680–7,432 | 753 |
| Return to the title sequence | 7,433–8,024 | 592 |

The Windows x64, macOS arm64 and Linux x64 packages each ran the primary S.O.Q.-004 route through native field 128,511. All three matched at **117,417 recorded counter changes**, 16 picture checkpoints and the final score of 3,277,630 in the title scene. The package test samples at VBlank-IN, earlier than the field-end disc comparison. It checks the packages against each other. The full seven-route disc results above use field-end samples on macOS and Linux.

The three separate normal-lives credits matched through game over across **14,151 refreshes** on each platform. Every sampled score, controller value, life count, bomb count, gameplay counter and random state matched. The previous single-refresh random-state differences after the last life are gone.

Ship selection opened on refresh 158, Options on 134 and Training on 250. All three match the disc. The next 120 sampled ship-select pictures matched with no offset. The separate ranking tests matched all 601 pictures after entering three initials with the controller and all 534 pictures of the unattended demo table. Both comparisons cover the entire display, including the flashing prompt over the moving scores.

### Timing changes and compatibility

The master SH-2 now accounts for CD reads, tile decompression, raw background copies and early divider completion on overflow. The sound CPU waits for RAM and SCSP accesses. The continue prompt charges its graphics transfer once.

The pilot portraits use the compressed sprite decoder and Options accounts for the uncached video RAM transfer. Stage 6 now times the sprite list walk and installation of each transfer completion callback before the fade begins. The BIOS call that sets or restores the DMA end vector adds four 400 ns scheduler slots per call. This is calibrated against the fade, including the original picture at update 30. With original sprite timing, the VDP1 drawing clock starts 2,600 SH-2 clocks after the frame swap during combat. This delay is calibrated against live texture uploads. The firmware model uses a calibrated 175-clock interrupt cost during gameplay and separate costs for ending and ranking interrupts.

Ending backdrops arrive in bursts during scanout. After a clear the game reuses the resident menu and overlaps the initials background transfer with tile decoding. Controller replies and the final initials display wait run on the same clock as the high-score table. The flashing prompt compensates for the measured clock differences after a clear, after game over and in the unattended demo. Only its two display reads change.

Saturn replay v7 selects the new clock. On both macOS and Linux, versions 1, 4 and 5 retained the 0.4.58 pictures at refreshes 3,493, 3,800 and 5,400. Version 6 also matched at 6,800, 7,600, 9,200 and 11,999. The final sampled game state agreed in every case. Both platforms passed all six practice stages, starting loadouts, retries, live and cold loads and damaged-slot checks.

The 0.4.59 Mac Saturn package uses the same row-by-row VDP1 renderer as Windows and Linux for new accurate-drive runs. Configure that target with `SATURN_VDP1_GPL=ON` and `TERRA_MAC_LEGACY_RASTER=ON` to retain the earlier Mac rasterizer for old recordings and fast-drive playback. The Arcade target has separate settings.

### Remaining Saturn differences

The macOS S.O.Q.-004 primary replay matched the additional gameplay data on 114,616 of 114,617 updates. At Stage 4 update 6,505, three bytes in two enemy records had already advanced to their next values. All bytes matched again on the very next refresh, still within the same gameplay update. Positions, damage, player state, random state, rank, draw counts, spawns and destroyed counts agreed throughout.

All six fixed gameplay pictures in the S.O.Q.-004 primary run matched. The Stage 6 turret bank also matched all 12,544 reference bytes in the separate transfer check. In three continuous samples from saved gameplay states, 89 of 1,230 pictures still differed while the game streamed sprite textures. These windows use the original disc's refresh numbers. The final macOS build reproduced the same 1,230 native pictures used to count those differences.

| Stage | Reference refreshes | Exact before sprite timing change | Exact now | Differing pixels before | Differing pixels now |
| --- | --- | ---: | ---: | ---: | ---: |
| 4 | 55,720–56,219 | 432 / 500 | 439 / 500 | 36,882 | 10,381 |
| 5 | 75,441–75,751 | 289 / 311 | 306 / 311 | 589 | 22 |
| 6 | 120,951–121,369 | 369 / 419 | 396 / 419 | 2,280 | 93 |
| **Total** | | **1,090 / 1,230** | **1,141 / 1,230** | **39,751** | **10,496** |

Run the full comparison with the corresponding original recordings. Use `--through-stage` for a shorter check at a stage boundary.

```sh
export PYTHONPATH=vendor/saturn-recomp/src
for ship in 1 2 3; do
    python3 qa/saturn_refresh_replay.py "$SATURN_GAME" "$CUE" "$RECORDINGS/with-rank-$ship.csv.gz" "primary-$ship.json" --ship "$ship" --require-match
    python3 qa/saturn_refresh_replay.py "$SATURN_GAME" "$CUE" "$RECORDINGS/alt-disc-$ship.csv.gz" "alternate-$ship.json" --ship "$ship" --alternate-weapons --require-match
    python3 qa/saturn_credit_score.py "$SATURN_GAME" "$CUE" "$RECORDINGS/credit-$ship.csv.gz" "credit-$ship.json" --ship "$ship" --require-match
done
python3 qa/saturn_refresh_replay.py "$SATURN_GAME" "$CUE" "$STEADY_RECORDING" steady.json --ship 1 --steady-fire --require-match
python3 qa/menu_timing.py "$SATURN_GAME" "$CUE"
python3 qa/saturn_package_timing.py "$SATURN_GAME" "$CUE" "$RECORDINGS/with-rank-1.csv.gz"
```

Add `--check-credits` to the S.O.Q.-004 primary run for all 8,025 ending pictures and `--check-stage-frames` for the six gameplay samples. Add `--check-state` to compare player and enemy records, rank and random state. With `--require-match` this last option also fails on the transient Stage 4 difference above.

## Three ships from power-on through the credits, 5 December 2026

The ST-V and Enhanced replay paths use the same stock arcade rules in this comparison. Each ship takes one credit through all six stages. Each edition matches JUET on all **133,472 individual awards**, including multiple awards on the same refresh. Every stage exit, the ending and the return from the credits occur on the cartridge refresh.

| Ship | Final score in all three | Matching awards per edition | Ending refresh | Credits exit refresh | Pixel-exact gameplay pictures |
| --- | ---: | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 3,011,730 | 39,695 | 114,052 | 119,439 | 110,326 / 110,850 |
| S.O.Q.-010 | 3,796,790 | 46,630 | 108,040 | 113,426 | 104,258 / 104,838 |
| S.O.Q.-025 | 4,290,670 | 47,147 | 108,508 | 113,899 | 104,231 / 105,028 |

The 0.4.24 Windows x64, Apple Silicon macOS and Linux x64 packages each replayed these three recordings in both editions. All 18 runs reproduced the stage scores, stage exit refreshes, ending and credits exit shown in the reference ledgers. Each edition matched all 133,472 individual awards and all 31 sampled pictures on each platform, including the three newly exact gameplay frames. [0.4.24 release and downloads](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/tag/v0.4.24)

Ten additional recordings also matched their outcomes, stage exits and all 449,016 awards in one desktop edition each. These include the shorter S.O.Q.-010 dodge recording and a control recording in which the last ship is lost.

The SCU now measures successive sprite-transfer services from the start of the transfer. Converting each service interval to whole nanoseconds separately let rounding accumulate and could make a texture appear early. The change restored complete gameplay pictures at refreshes 4,605 and 7,708 on S.O.Q.-004 and 3,464 on S.O.Q.-010. Every previously exact picture on all three recordings stayed exact, including the credits. Across the three recordings, 318,815 of 320,716 gameplay pictures and 16,148 of 16,164 ending and credits pictures match JUET at every RGB pixel on the same refresh.

Six gameplay pictures changed relative to development commit `084d896`. The other three changes were on S.O.Q.-010 refresh 19,125 (eight differing pixel positions down to one) and S.O.Q.-025 refreshes 5,092 (136 up to 147) and 73,538 (20 down to 12). Across all six pictures, differing pixel positions fell from 185 to 160. Across all gameplay the count fell from 50,048 to 50,023 out of 25,287,815,168 pixel positions. [Stage scores and picture counts](stock-score-replays/three-ship-clear-results.json) · [Every differing gameplay and credits picture](stock-score-replays/three-ship-gameplay-and-credits-pixels.csv.gz)

![Magnified gameplay crops with the previous build, current build, cartridge reference and individual differing pixels.](stock-score-replays/three-ship-transfer-comparison.png)

The new S.O.Q.-010 recording holds the final controller state of the existing dodge recording through the credits exit. Two independent cartridge playbacks agreed on the complete picture and state ledger. On desktop, the random-number generator reaches its next value one refresh early at 88,922. The displayed picture, score and game update counter agree there. The replay check reports the exact state difference and fails on any additional drift. [S.O.Q.-010 reference ledger](stock-score-replays/clear-010-dodge-juet-fields.csv.gz)

The largest remaining picture difference is on S.O.Q.-010 in Stage 6. JUET repeats its picture from refresh 91,575 on 91,576. The desktop displays the picture JUET shows on 91,577 one refresh early, changing 16,938 pixel positions. Both display the same picture again at 91,577. A separate change to startup timing reproduced this laser pattern on the correct refresh. It also brought the credits exit one refresh forward on S.O.Q.-010 and S.O.Q.-025, so that change was discarded.

![S.O.Q.-010 Stage 6 laser pattern on the original refresh, with the desktop picture and difference mask.](stock-score-replays/three-ship-stage6-timing.png)

Run the award, refresh and picture checkpoint checks in both editions with the prepared executable and cartridge.

```sh
python3 qa/stv_clear_scores.py "$STV_GAME" "$CARTRIDGE" \
  --recording clear-004-credits.tdr --recording clear-010-dodge-credits.tdr \
  --recording clear-025-credits.tdr
```

## Six-stage replay checks after the 0.4.23 release

The live Windows, macOS and Linux packages each reproduced the S.O.Q.-004 and S.O.Q.-025 clears, including all 86,842 score awards on the original refresh. Their ending scores were 3,011,730 and 4,290,670. The credits exited on refreshes 119,439 and 113,899. The Linux package also reproduced all 46,630 awards on the S.O.Q.-010 dodge clear at 3,796,790. [0.4.23 release and downloads](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/tag/v0.4.23)

On development, the SCU can split the two 16-bit video writes from a single work-RAM read across consecutive service visits. This restored two pixel positions in each of five credits pictures. Every other picture from power-on through credits exit stayed identical to 0.4.23 on both recordings. The 11 unequal ending and credits pictures now differ from the arcade reference at **1,512 pixel positions**, down from **1,522**. The exact-picture counts stay at **214,555 / 215,878** in gameplay and **10,767 / 10,778** in the ending and credits. Linux rendered every refresh from power-on, and macOS independently reproduced every ending and credits picture. [Per-recording results and changed refreshes](stock-score-replays/credits-halfword-results.json)

The full-clear regression now compares 15 gameplay values on every refresh from first play through ending entry, including position, lives, bombs, rank, random state and difficulty. All 15 matched JUET on 111,251 refreshes for S.O.Q.-004 and 105,427 for S.O.Q.-025. The score and scene also matched on every later refresh through the credits exit.

A new S.O.Q.-025 recording changes the shot button on 12 refreshes during the final boss. The original cartridge finished with **3,281,160** points, 250,000 fewer than the steering recording. ST-V Arcade on macOS and Enhanced on Linux each reached the ending on refresh **109,482** with all **46,195** awards and all six stage exits matching. The same recording also passed the standard score suite in macOS Enhanced. Two independent cartridge playbacks cross-checked 109,542 refreshes from power-on. [Controller recording](stock-score-replays/clear-025-boss-burst.tdr) · [Original award ledger](stock-score-replays/clear-025-boss-burst-juet-awards.csv.gz)

## Credits backdrop transfers on development after 0.4.22

The two six-stage clears retain all **214,555 pixel-exact gameplay pictures**, every scoring award and both credits exit refreshes from 0.4.22. On development, the 11 remaining unequal ending and credits pictures contain **1,522 differing pixel positions**, down from **1,702**. The exact-picture count stays at **10,767 / 10,778**. The reference and both desktop builds use original sprite timing and stock scoring.

| One-credit clear | Final score | Matching awards | Pictures unchanged before the ending, from power-on | Differing ending and credits pixels in 0.4.22 | On development |
| --- | ---: | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 3,011,730 | 39,695 | 114,051 | 771 | 735 |
| S.O.Q.-025 | 4,290,670 | 47,147 | 108,507 | 931 | 787 |

The SCU exposes a backdrop upload to the display at its 127-clock DMA service intervals. The transfer still finishes on the original cumulative clock. Three pictures improved by 268 pixel positions in total. Two became less accurate by 88 pixels in total. Linux cold replays compared every picture from power-on through the credits exit. Mac replays from just before the ending produced the same complete credits sequence, and the unequal pictures were compared directly with the cartridge images. S.O.Q.-010's dodge route also cleared on refresh 108,040 with 3,796,790 points and all 46,630 awards intact. [Changed pictures and replay results](stock-score-replays/credits-dma-service-results.json)

The regular score suite on development now checks the scene and score on every refresh from first play through the credits exit on S.O.Q.-004 and S.O.Q.-025. Through the ending refresh it also checks the stage number, update counter and ship state. A one-refresh deviation fails the check even when both recorded stage exits and the ending score still agree.

## Six-stage arcade comparison, 5 December 2026

ST-V Arcade and Terra Diver Enhanced Edition matched the JUET cartridge's score at every refresh from first play through the credits exit on two one-credit clears. Every scoring award had the original value, running total and refresh. The stage, update counter and remaining ships also matched on every refresh through the ending. Both editions ran both routes from power-on with original sprite timing and stock rules.

| Ship | Ending score in all three | Matching awards per edition | Ending refresh | Credits exit refresh | Exact gameplay pictures | Exact ending and credits pictures |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 3,011,730 | 39,695 | 114,052 | 119,439 | 110,324 / 110,850 | 5,381 / 5,387 |
| S.O.Q.-025 | 4,290,670 | 47,147 | 108,508 | 113,899 | 104,231 / 105,028 | 5,386 / 5,391 |

Across the two recordings, **214,555 of 215,878 gameplay pictures** and **10,767 of 10,778 ending and credits pictures** matched the arcade at every RGB pixel on the same refresh. Counting every picture from power-on, including boot, menus and transitions, gives **231,564 of 233,338**. The two desktop editions produced the same full picture sequence on each recording. The complete score and timing comparisons, picture counts and changed refreshes are in the [display timing results](stock-score-replays/vdp2-display-write-results.json).

VDP2 now latches display writes at their fractional SH-2 bus completion time. A write can land after the first visible dot of a row even when it began in the same scheduler slot. In the S.O.Q.-004 recording this restored three entire gameplay pictures, at refreshes 3,885, 46,986 and 73,554, and two credits pictures, at 116,288 and 116,474. All previously exact gameplay and credits pictures stayed exact. The remaining gameplay differences cover 23,809 pixel positions, down from 23,824. In the ending and credits, two partially matched backdrops each recovered another 68 pixels. The total there fell from 1,849 differing pixel positions to 1,702.

The S.O.Q.-010 dodge recording scored **3,796,790** on refresh **108,040**, with all **46,630** awards on the cartridge refresh. A separate sound-bank timing experiment corrected the opening HUD on S.O.Q.-004 and S.O.Q.-025 but lost the last S.O.Q.-010 ship in Stage 6. Another version cleared the dodge recording on time with a ten-point score shortfall. Development retains the verified sound timing.

The 0.4.22 launcher calls this version Arcade (ST-V). The published Windows, macOS and Linux packages each completed both recordings, exercising the stock ST-V and legacy Enhanced replay paths. They matched all 86,842 awards per platform and the original stage and credits timings. Linux also passed the 46,630-award S.O.Q.-010 dodge recording. [Production release and packages](https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/tag/v0.4.22)

The full-clear score test now compares original RGB pictures at all six stage exits, the ending and the credits exit on both extended recordings. It also checks the three corrected gameplay pictures on S.O.Q.-004. Run both editions in the QA Python environment with Pillow, the prepared arcade executable and cartridge.

```sh
python3 qa/stv_clear_scores.py "$STV_GAME" "$CARTRIDGE" \
  --recording clear-004-credits.tdr --recording clear-025-credits.tdr
```

## Arcade credits page timing in 0.4.17, 4 December 2026

ST-V Arcade and Terra Diver Enhanced Edition each matched **10,765 of 10,778 ending and credits pictures (99.879%)** on the same refresh as JUET. All 7,137 pictures that matched in 0.4.16 still match. Both recordings now leave the credits on the original refresh.

| One-credit clear | Final score in all three | Credits pictures matched in 0.4.16 | Credits pictures matched on development | Credits exit on development and JUET |
| --- | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 3,011,730 | 3,553 / 5,387 | 5,379 / 5,387 | 119,439 |
| S.O.Q.-025 | 4,290,670 | 3,584 / 5,391 | 5,386 / 5,391 | 113,899 |

Ten full clears from the 0.4.17 packages passed. Windows x64, macOS on Apple Silicon and Linux x64 each ran the S.O.Q.-004 and S.O.Q.-025 recordings through the credits. Each matched the final score, all six stage exits and the credits exit on the original refresh. Sampled gameplay and credits screenshots also matched the verified build. Linux also ran two S.O.Q.-010 recordings, scoring 3,796,790 and 3,796,660 points, in both ST-V Arcade and Enhanced. Every recorded scoring award matched the reference on its original refresh in all ten packaged runs. [Release package checksums](https://github.com/TheShmupDev/terra-diver-enhanced-edition/blob/87a5fbc5961fbc3ef5dcaaed6d7f89d6759ae00c/.github/release.sha256)

The first new backdrop on S.O.Q.-025 is a 96,000-byte upload from high work RAM to VDP2. The arcade can cross a vertical blank while the SH-2 is still assembling the page. On development the SH-2 runs on its instruction clock throughout page drawing and the display wait. The SCU transfers the backdrop in bursts so the renderer sees the portion that has arrived when each row is scanned.

Every picture before the ending matched 0.4.16 in four cold replays, covering both ships and both editions. Gameplay therefore retains **214,552 of 215,878** pixel-identical pictures across all six stages. The 13 differing ending pictures contain **1,849 differing pixel positions** in total per edition. The per-refresh results include their bounds and the scores from the full replay suite. [Credits timing and score results](stock-score-replays/credits-page-timing-results.json)

The score suite also checks the exact refresh that each extended recording leaves the credits. Run `python3 qa/stv_clear_scores.py "$STV_GAME" "$CARTRIDGE"` with the prepared cartridge and arcade executable. To repeat the S.O.Q.-004 picture comparison directly against the original, use the QA Python environment and the local reference media.

```sh
python3 qa/stv_player_score.py "$CORE" "$BIOS_DIR" "$ROM_ZIP" "$STV_GAME" "$CARTRIDGE" \
  qa/stock-score-replays/clear-004-credits.tdr --max-credits-exit-drift 0 \
  --picture-range 114052 119438 1 --require-exact-pictures 5379 --max-differing-pixels 850
```

## Six-stage gameplay pictures and ending scores, 4 December 2026

ST-V Arcade and Terra Diver Enhanced Edition each matched **214,552 of 215,878 gameplay pictures (99.386%)** against the Japanese JUET 960821 cartridge in Beetle Saturn. The same two one-credit clears previously had 3,060 differing pictures. They now have **1,326**, with 2,024 pictures recovered and 290 previously exact pictures now differing. Both editions rendered identical pictures across both complete recordings on macOS and Linux, including the ending and credits.

| Stage | S.O.Q.-004 gameplay pictures | Differed before | Differ now | S.O.Q.-025 gameplay pictures | Differed before | Differ now |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 12,394 | 171 | 76 | 12,398 | 266 | 122 |
| 2 | 14,234 | 106 | 38 | 12,852 | 130 | 64 |
| 3 | 16,842 | 183 | 41 | 16,382 | 116 | 57 |
| 4 | 13,539 | 60 | 18 | 13,881 | 201 | 92 |
| 5 | 12,854 | 153 | 70 | 12,847 | 282 | 108 |
| 6 | 40,987 | 636 | 286 | 36,668 | 756 | 354 |
| **Total** | 110,850 | 1,309 | 529 | 105,028 | 1,751 | 797 |

Each gameplay picture was compared at its original refresh, at 352 × 224 with original sprite timing. Across 17,021,548,544 RGB pixel positions, differences went from 95,532 to **23,824**. Of the 1,326 pictures that still differ, 948 have ten or fewer differing pixels and 169 differ at one pixel. The largest remaining difference is 1,588 pixels. The ledger records every previously or currently differing refresh, its pixel count, bounds and both current RGB hashes. [Per-refresh pixel differences](stock-score-replays/six-stage-gameplay-pixel-differences.csv.gz) · [Per-stage counts and build hashes](stock-score-replays/gameplay-clear-results.json)

At S.O.Q.-004 refresh 27,677, all 3,749 previously incorrect pixels in the Stage 2 boss effect match. The game reads its sprite priority from stack data left behind by a cartridge-to-sprite-memory transfer interrupt. JUET completes the start-register write four SH-2 bus clocks after issue, giving the guest time to push a return address. Using that completion time restores the original draw order. The desktop also uses the fractional SH-2 clock when checking and scheduling controller events.

![Stage 2 boss effect before and after, with the JUET reference and the changed pixels in white](stock-score-replays/six-stage-boss-draw-order.png)

At S.O.Q.-025 refresh 84,869, rewriting the NBG3 vertical scroll register halfway through the picture restarts the HUD at row 166. The previous compositor kept counting down the screen. Matching the VDP2 counter restores all 2,041 differing pixels. Disabling just NBG3 on both machines removed the difference in the earlier build. The corrected renderer tracks scroll-register reloads for both NBG2 and NBG3, including writes that repeat the current register value. On the corresponding S.O.Q.-004 refresh 88,964, the difference fell from 1,967 pixels to 67.

One remaining Stage 1 mismatch is a sprite texture on S.O.Q.-004 refresh 4,796. JUET starts uploading the texture about 2,440 SH-2 clocks earlier. In a separate experimental build, handling the preceding VDP2 background-transfer interrupt immediately reduced the difference from 1,588 to 52 pixels. That build lost the last ship on the S.O.Q.-010 dodge recording at 2,303,880. The verified build preserves the arcade clear on that recording.

The SH-2 now uses instruction timing throughout the gameplay scene dispatcher and handles controller-register accesses at their actual bus time. A work-RAM transfer into VDP1 sprite memory now costs drawing time at the device visits it overlaps. On one Stage 1 trace, all 93 sprite commands had the original cycle costs, but the old transfer handling moved a fetch by 566 clocks. At S.O.Q.-025 refresh 9,680, the explosion has 494 differing pixels, down from 622 in the original comparison.

![Stage 1 explosion before and after, with the JUET reference and the 494 remaining differing pixels in white](stock-score-replays/six-stage-sprite-comparison.png)

The sound CPU now advances between the 44.1 kHz samples when the main CPU reads or writes sound memory. The previous scheduler could acknowledge a sound command one refresh early on the S.O.Q.-010 Stage 6 dodge. The cartridge checks that acknowledgement before advancing gameplay.

### One-credit ending score checks

The 10 recordings played from power-on with Normal difficulty, two starting spares and the original bomb rules. The arcade reference and both desktop editions agreed on all six stage-exit refreshes and scores, the ending refresh, and every individual award's refresh, value and running total. That is **443,478 matching awards per edition**. The five additional S.O.Q.-004 and S.O.Q.-025 recordings branch in Stage 6. The S.O.Q.-010 recordings cover a third ship. Its level and dodge routes differ on two controller refreshes in Stage 6 and have the same final score with different award sequences. Each additional reference ledger was cross-checked against a second power-on playback of the cartridge. Both desktop editions ran all ten score recordings on Linux. The two original clears and all three S.O.Q.-010 clear recordings also ran in both editions on macOS.

| Recording | Ending refresh | Final score in all three | Matching awards per edition |
| --- | ---: | ---: | ---: |
| [S.O.Q.-004 original clear](stock-score-replays/clear-004-credits.tdr) | 114,052 | 3,011,730 | 39,695 |
| [S.O.Q.-025 original clear](stock-score-replays/clear-025-credits.tdr) | 108,508 | 4,290,670 | 47,147 |
| [S.O.Q.-004 alternate](stock-score-replays/clear-004-alternate.tdr) | 113,508 | 3,012,610 | 39,783 |
| [S.O.Q.-004 shot release](stock-score-replays/clear-004-boss-release.tdr) | 114,045 | 3,011,520 | 39,674 |
| [S.O.Q.-025 steering route](stock-score-replays/clear-025-steer.tdr) | 109,469 | 3,531,160 | 46,196 |
| [S.O.Q.-025 bolt route](stock-score-replays/clear-025-bolt.tdr) | 110,745 | 4,272,990 | 44,931 |
| [S.O.Q.-025 boss dodge](stock-score-replays/clear-025-boss-dodge.tdr) | 109,487 | 3,530,950 | 46,175 |
| [S.O.Q.-010 level route](stock-score-replays/clear-010-level.tdr) | 108,040 | 3,796,790 | 46,630 |
| [S.O.Q.-010 dodge route](stock-score-replays/clear-010-dodge.tdr) | 108,040 | 3,796,790 | 46,630 |
| [S.O.Q.-010 final boss steering route](stock-score-replays/clear-010-final-steer.tdr) | 108,043 | 3,796,660 | 46,617 |

On the two original clears, all 15 tracked gameplay values agreed on every refresh from first play through ending entry. The credits exited on refresh 119,437 for S.O.Q.-004 and 113,897 for S.O.Q.-025, compared with 119,439 and 113,899 on JUET. Of the 10,778 ending pictures, 7,137 matched the arcade reference. The build with 3,060 differing gameplay pictures matched 8,341 ending pictures and exited one refresh early on each clear.

The S.O.Q.-010 shot-release control also reached the same game-over on all three at refresh 106,674 with 2,772,360. All 46,185 individual awards and the five completed stage exits matched. [Game-over recording](stock-score-replays/game-over-010-shot-release.tdr)

Run the score suite from the repository root using the QA Python environment with Pillow installed, a prepared JUET cartridge and the ST-V executable. Each run uses a temporary profile and checks the controller and reference-ledger hashes. The suite exits with a failure when any recording differs. To select one case, add `--recording clear-010-final-steer.tdr --edition enhanced`.

```sh
python3 qa/stv_clear_scores.py "$STV_GAME" "$CARTRIDGE"
```

## Two six-stage clears through the end of the credits, 4 December 2026

ST-V Arcade and Terra Diver Enhanced Edition each played both recordings from power-on using the stock arcade rules. Every individual scoring write matched JUET in amount, running total and video refresh, including multiple awards on one refresh. Every stage exit and the first refresh of the ending also matched. The extended recordings keep the original controller inputs and run until JUET leaves the credits. [S.O.Q.-004 replay](stock-score-replays/clear-004-credits.tdr) · [S.O.Q.-025 replay](stock-score-replays/clear-025-credits.tdr)

| Stage exit | S.O.Q.-004 refresh | Score in all three | S.O.Q.-025 refresh | Score in all three |
| --- | ---: | ---: | ---: | ---: |
| 1 | 15,196 | 119,640 | 15,480 | 173,400 |
| 2 | 29,501 | 331,320 | 28,403 | 675,710 |
| 3 | 46,429 | 687,410 | 44,870 | 1,338,920 |
| 4 | 60,041 | 920,410 | 58,824 | 1,668,950 |
| 5 | 72,978 | 1,304,520 | 71,753 | 2,111,690 |
| 6 | 114,051 | **3,011,730** | 108,507 | **4,290,670** |

JUET streams the artwork between credit pages through a ring-buffer decompressor. The desktop editions now use the SH-2 instruction and memory-bus timing for that work. On S.O.Q.-004 the credits previously finished 15 refreshes late, and on S.O.Q.-025 they finished 13 late. They now finish one refresh early on both routes.

| Per edition, with original sprite timing | S.O.Q.-004 | S.O.Q.-025 |
| --- | ---: | ---: |
| Individual awards matching JUET | 39,695 / 39,695 | 47,147 / 47,147 |
| Ending starts, all three | 114,052 | 108,508 |
| Credits exit, JUET / desktop | 119,439 / 119,438 | 113,899 / 113,898 |
| Pixel-identical gameplay pictures | 109,541 / 110,850 | 103,277 / 105,028 |
| Pixel-identical ending pictures, previous build | 2,482 / 5,387 | 2,905 / 5,391 |
| Pixel-identical ending pictures, development | 4,617 / 5,387 | 3,724 / 5,391 |

Each picture comparison checks every unfiltered RGB pixel at the same numbered refresh. The ending includes every refresh from entry through the last original credit page. Across the two recordings the timing change restored 3,263 ending pictures and 309 previously matching pictures differed, a net gain of **2,954**. Both Linux editions produced identical pictures. The regular macOS executable reproduced all individual awards, every recorded state sample and all 329 screenshots checked against Linux. [Stage-by-stage picture counts and executable hashes](stock-score-replays/ending-fidelity-results.json)

To repeat the score and credits checks for S.O.Q.-004, the following command also compares 102 ending pictures at 53-refresh intervals. For S.O.Q.-025, use `clear-025-credits.tdr`, range `108508 113899 53` and a minimum of `68` matching pictures. Add `--enhanced` to run Enhanced with the same arcade rules.

```sh
python3 qa/stv_player_score.py "$BEETLE_CORE" "$BIOS_DIR" "$JUET_ZIP" "$STV_GAME" "$CARTRIDGE" \
  qa/stock-score-replays/clear-004-credits.tdr --max-credits-exit-drift 1 \
  --picture-range 114052 119439 53 --require-exact-pictures 87
```

## Ship launch and Stage 1 entry, 4 December 2026

On local development, ST-V Arcade and Terra Diver Enhanced Edition matched every 352 × 224 RGB picture from the start of the ship launch to Stage 1 loading. Each of the three Sega pilots ran from power-on with **Reduce sprite lag (Arcade)** off, which selects original sprite timing. JUET's launch loop now uses SH-2 instruction and bus timing while preparing the animated picture, then returns to its usual display wait.

| Input during launch | Refreshes compared | Exact pictures before, per pilot | Exact pictures after, per pilot | Stage 1 starts loading, before → after | JUET |
| --- | ---: | ---: | ---: | ---: | ---: |
| Let the sequence play | 2,362–3,314 | 81 / 953 | 953 / 953 | 3,314 → 3,315 | 3,315 |
| Press shot on refresh 2,700 | 2,362–2,718 | 93 / 357 | 357 / 357 | 2,719 → 2,719 | 2,719 |

At refresh 2,700 on S.O.Q.-010, 10,610 pixels changed to the correct values, including the countdown and exhaust. On the skipped route, the first HUD picture at refresh 2,802 differs by 625 pixels on S.O.Q.-010 and 766 pixels on S.O.Q.-004 and -025. This picture previously matched on -004 and -010. Across 1,800 opening gameplay updates per pilot, all 5,400 timings and recorded gameplay states still matched. Whole-picture matches went from 1,735 to 1,738 on S.O.Q.-004, 1,752 to 1,749 on S.O.Q.-010 and 1,741 to 1,744 on S.O.Q.-025. The older worst-frame pixel limits still fail for S.O.Q.-004 and S.O.Q.-010.

The S.O.Q.-010 full-credit recording also reproduced a Stage 6 scoring difference in the previous local build. JUET awarded a 10-point hit on refresh 78,798 and the previous build awarded it one refresh later. That build ended on 1,976,790 points. With the launch timing change, all 35,279 awards arrived on JUET's refreshes and game over appeared on refresh 83,242 at 1,976,800.

Across four stock one-credit recordings, macOS ST-V Arcade and Windows Enhanced each reproduced all 155,014 score awards on the original refresh, with the same amount and running total. The replays covered 390,348 refreshes, two game overs and two clears. All recorded stage exits, player state, random state and final scores matched. On the S.O.Q.-010 route, Stage 6 improved from 6,146 to 10,530 pixel-exact pictures out of 10,686.

For three of those recordings, every gameplay picture was compared at its original refresh. A match requires the same picture dimensions and identical RGB values at every pixel. The capture used for this count also matched all 73 screenshots taken independently by the regular executables. [Per-stage results, recording hashes and build hashes](stock-score-replays/launch-fidelity-results.json)

| Recorded credit | Gameplay pictures | Exact before | Exact after | Net change |
| --- | ---: | ---: | ---: | ---: |
| S.O.Q.-004 clear, macOS ST-V Arcade | 110,850 | 109,557 | 109,541 | −16 |
| S.O.Q.-010 game over, Windows Enhanced | 80,037 | 74,657 | 79,051 | +4,394 |
| S.O.Q.-025 clear, Windows Enhanced | 105,028 | 103,274 | 103,277 | +3 |
| **Total** | **295,915** | **287,488 (97.15%)** | **291,869 (98.63%)** | **+4,381** |

Run the launch regression with `python3 qa/stv_accuracy.py launch BINARY CARTRIDGE --ship 1`. Ships 1, 2 and 3 select S.O.Q.-004, -010 and -025. Add `--skip` for the shot input or `--enhanced` for Enhanced Edition. The test checks the launch and stage-loading boundaries and hashes every RGB picture in order.

## One-credit Stage 6 score comparison, 3 December 2026

The two S.O.Q.-004 controller recordings use Normal difficulty, two starting spares and one coin. They extend the earlier moving credit with normal shot and movement inputs through the final boss. A controller search tried different dodges on the cartridge. To verify each route, the finished recording plays continuously from power-on through the ending. The two recordings first differ at controller offset 106,784 in Stage 6. [First recording](stock-score-replays/clear-004.tdr) · [Second recording](stock-score-replays/clear-004-alternate.tdr)

| Stage exit | First recording score | Second recording score |
| --- | ---: | ---: |
| 1 | 119,640 | 119,640 |
| 2 | 331,320 | 331,320 |
| 3 | 687,410 | 687,410 |
| 4 | 920,410 | 920,410 |
| 5 | 1,304,520 | 1,304,520 |
| 6 | 3,011,730 | 3,012,610 |

On the first recording, packaged v0.4.12 ST-V Arcade and Terra Diver Enhanced Edition on macOS matched the cartridge's score on every one of the 111,251 refreshes from the first playable frame to the ending at 114,052. All six stage exits occurred on the same refresh. Position, controller state, lives, bombs, random state and the gameplay update counter also matched throughout. A separate cold run of packaged Enhanced on Linux reproduced the result with all three default bomb rules enabled.

The first credit contains 39,695 individual awards over 22,776 scoring refreshes. The packaged Linux versions of ST-V Arcade and Enhanced with stock rules matched each award in amount, running total and refresh. The arcade score observer agreed with a second run on the unmodified reference core on all 114,112 field-end samples. [Individual JUET score awards](stock-score-replays/clear-004-juet-awards.csv.gz)

On the second recording, the packaged macOS versions of ST-V Arcade and Enhanced each reproduced all 22,926 field-end score changes and all six stage exits on the same refreshes as JUET. All three reached the ending on refresh 113,508 with 3,012,610 points. [Results, executable hashes and recording hashes](stock-score-replays/clear-004-score-results.json)

In the 352 × 224 picture comparison, all three desktop runs matched 12 of 13 sampled Stage 6 and ending pictures, including the final score screen. The difference was in the text fade after the ending began. A frame-by-frame ST-V check from refresh 114,040 through 114,112 matched 70 of 73 pictures. The same 4,785 text pixels differed on refreshes 114,100–114,102. The text became visible two refreshes later on desktop and matched at full brightness on 114,103.

The following check boots both the JUET cartridge and a desktop edition. It requires the same pilot, equal scores at all six stage exits and an equal score at the Stage 6 ending. The report also gives the refresh of each exit and the first differing score change. Add `--enhanced` to check Terra Diver Enhanced Edition with the tape's arcade rules.

```sh
python3 qa/stv_player_score.py "$BEETLE_CORE" "$BIOS_DIR" "$JUET_ZIP" "$STV_GAME" "$CARTRIDGE" \
  qa/stock-score-replays/clear-004.tdr --require-stage-scores
```

## S.O.Q.-025 Stage 6 scoring experiment, 3 December 2026

On the S.O.Q.-025 controller recording, JUET clears Stage 6 with 4,290,670 points on refresh 108,508. The regular desktop game loses its credit in Stage 5 at 1,844,100. Four display waits in Stage 5 are sufficient to account for the difference in the ending on this recording. [Controller recording](stock-score-replays/moving-025.tdr)

In two independent runs from power-on, a diagnostic build gave the master SH-2 extra time on entry to the JUET display-wait routine at `0605D9CA`. It added 1,400 clocks on Stage 5 updates 5,170 and 5,171, and 5,000 clocks on updates 5,888 and 5,892. Each wait then crossed the same VBlank-out interrupt as the arcade reference. These four artificial delays isolate the timing error. A general correction has to reproduce the deadlines from the underlying hardware activity. Nearby updates 5,156 and 5,194 already reach the wait on the correct side of the interrupt.

With the original one-credit controller recording and stock rules, ST-V Arcade and Enhanced each matched all 47,147 individual score changes in amount, running balance and video refresh. Stage 5 ended on refresh 71,753 at 2,111,690 points. The final stage exit was on 108,507 and the ending appeared one refresh later. Both diagnostic runs used the ordinary guest score, random state and life counter. [Individual JUET awards](stock-score-replays/moving-025-juet-awards.csv.gz)

## Arcade pilot selection, sprites and stock scoring, 3 December 2026

ST-V Arcade and Terra Diver Enhanced Edition now use the cartridge's blocking artwork transfer costs during pilot selection. All 361 pictures from refresh 2,040 through 2,400 matched JUET pixel for pixel for each pilot in both editions, up from 93 of 361. The selection animation starts at refresh 2,095. The S.O.Q.-010 picture at refresh 2,200 went from 5,081 differing pixels to zero.

JUET takes 6,400 SH-2 clocks to transfer the 1,600-byte ship frame at cartridge address `02C05DC8`. It takes 4,096 clocks per 1,024-byte effect tile at `02C49998` and `02C49D98` on the S.O.Q.-004 route. Servicing these completions at the first eligible interrupt check lets the cartridge determine sprite order and read the controller on the expected update. The two effect tiles share a destination slot across pilots. The implementation identifies the measured transfers using their end addresses and the animation table in the P1 sprite object. The [SCU test](stv_sprite_dma.cpp) covers partially completed transfers, checks the interrupt on either side of each deadline and exercises the ordinary schedule with an adjacent tile and a different animation table.

| Opening gameplay, per edition | Differing pixels before | Differing pixels after | Fully matching pictures after |
| --- | ---: | ---: | ---: |
| S.O.Q.-004 | 58,800 | 58,800 | 1,693 / 1,800 |
| S.O.Q.-010 | 34,972 | 19,661 | 1,726 / 1,800 |
| S.O.Q.-025 | 51,773 | 51,773 | 1,695 / 1,800 |
| All pilots | 145,545 | 130,234 | 5,114 / 5,400 |

Correcting the beam's draw order on S.O.Q.-010 update 1,240 reduced the difference from 3,283 pixels to 479. Across the opening gameplay replay, 47 pictures improved and every other picture kept its previous pixel count. Timing, position, ship, lives, bombs, score, rank and RNG matched on all 5,400 updates per edition. Stage 1 starts at refresh 2,805 on all three opening routes. The [opening regression limits](stv-short-replay.json) cover the pilot selection checkpoints and all 1,800 gameplay pictures for each ship.

The launch animation remains a separate timing gap. Of 432 pictures from refresh 2,380 through 2,811, 166 matched on S.O.Q.-004, 168 on S.O.Q.-010 and 166 on S.O.Q.-025. A trial that timed the flight dispatcher instruction by instruction matched all 432 S.O.Q.-010 launch pictures but ended its stock credit at 720,180 in Stage 3. The development build retains the timing that reaches Stage 5 with 1,479,910.

| Stock moving credit | Consecutive exact individual awards | First differing award | Native final score |
| --- | ---: | --- | ---: |
| S.O.Q.-004 | 32,893 of 32,893 | Entire credit matches | 1,619,490 |
| S.O.Q.-010 | 27,115 | 10 points on native refresh 64,720 and JUET refresh 64,721 | 1,479,910 |
| S.O.Q.-025 | 27,515 | 10 points on native refresh 64,091 and JUET refresh 64,093 | 1,844,100 |

On the [S.O.Q.-004 tape](stock-score-replays/moving-004.tdr), the previous build matched 8,495 individual awards and ended at refresh 38,230 with 509,560 points. It fell one gameplay update behind at 37,232. JUET made two 10-point awards at 37,234, and the previous build issued both at 37,236. The updated credit matches every award in order, amount, running balance and refresh and ends at JUET refresh 84,306. On all 81,101 gameplay refreshes across the six stages, both editions also matched the JUET scene, score, stage, gameplay update counter and selected ship. The S.O.Q.-010 and S.O.Q.-025 stock runs still diverge in Stage 5.

On macOS, ST-V Arcade matched 38 of 40 selected S.O.Q.-004 pictures from the first scoring divergence through game over. Refreshes 37,232 and 37,235 differed by 12 and seven pixels respectively. The Enhanced Edition check on the two other moving credits matched 2,017 of 2,081 sampled S.O.Q.-010 pictures and 1,958 of 2,074 sampled S.O.Q.-025 pictures across Stages 1–5.

The [S.O.Q.-004 award reference](stock-score-replays/moving-004-juet-awards.csv.gz) was recorded from the unmodified Japanese cartridge. The score observer and a second run using the pristine reference core agreed on all 84,366 field-end RAM samples. The following commands replay the complete credit and check every award. Add `--enhanced` to the game command to check Terra Diver Enhanced Edition.

```sh
out=$(mktemp -d)
build/stv/TerraDiverSTV --headless --cartridge private/variants/stv/cartridge.bin \
  --play-replay qa/stock-score-replays/moving-004.tdr --settings qa/original-video.ini --save - \
  --out "$out" --watch 060bda30:060bda33 --progress "$out/credit.trace" \
  --progress-keep field-end,0608da80:2,060bda30:4,0608db98:4,060bd9a8:4,060bd9f6:2 \
  > "$out/replay.log" 2>&1
python3 qa/stv_award_writes.py "$out/replay.log" "$out/credit.trace" "$out/awards.csv" \
  --reference qa/stock-score-replays/moving-004-juet-awards.csv.gz
```

## Arcade sprite texture timing, 3 December 2026

ST-V Arcade and Enhanced now advance VDP1 drawing to the preceding 263-clock drawing service when the SCU delivers a sprite texture write. This models when the JUET reference samples the new texture during an active draw. Ordinary CPU writes still use their bus timestamps. The interval comes from Beetle Saturn's VDP1 scheduler. These measurements use original sprite timing (Reduce sprite lag off) and stock rules.

The opening replay in `qa/stv_accuracy.py` compares all 352 × 224 RGB pixels on each of the first 1,800 gameplay updates for each pilot. The before build includes the BIOS artwork change below. Both editions produced the following results independently.

| Pilot | Differing pixels before | Differing pixels after | Pictures improved | Pictures worsened |
| --- | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 62,309 | 58,800 | 58 | 0 |
| S.O.Q.-010 | 37,021 | 34,972 | 36 | 0 |
| S.O.Q.-025 | 55,240 | 51,773 | 44 | 0 |
| Total | 154,570 | 145,545 | 138 | 0 |

Of 5,400 opening pictures, 5,104 now match every reference pixel, up from 5,103. S.O.Q.-010 update 1,504 gained the exact match. All 5,400 updates matched JUET on timing, player position, ship, lives, bombs, score, rank and RNG state. The older short-replay acceptance limits still fail on both builds, including the S.O.Q.-010 pilot-selection picture at refresh 2,200 and its worst gameplay picture at update 1,240.

The remaining beam drawn over the explosion on S.O.Q.-010 update 1,240 can be traced back three updates. At update 1,237, guest instruction `0600F5E4` reads a stack slot at `060FFF24` before the routine has initialized it. JUET reads `20200000` and the port reads zero. At update 1,238 only one of 208 submitted sprite depths differs. The beam gets depth zero on JUET and `01C1` on the port. Both fetch the same 212 VDP1 command addresses, with command `0120` fifth on JUET and 186th on the port. The native DMA interrupt handler used the same stack slot just before the calculation. Its timing is a separate open issue.

The [moving S.O.Q.-010](stock-score-replays/moving-010.tdr) and [moving S.O.Q.-025](stock-score-replays/moving-025.tdr) credits were also sampled every 30 shared gameplay refreshes within each stage, plus the last refresh and selected comparison points. Exact pictures rose from 2,016 to 2,017 of 2,081 on S.O.Q.-010 and from 1,955 to 1,958 of 2,074 on S.O.Q.-025. The newly exact refreshes were 34,255 on S.O.Q.-010 and 10,552, 35,448 and 59,477 on S.O.Q.-025, covering Stages 1, 3 and 5. All previously exact samples stayed exact. ST-V Arcade on Linux and Enhanced on macOS produced identical RGB hashes on all 4,155 samples. A separate ST-V check revisited 102 selected Stage 6 refreshes on a held-lives S.O.Q.-004 route. Differing pixels fell from 39,118 to 36,923 across those refreshes.

Full-credit checks from power-on for all three pilots reproduced the pre-change per-refresh gameplay traces and individual score awards in both editions. The known normal-lives Stage 5 control divergence described below persists.

## Arcade startup and artwork timing, 3 December 2026

The Japanese cabinet BIOS wrote 50,784 artwork bytes to VDP1 sprite RAM on refreshes 1,161–1,166. The JUET trace measured 11 SH-2 clocks between successive literal writes and 42 between successive copies from previously decoded sprite data. Both editions now use these two timings when the BIOS writes to sprite RAM. At refresh 1,423 this takes the picture from 9,459 differing pixels to an exact match.

The comparison started at power-on with the [S.O.Q.-010 controller recording](stock-score-replays/moving-010.tdr). It sampled every refresh through 1,500, then every fifth starting at 1,501, plus 3,100. ST-V Arcade and Enhanced with stock rules produced identical pictures through their respective launchers. Of 1,821 samples, 23 had different output widths between the port and reference and were excluded from the pixel totals. Each remaining picture was compared on the same numbered refresh using original video settings.

| Across 1,798 comparable startup and opening pictures | Before | After |
| --- | ---: | ---: |
| Pictures matching every RGB pixel | 1,491 | 1,499 |
| Differing pixel positions | 3,009,192 | 2,856,201 |

All previously exact pictures stayed exact. Of the pictures that previously differed, 70 improved and 58 had more differing pixels. The cabinet diagnostics now check three of the newly exact refreshes (1,423, 1,561 and 1,766) with the desktop Reduce sprite lag option both on and off.

The separate opening-gameplay test covers the first 1,800 updates for each of the three pilots. Both editions matched JUET on all 5,400 updates for timing, position, ship, lives, bombs, score, rank and random-number state. The number of pixel-exact gameplay pictures stayed at 5,103. Across 425,779,200 pixel comparisons, differing pixels increased from 154,539 to 154,570.

Full-credit replays in both editions reproduced the three normal-lives final scores below. S.O.Q.-010 matched the first 27,115 JUET score awards and S.O.Q.-025 matched the first 27,515, including the refresh on which each award appeared. The later Stage 5 divergence persists.

## Current normal-lives replay results, 3 December 2026

Build `feaecda` limits the calibrated copy timing to the measured Stage 4 and Stage 5 cartridge ranges. On S.O.Q.-010 this restored the credit from game over in Stage 3 at **831,240** on refresh **41,422** to Stage 5 at **1,479,910** on refresh **65,218**. The combined scanout and overlay build `1a913bd` had moved award 11,341 one refresh early. The corrected build reproduces the first 27,115 JUET awards by amount, resulting score and absolute refresh. ST-V Arcade, Enhanced with stock rules, and Enhanced with its default bomb rules reproduced that award sequence and final score. [Regression capture for the intermediate development build](stock-score-replays/stage5-integrated-check.json)

The unchanged S.O.Q.-025 recording contains one coin, one start and two spare ships on Normal. Both editions booted separately and ran all 108,568 refreshes through `port.py play`. Their per-refresh RAM, RGB hashes and individual award files match each other byte for byte. The same files also matched across builds `4e29a90`, `934a7eb` and `feaecda`. The reference used the JUET 960821 cartridge in Beetle Saturn. [Tape](stock-score-replays/moving-025.tdr) · [Exact results and build, replay and reference identifiers](stock-score-replays/stage5-verified-check.json)

| S.O.Q.-025 event | JUET | ST-V Arcade and Enhanced, each |
| --- | ---: | ---: |
| Stage 4 exit | 1,668,950 at 58,824 | 1,668,950 at 58,824 |
| First playable Stage 5 refresh | 58,906 | 58,906 |
| Award 27,516, +10 for 1,831,540 | 64,093 | 64,091 |
| End of the credit | Ending at 108,508 with 4,290,670 | Game over at 65,254 with 1,844,100 |

All four native stage exits matched JUET in score and refresh. The first 27,515 individual awards matched. The update counter first differed at refresh 21,400 in Stage 2. On refresh 64,090, the port first used a different pad value and moved the ship on the Stage 5 route. Its field-end score first differed at 64,091.

Of 61,857 shared gameplay refreshes, **59,026** pictures match every RGB pixel and 2,831 differ at 81,415,312 pixel positions in total. The first picture difference is 134 text pixels at 3,207. The S.O.Q.-025 Stage 4 picture first differs at refresh 45,137, with 28 pixels on rows 35–36 between x = 131 and x = 149. S.O.Q.-010's first Stage 4 difference remains seven pixels on row 33 at refresh 46,128. Another 43,171 original gameplay pictures had no live native counterpart. Native Stage 5 clear, Stage 6 and the ending remain unverified. [Pixel counts and bounds for each differing gameplay picture](stock-score-replays/moving-025-verified-pixel-differences.csv.gz)

| Other stock routes in ST-V Arcade | Shared gameplay pictures | Pixel-exact | First different picture | Final native score |
| --- | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 35,267 | 33,364 | 2,927 | 509,560 |
| S.O.Q.-010 | 62,099 | 59,957 | 2,927 | 1,479,910 |

Compared with the earlier `9e6d181` benchmark, S.O.Q.-025 has one additional shared gameplay picture, the same number of exact pictures and 1,998 more differing pixel positions. S.O.Q.-004 gained one exact picture and S.O.Q.-010 lost three. To isolate the loader from the separately merged scanout changes, a control build kept the same scanout implementation and disabled the overlay timing change. With the scanout held fixed, S.O.Q.-010 matched the same 59,957 gameplay pictures in both builds. Nine pictures changed between them, all of which already differed from JUET.

At Stage 5 update 5,170, the port reached the display wait 43.6 µs before its VBlank-out handler. JUET reached it 664 SH-2 clocks after the handler. The instrumented port reproduced the stock picture hashes on both 64,090 and 64,091. The pictures matched at 64,090 and differed by 31,681 pixels at 64,091.

The award checker can also guard the known exact portion of a credit. For an S.O.Q.-010 log from the launcher command below, use `--reference qa/stock-score-replays/moving-010-juet-awards.csv.gz --require-exact-prefix 27115`. For S.O.Q.-025 use its reference and 27515. It still reports the first difference across the full credit. Omitting the prefix option checks complete equality.

## Stage overlay timing in isolation, 3 December 2026

With the overlay timing change on build `2e1063e`, ST-V Arcade and Terra Diver Enhanced Edition enter Stage 5 at update 0 on refresh **58,906**, with **1,668,950** points, exactly as JUET does. The previous build entered one refresh late. The stage loader copies one byte from uncached cartridge ROM to high work RAM every 24 SH-2 clocks. JUET took 49,152 clocks for each of 28 uninterrupted 2,048-byte spans. That build budgets 838 ns per loop iteration at the 352-dot clock, including its 400 ns branch.

Both editions replayed all 108,568 refreshes of the same single-credit tape from power-on through the regular game launcher. The fresh JUET reference cleared all six stages. The two native runs produced identical field traces, RGB hashes and individual award lists. All four stage exits, subsequent stage entries and clear scores matched JUET. The first **27,515** individual awards also matched in amount, balance and refresh. [Controller tape](stock-score-replays/moving-025.tdr) · [Build, reference and replay identifiers and exact comparisons](stock-score-replays/stage5-overlay-copy.json)

| S.O.Q.-025 stock rules | First Stage 5 movement difference | First score difference | Last life lost | Credit result |
| --- | ---: | ---: | ---: | --- |
| JUET 960821 | — | — | All ships retained | Ending at 108,508 with 4,290,670 |
| ST-V Arcade and Enhanced, independently | 64,090 | 64,091 | 64,988 | Game over at 65,254 with 1,844,100 |

Of 61,857 refreshes with gameplay on both JUET and the port, **59,028** have identical 352 × 224 pictures and **2,829** differ. Another 43,171 JUET gameplay refreshes extend past the port's gameplay. The pixel comparison across shared refreshes went from 81,413,314 differing pixels to 81,412,164, including the newly shared Stage 5 entry with 105 differing pixels. Four pictures became exact. Two previously exact Stage 4 pictures gained differences of six pixels at 45,983 and 60 pixels at 46,587. Stage 4's first difference remains 45,137. [Differing pixels and bounds for every shared gameplay refresh that differs](stock-score-replays/moving-025-overlay-pixel-differences.csv.gz)

The first picture difference on this route is 134 text pixels at 3,207. The port and JUET issued the same 1,057 observed writes in the same order. The port latched 928 of them one row later and 129 two rows later. Applying the measured JUET latch rows in a diagnostic renderer reproduced all pixels at 3,207 and 3,226. A general scanout correction remains open. The first update-counter difference is at 21,400 in Stage 2 and has no score effect.

At the Stage 5 split, the picture at 64,090 still matches. The port has already latched a different pad value and moved the ship. Award 27,516 adds 10 points for a balance of 1,831,540 on refresh 64,091 in the port and 64,093 in JUET. On the baseline trace, JUET's update 5,170 reached the display wait 664 SH-2 clocks after the VBlank-out handler. The port reached it about 1,260 clocks before the handler. The first sprite DMA completed in about the same time on both systems, but the port requested it roughly 1,160 clocks earlier. Within the 256-iteration sprite-list loop, JUET took 11,448 clocks between the first and last visits and the port took about 10,966. A trial charging competing cache fills still split both S.O.Q.-025 and S.O.Q.-010 on their original problem refreshes.

Cold replays on S.O.Q.-004 and S.O.Q.-010 reproduced the baseline score on every refresh of the credit and every individual award in ST-V Arcade, Enhanced with stock rules and Enhanced with its default bomb rules. Enhanced defaults also reproduced all 27,776 S.O.Q.-025 awards. The full RGB check on the two guard ships used ST-V Arcade. The table counts pixels only on pictures that changed between builds. All other shared pictures contribute equally to both totals.

| Ship | Shared gameplay pictures | Exact on baseline | Exact after change | Baseline differing pixels on changed pictures | After change |
| --- | ---: | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 35,267 | 33,363 | 33,371 | 87,547 | 84,587 |
| S.O.Q.-010 | 62,099 | 59,960 | 59,956 | 11,488 | 12,824 |

Desktop Stage 5 clear, Stage 6 scoring and the ending remain unverified on the clearing tape. The JUET reference runs used Beetle Saturn. A physical board comparison remains open.

## S.O.Q.-025 normal-lives clearing tape baseline, 3 December 2026

The JUET 960821 cartridge cleared Stage 6 and entered the ending with **4,290,670 points on refresh 108,508**. ST-V Arcade and Terra Diver Enhanced Edition both lost their last ship in Stage 5 on refresh **64,988**. Game over appeared at **65,254** with **1,844,100 points**. This tape establishes an ending reference. Desktop ending parity is still open.

All three runs started from power-on with the Japanese BIOS, Normal difficulty, two spare lives and the same controller file. The 108,568-refresh tape has 53,402 input changes, one coin, one start and one player. Its author used assisted inputs. Playback used the recorded buttons with original timing, stock bombs, no held lives, no continues and no stage resets. JUET had three spares at the ending. Enhanced now accepts the stock arcade tape directly and loads its stock rules for playback. [Controller tape](stock-score-replays/moving-025.tdr)

| Stage | JUET / desktop gameplay refreshes | Exact RGB pictures | First different picture | Stage exit, JUET / desktop | Score at exit, JUET / desktop | Next stage or ending, JUET / desktop |
| --- | ---: | ---: | ---: | --- | --- | --- |
| 1 | 12,398 / 12,398 | 11,970 | 3,207 | 15,480 / 15,480 | 173,400 / 173,400 | 15,551 / 15,551 |
| 2 | 12,852 / 12,852 | 12,645 | 16,786 | 28,403 / 28,403 | 675,710 / 675,710 | 28,488 / 28,488 |
| 3 | 16,382 / 16,382 | 16,090 | 29,685 | 44,870 / 44,870 | 1,338,920 / 1,338,920 | 44,943 / 44,943 |
| 4 | 13,881 / 13,881 | 13,572 | 45,137 | 58,824 / 58,824 | 1,668,950 / 1,668,950 | 58,906 / 58,907 |
| 5 | 12,847 / 6,343 | 4,749 | 58,910 | 71,753 / game over | 2,111,690 / no clear | 71,839 / no entry |
| 6 | 36,668 / 0 | 0 | No shared gameplay | 108,507 / no clear | 4,290,670 / no clear | 108,508 / no ending |

Of 61,856 refreshes with gameplay on both machines, **59,026 pictures match exactly** at 352 × 224. The other 2,830 shared pictures differ at 81,413,314 RGB pixel positions in total. From the Stage 5 input split at 64,090 onward, the shared pictures account for 80,451,137 of those differing pixels. JUET has another 43,172 gameplay refreshes. The first difference at 3,207 affects 134 pixels on rows 41–47 during update 123. The first field-end update-counter difference occurs at 21,400 in Stage 2. Field-end scores match on every shared gameplay refresh through Stage 4. At 45,137 its title differs by 28 pixels on rows 35 and 36. Stage exit is the refresh on which JUET advances its stage number. The final Stage 4 award also lands together at 58,460. The one-refresh difference comes during the load into Stage 5, which opens at update 0 on JUET and update 1 on the desktop. JUET leaves Stage 6 at 108,507, enters the ending one refresh later and stays in the ending through the last recorded refresh. Both desktop playbacks reached the final refresh of the tape. The first credit had already ended on each.

The score observer captured **47,147 individual awards on JUET and 27,776 in each desktop edition**. The first **27,515** match in amount, resulting total and refresh. Award 27,516 adds 10 points for 1,831,540 at 64,093 on JUET and 64,091 on the desktop. The first 27,542 awards still agree in amount and total when compared in order. At award 27,543 JUET adds 3,000, while the port adds 10. The first field-end difference in latched buttons and position is at 64,090. That picture still matches. At 64,091 the score differs and 31,681 pixels have changed relative to JUET. The desktop death flag rises at 64,254, 64,725 and 64,988. JUET retains all its ships through this section. Both editions produced identical RAM rows and RGB hashes throughout the tape and identical individual award lists for the credit. [Same-refresh pictures and difference masks](stock-score-replays/moving-025-rgb.png) [Comparison and identifiers](stock-score-replays/normal-025-full-credit.json) · [JUET refresh data](stock-score-replays/moving-025-juet-fields.csv.gz) · [JUET individual awards](stock-score-replays/moving-025-juet-awards.csv.gz) · [Differing gameplay pixels by refresh](stock-score-replays/moving-025-pixel-differences.csv.gz)

### S.O.Q.-010 display and timing diagnosis

On Stage 1 refresh 2,927, the desktop and cartridge issued the same 1,057 video-memory writes in the same order through the first 90 scanlines. In a diagnostic build, replaying the JUET row latch for each of those writes fixed all 222 differing pixels. The other 40 surrounding pictures retained their previous results. Carrying the native scheduler's sub-400 ns fraction to the display changed none of the 1,499 opening S.O.Q.-010 or 1,219 S.O.Q.-025 pictures tested.

On Stage 5 refresh 64,714, the original reaches its display wait 1,063 SH-2 clocks after its VBlank-out handler. The desktop reaches the wait 10 microseconds before its handler. Measured from the preceding handler, the desktop arrives 1,504 SH-2 clocks early. Within that interval the sprite-list routine at `0605EFD0` iterates 256 times on both machines. Thirty iterations account for a 523-clock difference. During the master CPU's word read at `0605F03C` from `06091692`, the cartridge's second SH-2 occupied the shared bus for 10 clocks before the read could start. The share of the remaining timing error attributable to the second CPU is unresolved.

Two isolated builds modeled competing sprite-list accesses. Including the second processor's bus arbitration clocks moved the first local disagreement in update, score or RNG from 64,714 to 64,731 on a saved Stage 5 position. From power-on, however, consecutive S.O.Q.-010 field-end score changes matching JUET fell from 16,803 to 6,177. The other trial matched 7,831. The gameplay build retains the previously verified timing. Neither trial changes the controller schedule.

For a cold replay through the game's normal entry point, run the following command with either edition name. The full reference files use row-major RGB SHA-256 at each absolute refresh, field-end RAM and individual P1 score writes. The usual score comparison also accepts `--enhanced` with this stock tape.

```sh
mkdir -p /path/to/output
python3 port.py play enhanced -- --headless --settings qa/original-video.ini --save - \
  --cartridge /path/to/cartridge.bin --play-replay qa/stock-score-replays/moving-025.tdr \
  --out /path/to/output --shot 3207,45137,64091,108508 \
  --progress /path/to/output/credit.trace --progress-keep field-end,0608DA80:2,060BDA30:4,0608DB98:4,060BD9A8:4,060BD9F6:2 \
  --watch 060BDA30:060BDA33 > /path/to/output/replay.log 2>&1
python3 qa/stv_award_writes.py /path/to/output/replay.log /path/to/output/credit.trace \
  /path/to/output/awards.csv --reference qa/stock-score-replays/moving-025-juet-awards.csv.gz
```

Use `--shot all` to write every refresh into the output directory. The award comparison reports the first remaining difference and exits with a failing parity result on this build.

## Normal-lives S.O.Q.-010 credit, 3 December 2026

The moving S.O.Q.-010 tape boots the game, inserts one credit and supplies 40,293 controller changes across 83,302 refreshes. ST-V Arcade, Terra Diver Enhanced Edition with stock bombs, and Enhanced with its default bomb rules produced identical field-end traces and native RGB hashes on macOS. Each run used Normal difficulty, original video timing, two spare ships, a fresh cabinet and the same clock. The comparison uses JUET 960821 in Beetle Saturn with the Japanese BIOS. The original and all three native runs ended after the last life.

| Stage | JUET gameplay refreshes | Native gameplay refreshes | Pixel-identical on the same refresh | First picture difference | JUET clear refresh and score | Native clear refresh and score |
| --- | ---: | ---: | ---: | ---: | --- | --- |
| 1 | 12,399 | 12,399 | 12,078 | 2,927 | 15,272 · 143,100 | 15,272 · 143,100 |
| 2 | 14,217 | 14,217 | 13,851 | 16,397 | 29,575 · 509,680 | 29,575 · 509,680 |
| 3 | 16,296 | 16,296 | 15,991 | 30,767 | 45,944 · 1,029,500 | 45,944 · 1,029,500 |
| 4 | 13,577 | 13,577 | 13,255 | 46,128 | 59,604 · 1,255,550 | 59,604 · 1,255,550 |
| 5 | 12,862 | 5,610 | 4,785 | 59,668 | 72,552 · 1,761,840 | Last life lost |
| 6 | 10,686 | 0 | 0 | No shared gameplay | Last life lost | Stage never entered |

A gameplay refresh counts each displayed field while the credit is in scene `0602`, including repeated updates and the post-death wait. Across 62,099 shared gameplay refreshes, 59,960 pictures matched all 352 × 224 RGB pixels and 2,139 differed. Another 17,938 JUET gameplay refreshes had no native gameplay counterpart. Counting the entire common credit interval, including stage transitions and the terminal refresh, 60,272 of 62,417 pictures matched. The original credit continued for 18,024 more refreshes. Through the fatal refresh itself, 59,960 of 61,836 shared gameplay pictures matched.

On Stage 1 update 123, refresh 2,927, 222 text pixels differ across rows 36, 37, 42 and 43. Both machines issued the same 1,057 observed video-memory writes in the same order through the top 90 scanlines. The port handled two cabinet-controller interrupts near the top of the picture. Its first text-map clear write reached video RAM on line 37, after JUET had started on line 35. The game installed the new glyphs on line 43 against JUET's line 42. Stage 4 first differs on refresh 46,128, where seven pixels on row 33 differ between x = 36 and x = 49. The preceding and following pictures match.

On Stage 5 update 5,103, the port reaches the display wait just before VBlank-out and JUET reaches it just after. At refresh 64,714 the port has already advanced to update 5,104. The fire input, ship X and random state first differ on that refresh. The first score difference appears six refreshes later.

The score-store trace records individual additions to the guest's P1 score word at `060BDA30`. For example, at refresh 3,586 the game adds 10 and then 1,000 points before the field-end balance reaches 1,020. JUET made 35,279 individual awards during the credit. The native games made 27,203. The first 27,115 matched in amount, running score and refresh. Award 27,116 added 10 points to reach 1,479,040 at refresh 64,720 on native and 64,721 on JUET. All 27,203 native award amounts and cumulative totals match the corresponding JUET sequence. The last native award reached 1,479,910 at 64,914. JUET reached that balance at 64,902 and made another 8,076 awards. The field-end score changed on 16,864 native and 21,874 JUET refreshes.

The native games lost the last ship in Stage 5 at refresh 64,950, update 5,283, and entered the game-over scene at 65,218 with 1,479,910. JUET lost its last ship in Stage 6 at refresh 82,975, update 10,423, and entered game over at 83,242 with 1,976,800. At loss the game set state bit 3, cleared the live P1 flag and had zero spare ships. This tape provides no Stage 6 clear or ending score.

Deferring controller replies until the cabinet scan finished corrected all 222 pixels at 2,927. Across refreshes 2,925–2,965, differing pixels dropped from 450 to 79. From power-on that change reduced the S.O.Q.-010 streak from 16,803 matching field-end score changes to 6,177. The shipping builds retain the longer scoring run. A physical ST-V board replay remains unverified.

The field trace contains all score samples from power-on and RGB hashes from refresh 2,500, before the selected credit enters Stage 1 at 2,802. To repeat the individual-award check, use the regular game launcher with the original display settings and keep the progress markers and store messages in the same log. The comparison exits with status 1 at the known divergence. [Machine-readable comparison and identifiers](stock-score-replays/normal-010-full-credit.json) · [JUET field trace](stock-score-replays/moving-010-juet-fields.csv.gz) · [JUET individual awards](stock-score-replays/moving-010-juet-awards.csv.gz)

```sh
python3 port.py play stv -- --headless --save - --settings qa/original-video.ini \
  --cartridge /path/to/cartridge.bin --play-replay qa/stock-score-replays/moving-010.tdr \
  --progress credit.trace --progress-keep field-end,0608DA80:2,060BDA30:4,0608DB98:4,060BD9A8:4,060BD9F6:2 \
  --watch 060BDA30:060BDA33 > credit.log 2>&1
python3 qa/stv_award_writes.py credit.log credit.trace awards.csv \
  --reference qa/stock-score-replays/moving-010-juet-awards.csv.gz
```

## Cabinet startup, sprite erase and Stage 6 command timing, 3 December 2026

The cabinet BIOS fills video RAM at 12 SH-2 clocks per pair of longwords. The port now charges the measured 419 ns per iteration, including the existing 400 ns loop poll. At refresh 1,425 on the moving S.O.Q.-010 tape, the previous build differed from JUET at 9,459 pixels. The updated picture matches the cartridge exactly.

ST-V Arcade and Terra Diver Enhanced Edition produced the same RGB on all 1,821 sampled startup refreshes through 3,100. The comparison below uses the 1,796 refreshes where JUET and both builds all had the same viewport dimensions.

| Same-refresh JUET comparison, per edition | Previous build | Updated build |
| --- | ---: | ---: |
| Exact startup pictures among the 1,796 comparable refreshes | 1,410 | 1,481 |
| Differing startup pixels | 3,484,436 | 3,197,581 |
| Differing gameplay pixels on the three 1,800-update openings | 154,440 | 155,350 |
| Differing pixels on the first 1,057 normal-lives Stage 4 pictures | 9,041 | 9,039 |

The opening gameplay pixel totals changed from 64,572 to 64,573 on S.O.Q.-004, from 33,349 to 34,312 on S.O.Q.-010, and from 56,519 to 56,465 on S.O.Q.-025. Timing, score, rank, RNG, position, ship and stocks match JUET on all 5,400 opening updates in each edition. On the normal-lives S.O.Q.-010 tape, 972 of the first 1,057 Stage 4 pictures match. The first difference is still seven text pixels on row 33 at refresh 46,128.

Cold normal-lives credits on Linux retained 5,743, 16,803 and 15,416 consecutive awards matching the cartridge's points, stage, update and refresh on S.O.Q.-004, -010 and -025 respectively. The ending scores were 509,560, 1,479,910 and 1,844,100 in ST-V Arcade and Enhanced Edition with either stock or default bomb rules. Windows x64 reproduced all 83,302 macOS field-end score trace rows, all 1,057 Stage 4 pictures and the final recorded picture on S.O.Q.-010 in both editions.

The BIOS requests 225 sprite framebuffer rows in 224-line mode. VDP1 erases one row per active scanline, writes at least two words per row and wraps physical framebuffer addresses. A cabinet system reset during horizontal blank preparation now preserves the pending sprite swap. The draw buffer matched all 131,072 reference words on each of refreshes 1, 2, 3, 32, 33, 34, 35, 36 and 100. Before this change two words differed at refresh 3 and 352 differed at refresh 36. The cabinet diagnostic checks the complete draw buffers on refreshes 1, 3, 32 and 36, the attract picture on 1,425, and the two completed memory-test screens.

Across the complete six-stage S.O.Q.-004 route with three spare lives held, both editions now match 112,613 of 115,237 JUET pictures on their original refresh. ST-V Arcade regained the one-pixel difference at x = 123, y = 113 on Stage 6 refresh 77,798. Enhanced already matched that picture. All six stage-clear scores and refreshes match JUET, including the ending at 2,724,830 on refresh 118,915. All 115,237 sampled gameplay states match. macOS and Linux produced identical full-route ST-V Arcade RGB hashes.

A separate cold desktop run compared 21 selected Stage 4 and Stage 6 pictures using the fixed-refresh S.O.Q.-004 input and three spare lives held. The differing pixel totals fell from 14,104 to 14,055 on ST-V Arcade and from 14,105 to 13,963 on Enhanced with stock bombs. On Stage 6 refresh 80,657 both editions improved from 555 differing pixels to 503. Enhanced improved from 1,819 to 1,736 on refresh 85,857. ST-V Arcade regressed by seven pixels on refresh 112,127 and five on 112,137.

A Stage 6 trace on the held-lives S.O.Q.-004 route isolated the early picture at refresh 106,551. The guest store at `0x06058A3C` updates the first sprite command's link at `0x05C00002` to `0x0014`. On the preceding draw, JUET samples `0x0834` and receives the new link 2,265 SH-2 clocks later. In a port checkpoint replay the new link arrived about 33 microseconds before the fetch. Both machines used automatic swaps throughout this interval. The selected build still displays the next cartridge picture on refresh 106,551, with 10,579 differing pixels in both desktop editions.

Around the first normal-lives S.O.Q.-004 score split, a checkpoint trace showed a missed gameplay update at refresh 37,232. The first score difference followed two refreshes later. Changing 64-bit division timing reproduced the cartridge's subsequent 200-refresh checkpoint trace but cut the power-on award streak from 5,743 to 2,476. A second experiment timed the attract-mode graphics decoder instruction by instruction. It made the title at refresh 1,761 exact but reduced the exact S.O.Q.-025 award streak from 15,416 to 14,636 and its final score from 1,844,100 to 1,685,480. Both experiments were dropped.

## Sprite framebuffers and the first normal-lives Stage 4 picture difference, 3 December 2026

On the moving S.O.Q.-010 tape, both editions enter Stage 4 on refresh 45,944 with 1,029,500 points. The first 184 displayed pictures agree. On refresh 46,128, gameplay update 184, JUET already shows seven text pixels on row 33 between x = 36 and x = 49. The ports show them one refresh later. Both score counters still read 1,029,500. Nine identical text tile entries reach background RAM on scanline 31 in JUET and scanline 33 in the port. The first store is at guest address `0x060359F0` and writes `0xED57` to `0x05E6E208`. The separate held-lives S.O.Q.-004 route also first differs on update 184, on refresh 47,093.

Across all 1,057 refreshes through 47,000, 972 pictures matched JUET exactly and the other 85 differed by 9,041 pixels in total. Windows x64 reproduced the macOS desktop RGB on all 1,057 refreshes and matched all 83,302 field-end score trace rows in both editions. Enhanced used stock bomb rules for this comparison. The normal-lives verifier now reports the inclusive pixel bounds, scene, stage, update and score on the first differing sampled refresh. It also compares requested pictures after the credit ends. The short-replay pixel gate requires full reference images when the gameplay RGB hashes differ.

```sh
python3 qa/stv_player_score.py CORE BIOS_DIR JUET_ZIP BINARY CARTRIDGE qa/stock-score-replays/moving-010.tdr \
  --picture-range 45944 47000 1 --require-exact-pictures 972 --max-differing-pixels 9041 \
  --require-exact-awards 16803
```

The VDP1 draw framebuffer on refresh one previously differed from JUET at all 131,072 words. The port now initializes both sprite buffers with the reference fill value, `0xFFFF`. Both editions match the full 256 KiB draw buffer and both completed cabinet memory-test screens. On a manual framebuffer change, the final control write before the swap edge determines whether the chip swaps or erases. The previous-buffer draw status and command address now latch on the swap. A register-driven check covers both command orders, a saved pending request, and an interrupted draw.

On the held-lives S.O.Q.-004 route, Stage 4 refresh 60,228 went from 695 differing pixels to an exact JUET picture. The following refresh went from 282 differing pixels to 110 in both editions. ST-V Arcade lost one previously exact Stage 6 picture at refresh 77,798, where the single differing pixel is at x = 123, y = 113.

| Differing RGB pixels across the pictures changed on the held-lives route | ST-V Arcade before → after | Enhanced Edition with stock bombs before → after |
| --- | ---: | ---: |
| Stage 4, two changed pictures per edition | 977 → 110 | 977 → 110 |
| Stage 6, nine changed ST-V pictures and five changed Enhanced pictures | 1,528 → 1,545 | 1,805 → 1,807 |
| Total | 2,505 → 1,655 | 2,782 → 1,917 |

All 115,237 sampled gameplay updates retained the previous scores, state and refresh timing. Both editions finished at 2,724,830 on refresh 118,915. Across the six stages, 112,612 whole pictures in ST-V Arcade and 112,613 in Enhanced Edition matched JUET on the same refresh. Stage 5 reproduced every previous gameplay picture. In Stage 6, the largest gain on ST-V Arcade was at refresh 80,657 (555 → 503 differing pixels) and the largest regression was at 101,004 (829 → 900). Every changed picture in the table was captured in a second power-on playback and checked against the RGB hash from the full campaign. The cartridge images were also checked against the original campaign hashes.

The cold normal-lives score tests retain 5,743 consecutive exact awards for S.O.Q.-004, 16,803 for S.O.Q.-010 and 15,416 for S.O.Q.-025. Linux reproduced all three streaks in ST-V Arcade, Enhanced with stock bombs and Enhanced with its default bomb rules. Separate interrupt experiments showed why a timing change can help later pictures and still cost points earlier. On S.O.Q.-010 Stage 3, a 1,600-byte texture transfer from `0x02C15E08` to `0x05C7F9C0` started within 26 SH-2 clocks of JUET, but the experimental port entered its completion handler 2,123 clocks late. That moved the first 639,600-point award one refresh later. Servicing the transfer during the game's wait restored that update locally. Longer power-on replays still lost the original award streak.

## Score sampling and palette timing, 3 December 2026

The normal-lives replay verifier now reads the port's gameplay state during NTSC top blanking, at the same point where the JUET reference returns each field. Screenshots still capture the displayed picture at VBlank-in. The verifier reads every refresh in one playback and checks for gaps through the final refresh, including stretches where the score and update counter stay constant.

| Normal-lives moving tape | Consecutive awards matching points, stage, update and refresh before | After | First differing award in JUET and the port |
| --- | ---: | ---: | --- |
| S.O.Q.-004 | 5,743 | 5,743 | 481,280 on Stage 3 update 7,647 at refreshes 37,234 and 37,236 |
| S.O.Q.-010 | 16,803 | 16,803 | 1,479,040 on Stage 5 update 5,108 at refreshes 64,721 and 64,720 |
| S.O.Q.-025 | 2,411 | 15,416 | 1,831,550 on Stage 5 update 5,172 at refreshes 64,093 and 64,091 |

On Linux, ST-V Arcade and Terra Diver Enhanced Edition gave the same counts on all three tapes, with either stock or default Enhanced bomb settings. Windows x64 reproduced the 15,416-award streak and ending score for S.O.Q.-025 in both editions. The former S.O.Q.-025 discrepancy on refresh 20,256 came from reading the update counter at the start of vertical blank. Sampling at field end verifies another 13,005 awards on their original gameplay update. A fresh macOS Enhanced replay matched both cartridge pictures at refreshes 20,256 and 20,257 pixel for pixel. The first three stage clears matched in points and refresh. Both ports cleared Stage 4 at the cartridge score of 1,668,950 one refresh late. The ports lost the credit in Stage 5 at 1,844,100 on refresh 65,254. The cartridge cleared Stage 6 at 4,290,670.

The normal S.O.Q.-025 tape can now require the update counter as well as points and refresh for all 15,416 awards.

```sh
python3 qa/stv_player_score.py CORE BIOS_DIR JUET_ZIP BINARY CARTRIDGE qa/stock-score-replays/moving-025.tdr \
  --require-exact-awards 15416
```

The renderer now uses the beam position at each colour RAM write to determine which rows already latched the old palette. Previously the palette history used the last device poll's line number, even when the CPU had crossed a scanline boundary. Across the three 1,800-update openings, differing RGB pixels fell from 154,630 to 154,440 in each edition. The per-ship totals fell from 64,636 to 64,572 for S.O.Q.-004, from 33,411 to 33,349 for S.O.Q.-010 and from 56,583 to 56,519 for S.O.Q.-025. Gameplay and timing matched on all 5,400 updates. The displayed screenshot for S.O.Q.-004 update 1,081 went from 46 differing pixels to 30. The normal-lives S.O.Q.-010 replay still matched the cartridge in 61 of 63 sampled Stage 4–5 pictures, with 418 differing pixels across the other two.

On the six-stage S.O.Q.-004 route with three spare lives held, all 115,237 gameplay states, refresh numbers and RGB hashes reproduced the previous build in both editions. Of those pictures, 112,612 matched JUET on the original refresh, including 69,561 of 71,695 across Stages 4–6. The route ended at 2,724,830 on refresh 118,915. Stage 4 first differs on update 184, refresh 47,093. Two rows of text tiles arrive late, leaving 43 pixels missing at x = 33–55, y = 42–43. Stage 6 still displays the next JUET picture one refresh early at 106,551.

Windows x64 matched 9 of 15 sampled Stage 4–6 cartridge pictures in each edition. Fourteen also matched the Linux campaign capture. At refresh 110,502 the campaign capture and the desktop screenshot differed in a 103-pixel strip on row 27. Replaying that refresh through the Linux desktop executable reproduced the Windows screenshot byte for byte in each edition. The desktop screenshot differed from JUET by 1,973 pixels in ST-V Arcade and 1,870 in Enhanced.

On S.O.Q.-010 Stage 5 update 5,103, JUET services a cabinet-controller interrupt during the object update. Between the same two game calls, the cartridge spends about 2,986 more SH-2 clocks. The port raises its peripheral reply shortly after its status reply. JUET delivers the peripheral reply about 1.25 ms before VBlank-in. An experimental delayed reply removed the 43-pixel Stage 4 text difference in a checkpoint replay. From power-on it reduced the S.O.Q.-010 award match to 6,177 and changed the held-lives S.O.Q.-004 Stage 3 clear, so the shipped game keeps its previous controller timing.

On six consecutive Stage 6 explosion draws near refresh 110,502, the command addresses and texture selections agree. The cumulative drawing costs at the matched command fetches agree within one SH-2 clock. Writes to sprite texture address `05C7BB80` arrived approximately 2,500–2,600 clocks later in the port. This narrows the remaining difference to the timing of the texture upload relative to drawing.

## Sprite timing and the first S.O.Q.-010 frame wait, 3 December 2026

ST-V Arcade and Terra Diver Enhanced Edition start the automatic sprite list at the first horizontal blank after VBlank-out. On six consecutive Stage 4 updates, the JUET reference started drawing exactly 1,728 SH-2 clocks after VBlank-out (432 dots in 352-wide mode, about 60.34 microseconds). Both editions also start counting visible background rows after the following horizontal sync.

| macOS moving replay with original video timing | Before | After |
| --- | ---: | ---: |
| S.O.Q.-004, -010 and -025 openings, differing RGB pixels across 5,400 pictures per edition | 258,915 | 154,630 |
| S.O.Q.-010, normal lives, exact pictures across 63 Stage 4–5 samples | 60 | 61 |
| S.O.Q.-010, differing pixels across those samples | 708 | 418 |
| S.O.Q.-004, held lives, first Stage 4 text difference, update 184, differing pixels | 63 | 43 |
| S.O.Q.-004, held lives, Stage 5 ship, updates 10,829–10,845, differing pixels | 1,695 | 1,090 |
| S.O.Q.-004, held lives, Stage 6 ship, updates 33,710–33,726, differing pixels | 892 | 5 |

The normal-lives S.O.Q.-010 credit still clears Stage 4 at 1,255,550 on refresh 59,604, with the first 16,803 awards matching in points, stage, update and refresh. The first Stage 5 timing split starts at the end of update 5,103. The cartridge enters its wait at `0605D9CA` **1,063 SH-2 clocks after** the VBlank-out handler. The port enters the same wait **10 microseconds before** the handler. JUET consequently advances update 5,104 on refresh 64,715 and the port on 64,714. This changes the fire input on the next update. Both editions finish the credit at 1,479,910. JUET reaches 1,976,800. The S.O.Q.-004 and -025 normal-lives replays also retain their earlier award streaks and ending scores.

On the separate S.O.Q.-004 diagnostic with three spare lives held, all 115,237 gameplay updates match in score, position, ship, lives, bombs, rank and random state. Of those, 115,234 occur on the same refresh as JUET. The three timing differences are in Stage 6. The ending is 2,724,830 on refresh 118,915.

| Whole pictures on the original refresh | ST-V Arcade, before → after | Enhanced Edition with stock bombs, before → after |
| --- | ---: | ---: |
| Stage 4 (13,624 updates) | 13,340 → 13,400 | 13,340 → 13,400 |
| Stage 5 (12,905 updates) | 12,530 → 12,605 | 12,530 → 12,605 |
| Stage 6 (45,166 updates) | 42,980 → 43,556 | 42,981 → 43,556 |

Across Stages 4–6, ST-V Arcade gained 712 exact pictures and Enhanced Edition gained 711. Both lost one previously exact picture. At Stage 6 update 32,825, refresh 106,551, both editions already show the complete picture that JUET displays one refresh later. That changes 10,579 pixels. The first Stage 4 difference still occurs on refresh 47,093. The 43 missing text pixels are on rows 42 and 43, between x = 33 and 55. The Stage 6 ship interval now matches in 15 of its 17 pictures.

Windows x64 and Linux produced identical normal-lives S.O.Q.-010 score results and all 13 sampled Stage 4–6 pictures in both editions. All 12 pictures also captured on macOS matched Windows. Nine of those 13 matched the cartridge. In the wider 47-picture check, the macOS captures matched the Linux campaign on all 47 ST-V Arcade pictures and 45 Enhanced pictures. The two Enhanced captures differed by 14 pixels on refresh 71,455 and two on 71,456. Replaying those refreshes on Linux reproduced the campaign hashes. Across the 17-picture Stage 5 ship interval, Linux differed from JUET by 1,090 pixels in ST-V Arcade and 1,106 in Enhanced Edition. [Detailed measurements](stock-score-replays/vblank-sprite-timing.json)

To check the score and pixels together against a fresh JUET boot, run the moving S.O.Q.-010 tape with both limits.

```sh
python3 qa/stv_player_score.py CORE BIOS_DIR JUET_ZIP BINARY CARTRIDGE qa/stock-score-replays/moving-010.tdr \
  --require-exact-awards 16803 \
  --picture-range 46004 59603 300 --picture-range 59664 64720 300 \
  --require-exact-pictures 61 --max-differing-pixels 418
```

## Normal-lives S.O.Q.-010 score and late-stage pictures at 13465da

ST-V Arcade and Terra Diver Enhanced Edition now clear Stages 1–4 on the same refresh and with the same score as the JUET cartridge on the moving S.O.Q.-010 replay. Stage 4 clears at **1,255,550 on refresh 59,604**. All 16,803 awards up to the first Stage 5 timing difference match in points, gameplay update and refresh. Both the stock and default Enhanced bomb rules gave the same score on this tape.

| S.O.Q.-010 from power-on | Previous build | Current build | JUET |
| --- | ---: | ---: | ---: |
| Last stage reached on one credit | 3 | 5 | 6 |
| Ending score | 831,240 | 1,479,910 | 1,976,800 |
| Consecutive awards on the original update and refresh | 7,831 | 16,803 | 21,874 awards in the credit |
| Stage 4 pictures matching all 78,848 RGB pixels | 0 / 46 | 45 / 46 | 46 sampled |
| Stage 5 pictures matching all 78,848 RGB pixels | 0 / 17 | 15 / 17 | 17 sampled |

The picture comparison samples every 300 refreshes, beginning 60 refreshes after each stage entry and ending before the first different award. The previous credit had already ended. Both current editions differ from JUET by 708 pixels across the 63 pictures. Stage 5 update 5,104 is the first to arrive early, at refresh 64,714 in the port and 64,715 in JUET. On update 5,105 the port latches fire held while JUET reads it released. At update 5,108, both score counters reach 1,479,040. The port awards it on refresh 64,720, one refresh early. The first different point total follows six awards later.

The master SH-2 now uses its live instruction timing for the scene-number bounds check in JUET's resident dispatcher. The SCU also publishes cartridge texture writes in the groups visible in the JUET trace. During the Stage 5 ship upload, the first service delivered 17 halfwords, the next delivered 16, and the service starts were 127 SH-2 clocks apart. The two halves of one texture word can therefore become visible to VDP1 on different visits.

On the separate S.O.Q.-004 diagnostic with three spare lives held, all 115,237 updates still match the seven recorded gameplay fields, and the ending remains **2,724,830 on refresh 118,915**. Each edition gained 43 net whole pictures on the original refresh across Stages 4–6. Stage 4 gained two, Stage 5 gained four and Stage 6 gained 37. Stage 4's first visible difference is still the 63 text pixels at update 184, refresh 47,093. In the 17-update Stage 6 ship-texture interval, differing pixels fell from 982 to 892.

The three 1,800-update opening tests still match all recorded gameplay and timing fields. Across their 5,400 pictures, the combined changes produce 4,483 more differing pixels and ten fewer exact pictures. S.O.Q.-010 gains two exact pictures, S.O.Q.-004 loses four and S.O.Q.-025 loses eight. On the separate held-lives S.O.Q.-010 route, the Stage 5 score moves farther from JUET, while the final score moves from 1,888,530 to 2,487,270 against JUET's 3,075,130. The normal-lives S.O.Q.-004 and S.O.Q.-025 tapes keep their previous award counts and ending scores.

On the normal-lives S.O.Q.-025 route, Stage 4 update 7,397 first runs one refresh late, at 52,342. The latched buttons, position, lives, bombs, score, rank and random state match throughout all 13,878 Stage 4 updates. At the end of Stage 5 update 5,170, JUET enters its frame wait 664 SH-2 clocks after the VBlank-out interrupt. The port enters 44 microseconds before that interrupt and advances the next update a refresh early. Rapid fire first differs on update 5,172, vertical position on 5,176, random state on 5,177 and spare lives on 5,322. The score comparison can trace these fields with `--inspect-stage 5`.

macOS, Windows x64 and Linux agree on the normal-lives S.O.Q.-010 stock-rule score results in both editions. Windows and Linux also agree on all 13 sampled S.O.Q.-004 Stage 4–6 pictures in each edition. Seven of those 13 match JUET. [Replay measurements](stock-score-replays/scene-and-texture-timing.json)

To repeat the S.O.Q.-010 score and picture checks against a fresh cartridge boot, run the following command with the original video settings supplied by the comparison tool.

```sh
python3 qa/stv_player_score.py CORE BIOS_DIR JUET_ZIP BINARY CARTRIDGE qa/stock-score-replays/moving-010.tdr \
  --require-awards-on-refresh 16803 \
  --picture-range 46004 59603 300 --picture-range 59664 64720 300 --require-exact-pictures 60
```

## ST-V score awards and sprite drawing, 2 December 2026

On the normal-lives S.O.Q.-025 moving tape, ST-V Arcade and Terra Diver Enhanced Edition with stock bomb rules now clear Stages 1–4 with the original scores. The first three clears land on the original refresh. Stage 4 clears at 1,668,950 one refresh late. The same inputs take the native credit into Stage 5 and finish at 1,844,100. Enhanced Edition's default bomb rules also gave that result on this tape. JUET clears Stage 6 with 4,290,670.

| S.O.Q.-025, from power-on | Previous build | This build |
| --- | ---: | ---: |
| Consecutive awards with the original points and refresh | 2,445 | 15,416 |
| Consecutive awards with the original point totals | 2,455 | 15,424 |
| Credit ending score | 354,700 | 1,844,100 |

JUET's resident dispatcher enters before gameplay and then runs across scene changes. The translated scene-flag checks and their optional update now use the current master SH-2 instruction timing. The strict comparison still first differs at refresh 20,256. Both score counters reach 330,630 there, with the native update counter one behind. The first award on a different refresh is 1,831,550 in Stage 5, on refresh 64,091 in the port and 64,093 in JUET. With normal lives, the S.O.Q.-004 and S.O.Q.-010 tapes retain their previous consecutive award counts and ending scores.

The VDP1 now carries fractional drawing cycles from one sprite list to the next and clears the remainder on video reset. Tested alone over all six S.O.Q.-004 stages, this reduced the pixel error on every picture it changed. The 31 affected ST-V Arcade pictures went from 24,279 differing pixels to 24,088. The 28 affected Enhanced pictures went from 25,579 to 25,388. All previously exact pictures stayed exact in that test.

With both changes active, differing RGB pixels fell from 255,767 to 254,432 in each edition across the 1,800-update openings for all three pilots (5,400 pictures). All sampled gameplay and timing fields matched, and one additional S.O.Q.-010 picture matched completely.

On the separate S.O.Q.-004 diagnostic with three spare lives, all 115,237 updates matched the seven recorded gameplay fields. Both editions reached 2,724,830 on refresh 118,915.

| S.O.Q.-004 pictures on the original refresh | ST-V Arcade, previous → current | Enhanced Edition (stock bombs), previous → current |
| --- | ---: | ---: |
| Stage 4 (13,624 updates) | 13,338 → 13,338 | 13,339 → 13,338 |
| Stage 5 (12,905 updates) | 12,525 → 12,526 | 12,525 → 12,526 |
| Stage 6 (45,166 updates) | 42,943 → 42,943 | 42,942 → 42,944 |

Over Stages 4–6, the net gain is one exact picture in ST-V Arcade and two in Enhanced Edition. Individual pictures moved in both directions. Both editions lose one previously exact picture in Stage 3 and one in Stage 6. Enhanced also loses one in Stage 4. The original-button S.O.Q.-010 and S.O.Q.-025 held-lives diagnostic clears retain their previous scores and refreshes on all six stages.

Stage 4 first differs at update 184, refresh 47,093. Its nine text tile writes still land three scanlines late and affect 63 pixels. On Stage 6 updates 33,710–33,726, the remaining ship-texture difference occurs even though the full sprite RAM, background RAM and palette agree at the end of all seven sampled refreshes. The new build has 982 differing pixels in that isolated interval, up from 977. Deferring the cabinet reply reduced the original 977 to four in an isolated replay. It also changed the Stage 3 clear by 150,010 points on the cold-start S.O.Q.-004 run, so the shared release keeps the existing cabinet reply timing. [Replay measurements](stv-late-replay.json)

The macOS, Windows x64 and Linux runs agreed on the full normal-lives S.O.Q.-025 score report in both editions with stock rules. Across 13 desktop screenshots per edition from Stages 4–6, Windows and macOS matched each other in every case. Seven of the 13 also matched JUET.

The score comparison accepts an award count for regression testing. This command checks the first 15,416 awards against a fresh cartridge replay.

```sh
python3 qa/stv_player_score.py CORE BIOS_DIR JUET_ZIP BINARY CARTRIDGE qa/stock-score-replays/moving-025.tdr --require-awards-on-refresh 15416
```

## ST-V sprite RAM and Stage 6 pictures, 2 December 2026

Both editions gained **141 whole Stage 6 pictures on the original refresh** on the moving S.O.Q.-004 recording. Every picture that matched before still matches across the six stages. The 115,237-update replay still finishes at 2,724,830 on refresh 118,915 with matching score, position, ship, lives, bombs, rank and random state throughout. This diagnostic holds three spare lives. The normal-lives credits are measured separately below.

| S.O.Q.-004 pictures on the original refresh | ST-V Arcade | Enhanced Edition, stock bombs |
| --- | ---: | ---: |
| Stage 6 before the sprite RAM correction | 42,802 / 45,166 | 42,801 / 45,166 |
| Stage 6 after the correction | 42,943 / 45,166 | 42,942 / 45,166 |
| Stages 4–6 after the correction | 68,806 / 71,695 | 68,806 / 71,695 |
| Stage 6 updates 16,702–16,781, before → after | 0 → 76 / 80 | 0 → 76 / 80 |

A distorted sprite uses byte address zero in VDP1 RAM as a 4-bit texture. The source overlaps the command table. At four sampled Stage 6 updates, all 16,506 differing bytes contained their cold-start values. The port had zeros in those locations. Power-on in the JUET reference leaves the word `8000` at each 32-byte command boundary and alternating `5555` and `AAAA` in the remaining words. Both native editions now reproduce the reference's entire 512 KiB RAM image on the first refresh. The initialization applies on a fresh launch. Loading an older save restores the sprite RAM it recorded.

At update 16,735 the correction removes seven dark-red dots and the entire picture matches JUET. Across the 80-update interval, an isolated replay reduced the number of differing pixels from 505 to 67. The full power-on replays confirmed the same four remaining pictures in both editions, at updates 16,705, 16,706, 16,708 and 16,729. The longest consecutive run of differing on-time pictures in Stage 6 fell from 80 updates to 17, at updates 33,710–33,726. Stage 4 still first differs at update 184. [Measurements](stv-late-replay.json)

Both x64 Windows editions matched macOS at all 22 sampled refreshes across Stages 4–6. Twenty also matched JUET pixel for pixel. The two differences were Stage 4 update 184 and Stage 6 update 16,729. Enhanced used its default bomb rules on Windows and its stock rules for the macOS comparison.

### Stage 5 player ship

On the same S.O.Q.-004 recording, both editions first differ within the longest Stage 5 picture mismatch at update 10,829, refresh 71,447. The first 60 pixels lie at x = 325–337, y = 1–17 as the player banks near the upper-right edge. All 17 pictures from updates 10,829 to 10,845 arrive on the original refresh. They differ by 1,695 pixels in total. The pictures immediately before and after match exactly.

Two updates before the first visible difference, the SCU copies the 40 × 40 player texture from cartridge address `02BE6348` to VDP1 byte offset `7F9C0`. Both machines fetch the same texture for the shadow. At the visible ship command, JUET has already begun overwriting the texture. Its first write precedes that fetch by 1,992 SH-2 clocks. The native first write follows the fetch by about 1,963 clocks, so the ship still sees the previous texture. At the end of each of 12 consecutive refreshes, the entire 512 KiB of VDP1 RAM matches. This upload timing difference remains open. [Texture and picture measurements](stv-late-replay.json)

The interrupt trace shows where part of that delay enters. During update 10,827, JUET delivers the cabinet peripheral reply before the next system-status reply. The port delivers them in reverse order and spends part of the ship update handling the peripheral reply. An isolated trial deferred that reply until the cabinet scan finished. The texture upload then started about 786 SH-2 clocks before the ship fetch. Six of the 17 pictures matched completely, and the differing pixel count fell from 1,695 to 398. From power-on, the same trial moved the previously exact S.O.Q.-004 Stage 3 clear 59 refreshes late and changed its score from 1,305,250 to 1,155,240. The published build retains the exact clear.

### Normal-lives score checks

With normal lives, both editions reproduced their previous award and clear reports on the three moving tapes. A separate SH-2 multiply-accumulate timing trial moved the first S.O.Q.-010 score difference from Stage 2 update 4,765 to 5,116 on the held-lives recording. On the normal-lives recording it reduced consecutive matching awards from 7,831 to 6,177 and the ending score from 831,240 to 720,180. The shared build retains the longer normal-lives match. These recordings use the cartridge in Beetle. Physical-board and world-record equivalence remain unverified.

The credit checker now also compares successive point totals in award order. The original check still requires the same stage, update, refresh and points. Both editions with stock scoring produced the following results from power-on. The refresh pair refers to the first award carrying different totals.

| Moving ship | Consecutive awards exact in value and timing | Consecutive awards with equal totals | First different total, JUET / native | Refresh, JUET / native |
| --- | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 5,743 | 5,749 | 481,360 / 481,370 | 37,250 / 37,250 |
| S.O.Q.-010 | 7,831 | 7,848 | 819,960 / 819,950 | 40,799 / 40,798 |
| S.O.Q.-025 | 2,411 | 2,455 | 334,310 / 334,320 | 20,394 / 20,394 |

Servicing completed cartridge DMA at every translated instruction group also exposed a trade-off. On the normal-lives S.O.Q.-004 tape the experimental build matched 13,848 awards and the Stage 4 clear of 920,410 on refresh 60,124. On the separate held-lives tape, Stage 3 update 4,115 arrived one refresh early and its clear dropped to 1,218,530. Restricting the change to sprite transfers also passed the former normal-lives mismatch and reproduced the Stage 3 regression. It cut the S.O.Q.-025 normal-lives match from 2,411 awards to 2,402. The timing change remains experimental. [Score and interrupt measurements](stv-late-replay.json)

The focused picture check below requires every update in the specified interval to match every pixel on its original refresh. The cabinet diagnostic also verifies sprite RAM at power-on. Use `--enhanced` on the diagnostic to test Enhanced Edition with the original cartridge music and projectile data.

```sh
python3 qa/stv_campaign_video.py report original-gameplay-pictures.csv.gz native-pictures.csv.gz --window 6 16730 16781
python3 qa/stv_diagnostics.py BINARY CARTRIDGE
```

## Combat DMA timing in ST-V Arcade and Enhanced Edition, 2 December 2026

On the moving S.O.Q.-004 route, both editions now finish with the JUET reference's **2,724,830 points on refresh 118,915**. The previous build finished 2,785 refreshes early with 3,392,480. This diagnostic starts at power-on, replays the original button refreshes, lets the game choose its seeds and holds three spare lives. All 115,237 gameplay updates matched on score, position, ship, lives, bombs, rank and random state. Every update through the Stage 5 clear landed on the original refresh. In Stage 6 three updates landed one refresh off, at updates 19,017, 22,999 and 32,230. Each recovered on the following update.

The first visible Stage 4 difference on this route is at update 184, refresh 47,093. Nine text tile entries reached video RAM on scanline 41 in the cartridge reference and line 44 in the port. The entries contained the same data. The difference covers 63 pixels at x = 33–55, y = 42–44 in the 352 × 224 picture.

The first gameplay difference in the preceding build came at Stage 4 update 396. An enemy's angle calculation read a word left on the stack by an earlier interrupt. During Stage 3 update 8,929, the cartridge transferred 1,024 bytes into VDP1 RAM in 4,101 SH-2 clocks (143.2 µs). The native CPU previously finished a work-RAM copy before handling that completion, after 212.0 µs. Both editions now service pending DMA between four-byte groups in the game's copy routine. The transfer completes after 143.2 µs and the interrupt leaves vector `004B` at the original stack address, `060FFE26`. The enemy now aims at angle `75`. The previous random-state difference at update 537 and ten-point score difference at update 639 disappear.

Each picture below matched all 78,848 RGB pixels **on the original refresh**. The aligned replay applies controls by gameplay update and supplies the recorded stage seeds. The original-button replay uses the recorded refreshes and the game's own seeds. The previous build gave the same late-stage picture counts under both schedules. The counts stop on the cartridge's independently recorded entry into the ending. The archived picture trace also contains 1,565 later credits updates.

| S.O.Q.-004 stage | Original gameplay updates | Previous Enhanced, either schedule | Enhanced, aligned | ST-V Arcade, original buttons | Enhanced, original buttons |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4 | 13,624 | 522 | 13,338 | 13,338 | 13,339 |
| 5 | 12,905 | 0 | 12,527 | 12,525 | 12,525 |
| 6 | 45,166 | 0 | 42,802 | 42,802 | 42,801 |
| **Stages 4–6** | **71,695** | **522** | **68,667** | **68,665** | **68,665** |

On macOS, Enhanced with stock and default bomb rules produced identical six-stage picture traces on the original buttons. ST-V Arcade and Enhanced differed from each other on 172 late-stage pictures despite reaching the same total of 68,665 cartridge matches.

On the original buttons in ST-V Arcade, 1,821 of the 2,364 differing Stage 6 pictures are isolated single updates. The longest uninterrupted difference covers updates 16,702–16,781. All 80 landed on the original refresh, with matching sampled gameplay state. Both Windows editions matched macOS on all 15 sampled late-stage pictures. Thirteen also matched JUET. The two differing samples were Stage 4 update 184 and Stage 6 update 16,735.

With controls aligned to gameplay updates, all three moving ships now reproduce the recorded state on **339,373 of 339,373 updates** and all 18 stage-clear scores. On original button refreshes the moving routes match **10 of 18** stage-clear scores, up from seven. The stationary S.O.Q.-004 control still matches all six clears and finishes with 863,800 points on refresh 118,551. Enhanced Edition with its default bomb rules reproduced the ST-V Arcade stage reports on all four held-lives routes. The moving S.O.Q.-004 route also reproduced all six stage reports with Enhanced set to stock bomb rules.

| Moving route, original buttons | First different score | Native ending | Original ending | Ending timing |
| --- | --- | ---: | ---: | --- |
| S.O.Q.-004 | All six stages match | 2,724,830 | 2,724,830 | Exact |
| S.O.Q.-010 | Stage 2, update 4,765 | 1,888,530 | 3,075,130 | 2,510 refreshes late |
| S.O.Q.-025 | Stage 4, update 1,691 | 2,821,670 | 4,254,650 | 1,823 refreshes late |

Across Stages 4–6 on the original controller schedule, S.O.Q.-025 improved from 359 to **1,620 of 68,235** whole pictures on the correct refresh. All 1,620 are in Stage 4. S.O.Q.-010 matched **0 of 68,678** in both builds after diverging in Stage 2. Aligning its inputs and stage seeds recovered 66,202 late-stage pictures that were pixel-identical at the corresponding gameplay update. They arrived on different refreshes. These full-picture comparisons used Enhanced with stock bombs.

S.O.Q.-025 previously diverged in score at Stage 4 update 475 and ended at 3,314,670, 511 refreshes early. Its first score difference is now later and its ending is farther from the cartridge. At update 1,659, reaching `06058954` from `06010460` took 5.195 ms in JUET and 5.070 ms in the port. JUET set the display-wait flag 1,512 SH-2 clocks (52.8 µs) after entering its VBlank-out handler. It waited for the next refresh. The port set the flag 34.0 µs before entering that handler and returned from the wait after 42.8 µs. This puts update 1,660 one refresh early. The random state diverges at 1,675.

On the separate **normal-lives** tapes, ST-V Arcade and Enhanced with stock bomb rules gave identical award and clear reports. Their final scores remain 509,560, 831,240 and 354,700 in ship order. All three tapes diverge from the reference before the end of the credit. Physical-board timing and world-record equivalence remain unverified. [Late-stage measurements](stv-late-replay.json)

To reproduce the strict five-stage timing check, use the moving S.O.Q.-004 recording from `stv_score_replay.py record`. Add `--enhanced stock` to the native replay commands for Enhanced Edition with original bomb bonuses. The six-stage commands capture both sets of pictures. The picture report returns a failing status while any original picture or timing differs.

```sh
python3 qa/stv_score_replay.py compare BINARY CARTRIDGE REFERENCE.csv.gz five.json --ship 1 --fixed-refresh --last-stage 5 --require-exact-timing
python3 qa/stv_campaign_video.py reference CORE BIOS_DIR JUET_ZIP CABINET CARTRIDGE original-gameplay-pictures.csv.gz --ship 1
python3 qa/stv_score_replay.py compare BINARY CARTRIDGE REFERENCE.csv.gz six.json --ship 1 --fixed-refresh --video-out native-pictures.csv.gz
python3 qa/stv_campaign_video.py report original-gameplay-pictures.csv.gz native-pictures.csv.gz
```

## Earlier ST-V Arcade and Enhanced Edition sprite timing, 2 December 2026

During combat the SCU uploads new textures while VDP1 draws the current sprite list. Both editions now pause VDP1 during a transfer from high work RAM to sprite RAM. During a cartridge transfer each longword becomes visible to VDP1 at its own bus time. This matters during explosions, where two rows of the same sprite can use different versions of the texture.

On S.O.Q.-004 Stage 1 update 1,214, the cartridge reference fetched the sprite command at `0x140` 66,542 SH-2 clocks after the start of the list. The previous build fetched it 1,052 clocks early. The new build fetched it 36 clocks late. The reference also wrote 256 bytes of explosion texture every 1,024 clocks during that transfer.

The short replay compares all 352 × 224 RGB pixels on the first 1,800 gameplay updates for each ship. ST-V Arcade and Enhanced Edition with its default bomb rules gave the same results. The comparison uses original slowdown and **Esc → Picture → Reduce sprite lag** off.

| Ship | Differing pixels before | Differing pixels after | Whole pictures matched after |
| --- | ---: | ---: | ---: |
| S.O.Q.-004 | 161,328 | 108,058 | 1,693 / 1,800 |
| S.O.Q.-010 | 97,785 | 62,964 | 1,709 / 1,800 |
| S.O.Q.-025 | 126,093 | 84,745 | 1,698 / 1,800 |
| **Total** | **385,206** | **255,767** | **5,100 / 5,400** |

Both editions reached Stage 1 on refresh 2,805 for every ship. All 5,400 updates matched the reference on refresh, position, ship, lives, bombs, score, rank and random state. The macOS and Linux builds agreed on every short-replay measurement. On Windows, all eight sampled S.O.Q.-004 pictures per edition matched the Mac RGB output, including three explosion pictures. The title and pilot-selection checkpoints still differ. [Short-replay measurements](stv-short-replay.json)

On the six-stage S.O.Q.-004 diagnostic, Enhanced Edition used stock bomb rules, inputs aligned by gameplay update and the reference seed at each stage entry. Of 111,330 paired pictures, 43,374 now match every pixel, up from 43,062. Of the 312 additional matches, 158 came in Stage 1, 87 in Stage 2, 65 in Stage 3 and two in Stage 4. The existing Stage 4 gameplay divergence persisted. Stages 5 and 6 had no fully matching pictures on this route. Across all stages, 5,472 reference updates had no native picture at the same update number and 357 native updates had no reference picture.

In a separate test, ST-V Arcade replayed the original button refreshes from power-on. All 24 stage-clear scores and refreshes on the four held-lives routes reproduced the previous build. The stationary S.O.Q.-004 route still matched the reference ending at 863,800 points on refresh 118,551. The three moving routes still reached the ending 2,785 refreshes early, 2,510 late and 511 early respectively. The three normal-lives moving credits also retained their previous final scores of 509,560, 831,240 and 354,700. [Original fixed-input results](stock-score-replays/display-wait.json)

## Choosing a timing reference

The reference check below uses Beetle Saturn revision `7126d65`. Its automatic SH-2 cache setting selects data-only caching for the Rev A disc and full instruction and data caching for the JUET cartridge. Keeping the core, BIOS, clock, settings and input tape fixed lets the tests identify the first refresh with a different score.

For a claim about original slowdown or record-equivalent play, the hardware references are a Japanese Saturn running Rev A and an ST-V board running JUET 960821. Mednafen, the emulator Beetle derives from, documents that its Saturn emulation generally shows less slowdown than the console. It lists Soukyu Gurentai among its supported ST-V games and describes ST-V support as experimental. [Mednafen Saturn documentation](https://mednafen.github.io/documentation/ss.html) · [Beetle Saturn core](https://docs.libretro.com/library/beetle_saturn/)

On the S.O.Q.-025 primary-weapon route, changing only the Saturn reference's cache setting moved the first playable update from refresh 4,412 to 4,414. Replaying the combat buttons two refreshes later compensated for that startup difference. Both cache modes then produced identical scores, latched inputs and random states on all 12,394 Stage 1 updates, with 84,660 points at the clear. Stage 2 started on refresh 17,203 with data-only caching and 17,207 with full caching. At Stage 2 update 1,053 the full-cache run had 86,670 points and the data-only run had 86,660. Both used Normal difficulty and held three spare lives. Which timing matches the physical Saturn at this boundary remains open.

Both reference runs reached the ending. The default-mode replay reproduced the archived six-stage trace byte for byte after decompression. The two cache modes finished 271,830 points apart.

| Stage cleared | Beetle automatic (data-only) | Beetle full cache, startup aligned |
| --- | ---: | ---: |
| 1 | 84,660 | 84,660 |
| 2 | 464,930 | 380,430 |
| 3 | 749,120 | 732,500 |
| 4 | 811,810 | 831,350 |
| 5 | 1,208,130 | 1,342,570 |
| 6 | 1,487,250 | 1,759,080 |

To reproduce the two reference recordings from power-on, check that the core's startup log identifies each cache mode.

```sh
python3 qa/behavior.py record CORE BIOS_DIR REV_A_CUE 3 data.csv.gz --cpu-cache auto
python3 qa/behavior.py record CORE BIOS_DIR REV_A_CUE 3 full.csv.gz --cpu-cache full --combat-delay-fields 2
```

When comparing the native port against `full.csv.gz` with `saturn_refresh_replay.py`, pass the same `--combat-delay-fields 2` to reproduce that recording’s input schedule.

## Audio verification, 1 December 2026

The Saturn and ST-V editions share the SCSP mixer. The 110 reference captures cover sample loops at five pitches, envelope decay and release, all 32 stereo pan settings, pitch and amplitude modulation, noise, short waveforms and direct output. Both channels match Beetle Saturn (`7126d65`) sample for sample after applying the game's 27/32 output gain. The state test also saves a pending key-off during a modulated loop and compares the next 12,000 stereo samples after reloading. The CD drive test follows two consecutive audio sectors through both drive modes and checks each of their 1,176 stereo frames.

The gameplay recordings cover pilot selection, briefing, Stage 1 combat, the first boss, entry into Stage 2, and a separate lost credit through initials. During the arcade continue countdown the reference holds two stage voices for about eight seconds. The Game Over cue then begins after a quiet gap. Muting voices carried over from the stage at that transition gave the same Game Over recording in the port. The first chord uses newly started voices.

| Six-second excerpt | Mean band-level difference before | After |
| --- | ---: | ---: |
| Saturn, Stage 1 at 150 s | 2.79 dB | 2.21 dB |
| Saturn, Game Over at 126 s | 1.50 dB | 1.21 dB |
| ST-V, Stage 1 at 126 s | 3.27 dB | 2.73 dB |
| ST-V, Game Over at 89 s | 1.41 dB | 0.84 dB |

Times are relative to the reference recording. The comparison uses 50 ms windows, both channels, and nine frequency bands from 40 Hz to 18 kHz. Bands more than 40 dB below the loudest band in the excerpt are excluded. Each excerpt was aligned against the earlier build and that offset was reused for the corrected build. Game-event timing still contributes to these differences.

Build and run `terra_check_scsp_audio` and `terra_check_cd_drive` for the isolated regressions. Run `qa/rank_fade.py` with both engines and their media for the Game Over cue. The Saturn Stage 1 replay in `qa/check.py` produced identical stereo PCM on Apple silicon, Windows x64 and Linux x64.

## Six-stage score verification, 2 December 2026

### Scores with normal lives and stock bomb bonuses

Six desktop ST-V recordings replayed from power-on against the original JUET cartridge in Beetle Saturn. Each recording used one coin, normal lives, the game's own clock and a scripted solo pilot. Each credit ended in Stage 1. The second route held desktop autofire during combat. The cartridge received the equivalent cabinet shot pulses. All 918 score changes matched in value, gameplay update and refresh. Each credit also ended on the same refresh.

| Ship | Normal fire, final score | Score changes matched | Autofire, final score | Score changes matched |
| --- | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 489,270 | 72/72 | 58,230 | 306/306 |
| S.O.Q.-010 | 393,440 | 99/99 | 20,250 | 208/208 |
| S.O.Q.-025 | 520,870 | 76/76 | 34,390 | 157/157 |

The credit comparator accepts ST-V and Enhanced desktop recordings with original timing and the three Sega ships. It reads the Enhanced rules from the tape and always compares against stock JUET. It checks the first solo campaign and reports the matching award count before the first difference, that award on each machine, both final scores and the outcome. It records each completed stage’s score on entry to the next playable stage or the ending. Use `--require-clear` to require the Stage 6 ending. The six short recordings are available as [portable controller tapes](stock-score-replays/).

```sh
python3 qa/stv_player_score.py CORE STV_BIOS_DIR JUET_ZIP STV_BINARY CARTRIDGE player.tdr --require-clear
```

Two longer recordings use one coin and normal lives. A script searched for dodges on the original cartridge in Beetle. Both published tapes contain the button changes from power-on and carry the assisted-input flag. Each machine generates its own seeds.

JUET submits sound commands in RAM and waits for the 68000 to acknowledge them before uploading the Stage 3 samples. The reference counts six 68000 clocks per mapped 16-bit sound-bus transaction. Musashi includes four in its instruction timing. The ST-V runtime now charges the two wait clocks on fetches, reads and writes. On S.O.Q.-004, the original and port passed the same 595 loader checkpoints in the same order. [Reference sound CPU implementation](https://github.com/libretro/beetle-saturn-libretro/blob/7126d65b83b65b4316736434ecca2f5ff4f1a3dd/mednafen/ss/sound.c#L134-L233)

| S.O.Q.-004 Stage 3 interval | JUET cartridge | Previous port | Corrected port |
| --- | ---: | ---: | ---: |
| 32-byte sound-command copy to first sample-bank copy | 17.567 ms | 12.135 ms | 17.460 ms |
| Object-table clear to stage seed call | 1,423.903 ms | 1,418.228 ms | 1,423.474 ms |

Both ships now complete the first Stage 3 update on the cartridge refresh, 29,588 for S.O.Q.-004 and 29,576 for S.O.Q.-010. On each route the first differing award still has the same point value and gameplay update. The refresh differs. Each cartridge credit ends in Stage 6. Each native credit ends in Stage 3.

| Recording | Stage 1 and 2 clears, exact on both | Consecutive awards matched, previous → corrected | First differing award, cartridge / native refresh | Final score, cartridge / previous / corrected |
| --- | --- | ---: | ---: | ---: |
| [S.O.Q.-004](stock-score-replays/moving-004.tdr) | 119,640 at 15,267 and 331,320 at 29,587 | 4,662 → 5,743 | 481,280 at 37,234 / 37,236 | 1,619,490 / 376,720 / 509,560 |
| [S.O.Q.-010](stock-score-replays/moving-010.tdr) | 143,100 at 15,272 and 509,680 at 29,575 | 5,329 → 7,831 | 807,280 at 40,770 / 40,769 | 1,976,800 / 567,730 / 831,240 |

The rebuilt macOS and Linux players produced identical reports for both credits. Enhanced reproduced both arcade reports using the same button streams with cartridge bomb rules and again with its three default bomb changes. The focused pickup test exercises all eight settings combinations, including the differences in bonus growth, cap and inventory. [Complete credit results](stock-score-replays/moving-scores.json) · [Bomb rule checks](enhanced_bombs.py)

To verify the score, update and refresh of every award through the last matching field, run the following checks. Each also verifies all stage clears up to that field and reports the rest of the credit. Use `--require-clear` for a complete matching one-credit clear.

```sh
python3 qa/stv_player_score.py CORE STV_BIOS_DIR JUET_ZIP STV_BINARY CARTRIDGE qa/stock-score-replays/moving-004.tdr --require-through-refresh 37233
python3 qa/stv_player_score.py CORE STV_BIOS_DIR JUET_ZIP STV_BINARY CARTRIDGE qa/stock-score-replays/moving-010.tdr --require-through-refresh 40768
```

#### S.O.Q.-025 one-credit clear on the cartridge reference

S.O.Q.-025 cleared all six stages on the JUET cartridge in Beetle with **4,290,670 points on refresh 108,508**, with three spare lives. The assisted recording contains one coin and one start. A script used emulator save states to find dodges. A fresh playback verified the score using only the recorded buttons, with normal lives and stock bombs. [S.O.Q.-025 controller tape](stock-score-replays/moving-025.tdr)

JUET advanced its stage index from 5 to 6 one refresh before entering the ending. The Stage 6 overlay stayed loaded. The credit checker now recognizes the ending after observing all six playable stages and assigns any points on that transition to Stage 6.

| Stage | JUET clear score | Clear refresh |
| --- | ---: | ---: |
| 1 | 173,400 | 15,551 |
| 2 | 675,710 | 28,488 |
| 3 | 1,338,920 | 44,943 |
| 4 | 1,668,950 | 58,906 |
| 5 | 2,111,690 | 71,839 |
| 6 | 4,290,670 | 108,508 |

The desktop baseline matched the Stage 1 clear and 2,411 consecutive awards. Its credit ended in Stage 2 at 354,700 on refresh 22,510. The Stage 3 timing trial ended in Stage 2 at 379,410 on refresh 23,050. Arcade and Enhanced with either tested bomb configuration gave the same result on each build.

Stage 2 update 4,695 first appeared at refresh 20,256 on JUET and 20,257 in both desktop builds. The award at refresh 20,256 was 330,630 on all three, with the ports still on update 4,694. The baseline briefly caught up. On update 4,746 the cartridge spent 16.711 ms in the wait after submitting sprites and the baseline spent 0.024 ms there. The baseline started the next update a full refresh early. By update 4,754 the latched buttons differed, and at update 4,766 the cartridge showed 334,310 against 334,320 on the desktop.

Use `--require-through-refresh 20255` to check the matching prefix. Running the command below on the baseline reports the full credit and returns a failing status for the unequal ending.

```sh
python3 qa/stv_player_score.py CORE STV_BIOS_DIR JUET_ZIP STV_BINARY CARTRIDGE qa/stock-score-replays/moving-025.tdr --inspect-stage 2 --require-clear
```

#### Stage 2 display wait on ST-V and Enhanced

On the S.O.Q.-025 one-credit recording, the first award with a different gameplay update still occurs at refresh 20,256. Both show 330,630 points there. The later split at update 4,746 determines whether the game waits a full refresh before it reads the next buttons.

Both machines take the last two sprite DMA interrupts at the same SH-2 instruction, `0605ECE6`. On the cartridge in Beetle, the vertical-blank handler clears the flag at `060788CC` 88 SH-2 clocks (3.07 µs) before the game sets it. The game then waits for the following refresh. In the default port the game sets the flag about 20.8 µs before the handler clears it. The two wait durations are 16.711 ms and 0.024 ms.

The ST-V dispatcher chooses whether combat timing is active on each trip around its loop. Its own translated instructions had kept the choice made at function entry, before combat began. Refreshing that choice when the loop selects gameplay puts the interrupt back before the flag write. The port now sets the flag about 5.2 µs after the clear and waits 16.709 ms. Moving only the blanking interrupt to the last raster line leaves this wait at 0.061 ms. The framebuffer swap stays on line zero in that trial. [Reference blanking counter](https://github.com/libretro/beetle-saturn-libretro/blob/7126d65b83b65b4316736434ecca2f5ff4f1a3dd/mednafen/ss/vdp2.c#L385-L396)

On the dispatcher trial, S.O.Q.-025 cleared Stages 1–4 with the cartridge scores. The first three clears also matched the refresh. Stage 4 cleared one refresh late at 1,668,950. Consecutive score changes matching the cartridge value and refresh rose from 2,445 on the default to 15,416 on the dispatcher trial. The next change, to 1,831,550 in Stage 5, arrived two refreshes early. Including the gameplay update in the comparison still gives 2,411 consecutive matches. The cartridge recording clears Stage 6 at 4,290,670. The dispatcher trial lost its credit in Stage 5 at 1,847,310. Arcade and Enhanced reproduced the latter result with stock and default bomb settings.

| ST-V timing | Moving stage-end scores matched | Median absolute final-score gap | Stationary final score | Normal-lives 004 final score | Normal-lives 025 final score |
| --- | ---: | ---: | ---: | ---: | ---: |
| Default | 7/18 | 24.5% | 863,800 | 509,560 | 354,700 |
| Gameplay dispatcher | 6/18 | 22.3% | 863,800 | 509,560 | 1,847,310 |
| Blanking line | 6/18 | 8.2% | 865,800 | 1,022,650 | 354,700 |
| Both changes | 6/18 | 11.6% | 864,800 | 1,022,650 | 354,700 |

The first three result columns use four six-stage recordings with spare lives held. The median covers the three moving routes. The two normal-lives columns use separate single-credit recordings. The normal-lives 010 credit finished at 831,240 in all four builds. Each isolated trial was built from `9f624cf` with only its named change. The combined trial contains both commits and was tested on macOS Arcade. The isolated trials also ran on Linux Arcade and Enhanced with stock and default bomb rules.

The default timing was retained. The blanking-line trial brought all three moving final scores closer to JUET, while losing a previously exact Stage 3 clear and the stationary ending. The dispatcher preserved all six stationary scores and clear refreshes, but its moving 004 Stage 3 clear dropped from the exact 1,305,250 to 1,155,240. All three trials finished the three moving routes with different scores from the cartridge. A physical JUET board replaying the 025 normal-lives inputs could settle whether the picture repeats at this Stage 2 boundary. [Dispatcher source](https://github.com/TheShmupDev/terra-diver-enhanced-edition/commit/20a43f7) · [Blanking-line change](https://github.com/TheShmupDev/terra-diver-enhanced-edition/commit/df70426) · [Results by ship and stage](stock-score-replays/display-wait.json)

#### Stage 3 timing trial on ST-V and Enhanced

The arcade and Enhanced players were tested with the same button changes, on their recorded refreshes from power-on. The trial changed how the SH-2 accounts for peripheral writes, divider completion and blanking interrupts. On the 004 and 010 normal-lives recordings, every point award and every stage clear through Stage 4 matched JUET.

| Ship | Stage 3 clear, points at refresh | Stage 4 clear, points at refresh | Consecutive awards matched | First differing award, JUET / trial refresh | Trial credit ended in Stage 5 |
| --- | ---: | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 687,410 at 46,502 | 920,410 at 60,124 | 13,848 | 1,019,740 at 65,259 / 65,258 | 1,022,650 |
| S.O.Q.-010 | 1,029,500 at 45,944 | 1,255,550 at 59,604 | 16,810 | 1,479,120 at 64,758 / 64,757 | 1,479,870 |

On both ships, the first differing award arrived one refresh early on Stage 5 update 5,130. Arcade and Enhanced reproduced the results with stock and default bomb rules. To repeat the four-stage check on the trial build, use either tape with `--inspect-stage 3 --require-through-stage 4`.

The default timing was retained. In the six-stage moving controls with spare lives held, the trial matched 6 of 18 stage-end scores across the three ships. The default matched 7 of 18. The stationary control on the default matched all six stage scores and finished at 863,800 on refresh 118,551. The trial finished at 866,800 on refresh 117,955. [Trial source](https://github.com/TheShmupDev/terra-diver-enhanced-edition/commit/fcd2071f099229a0ebca96a0e92069aad15e5de7) · [Results by ship and stage](stock-score-replays/stage3-timing.json)

#### Saturn normal-lives scores

On Saturn, the three Normal-difficulty single credits matched the disc on all 14,151 refreshes from the first playable update until game over in Stage 1. Across those refreshes, the score, latched buttons, update counter, lives and bombs all matched. The scores were 305,140, 112,820 and 40,760 in ship order. Every credit reset on the disc refresh. Each ship had one refresh with a different random state. This check aligns once at the first update, replays the recorded controller on the original schedule and lets the game generate its own seeds. Record with `behavior.py record --unassisted` and compare with the Saturn credit verifier. [Verification script](saturn_credit_score.py) · [Per-ship scores and first differing random states](saturn-credit-scores.json)

```sh
python3 qa/saturn_credit_score.py SATURN_BINARY CUE credit-1.csv.gz result.json --ship 1 --require-score-match
```

A separate Stage 1 test scheduled bomb pickups through each game's own handler on all three stock ships. On both the Rev A disc and JUET cartridge, the seventh bomb paid zero, then the next three paid 1,000, 4,000 and 16,000. Each further pickup paid 655,371. After 75 excess pickups the score was 47,207,712. Firing a bomb and collecting seven more brought it to 51,139,938. Across the six ship and edition combinations, the ports matched all 510 observations of points, bomb stock, bonus tier, spare lives and the next extra-life threshold. These pickups were supplied by the test. Earning them in a six-stage run also depends on enemy, item and controller timing.

```sh
python3 qa/original_bomb_scores.py CORE SATURN_BIOS_DIR CUE SATURN_BINARY STV_BIOS_DIR JUET_ZIP CARTRIDGE STV_BINARY
```

### Six-stage runs on the original refresh schedule

All nine campaigns reached the ending on Normal difficulty with three spare lives held on both machines. Buttons followed their recorded refreshes. The games generated their own stage seeds. Saturn aligned once at the first playable update to account for boot time. ST-V replayed from boot.

The moving-ship campaigns matched **13 of 36 Saturn stage-end scores** and **7 of 18 ST-V stage-end scores**. All nine moving routes finished with a different score from their original. Across the six Saturn routes, the median absolute final-score difference was 25.1% of the disc score. Across the three ST-V routes, it was 24.5% of the cartridge score, compared with 21.3% before the sound-bus correction. The correction preserved every stage-end total and clear refresh through Stage 5 on each route. In Stage 6, S.O.Q.-025 finished closer to the cartridge score and the other two ships finished farther away. The ending refresh is measured when Saturn enters the ending overlay or ST-V enters its ending scene. A positive difference means the port arrived later.

| Edition | Ship | Weapons | Stage-end scores matched | Original final score | Port final score | First differing score in stage | Ending difference in refreshes |
| --- | --- | --- | ---: | ---: | ---: | --- | ---: |
| Saturn | S.O.Q.-004 | Primary | 2/6 | 3,277,630 | 3,777,820 | 3, update 10,657 | -1 |
| Saturn | S.O.Q.-010 | Primary | 4/6 | 2,985,150 | 3,579,810 | 5, update 5,377 | -1,353 |
| Saturn | S.O.Q.-025 | Primary | 1/6 | 1,487,250 | 1,937,610 | 2, update 4,819 | -1,750 |
| Saturn | S.O.Q.-004 | Alternate | 1/6 | 3,587,170 | 1,618,730 | 2, update 4,824 | +3,779 |
| Saturn | S.O.Q.-010 | Alternate | 4/6 | 1,728,490 | 2,412,370 | 5, update 5,479 | -585 |
| Saturn | S.O.Q.-025 | Alternate | 1/6 | 2,572,990 | 2,756,340 | 2, update 4,822 | +2,738 |
| ST-V | S.O.Q.-004 | Alternate | 3/6 | 2,724,830 | 3,392,480 | 4, update 639 | -2,785 |
| ST-V | S.O.Q.-010 | Alternate | 1/6 | 3,075,130 | 1,888,530 | 2, update 4,765 | +2,510 |
| ST-V | S.O.Q.-025 | Alternate | 3/6 | 4,254,650 | 3,314,670 | 4, update 475 | -511 |

On Saturn, S.O.Q.-004 primary matched every score and gameplay refresh through Stage 2, including all 14,268 Stage 2 updates and the 1,007,170-point clear. Its first differing refresh was Stage 3 update 10,211. The first score difference followed at update 10,657, when the port trailed the disc by ten points. S.O.Q.-004 alternate entered Stage 2 on the disc refresh and first differed in score at update 4,824. Both S.O.Q.-010 routes matched every score and update refresh through Stage 4. Their first Stage 5 score differences were ten points at primary update 5,377 and alternate update 5,479. S.O.Q.-025 first differed in Stage 2 at primary update 4,819 and alternate update 4,822. All nine moving routes generated the original Stage 2 seed.

The secondary SH-2 now starts on the stack selected by each game's firmware. During sprite sorting, ST-V left the return address `0605EEEA` at `060FEFFC`, where the previous port still contained the boot RAM pattern `53454741`. Saturn left `0606432A` at `06000FFC`. Both ports reproduced their original's return address and firmware-ready word. A slot from the previous build of each edition also reloaded, saved again and reproduced the same picture and high work RAM on a cold restart.

Saturn now times the master SH-2's object updates, geometry calculations and sprite-list submission instruction by instruction. The model accounts for overlapping memory access and register writeback, the two reads of a multiply-accumulate instruction, and competition for the sprite DMA bus. A pending SCU interrupt is delivered after the current instruction group retires, including its branch delay slot.

During the measured Saturn Stage 2 transition, the disc waited 11.72 ms for the controller scan and slave processor restart. The previous port allowed 1.54 ms. The port now uses the display scan position to time that wait, accounts for cache and bus timing during sprite decoding, and delivers video DMA completion interrupts during the stage loader’s callbacks.

During stage loads the Saturn CD block now separates the command reply from the interrupt that signals completion of selector or sector-buffer work. Seek and play use the command execution time. The SH-2 accounts for CD register accesses and same-line reads from the tile decoder’s history buffer.

The Saturn interrupt dispatcher now writes the eleven longwords that the Japanese BIOS saves in work RAM, including the previous interrupt mask. A handler sees the firmware return address and the priority installed for its interrupt. Replaying all six moving Saturn routes and the stationary route preserved the stage-end match counts. On the alternate S.O.Q.-004 diagnostic, the Stage 5 boss still produced 91 consecutive enemy-record differences starting at update 12,749. Its score matched the disc on every aligned update.

The Saturn CD library now charges for copying each longword according to its destination. The measured intervals were 24 SH-2 clocks for high work RAM, 33 for low work RAM and 32 for sound RAM. The sprite decoder accounts for back-references on the same cache line. The sound-bank loader also spends time scanning sound RAM and polling the command mailbox. The SCU reads two halfwords even for a byte access. In the Stage 5 primary S.O.Q.-010 capture, the next CD Play command after the last sector of `SND_MP07.BIN` moved from 1.73 ms to 15.19 ms. The original interval was 15.19 ms.

Before the instruction timing change, updating the objects on that Stage 5 route at tick 5,155 took 12.345 ms on the original and 12.086 ms on the port. Setting up the next draw took 3.946 ms and 3.754 ms respectively. Submitting the sprite list took another 0.734 ms and 0.458 ms. The original crossed the refresh boundary during submission and spent 16.32 ms waiting for the following refresh. The port reached the wait earlier and resumed after 0.36 ms.

ST-V S.O.Q.-004 and S.O.Q.-025 matched every score and gameplay refresh through Stage 3. Both entered Stage 4 on the cartridge refresh with the same random seed and score, 1,305,250 and 1,067,020 respectively. Their first score differences were ten points at updates 639 and 475. These preceded the first differing gameplay refresh in Stage 4. S.O.Q.-010 first ran one refresh early at Stage 2 update 4,673. At update 4,765 the port had 569,010 points and the cartridge had 569,020.

Tracing the S.O.Q.-010 hit back to the score write shows both games adding ten at `060271DE`, called from `0602624E`. The cartridge credited the hit during update 4,764. The port first credited a hit during 4,765. The sampled player coordinates still matched. By then, the games were checking different collision records. Adjusting interrupt deferral for SH-2 control-register instructions and the timing of control-register loads left the first Stage 2 score difference in place on both ST-V S.O.Q.-010 and Saturn S.O.Q.-025.

At S.O.Q.-010 Stage 2 update 4,672, the cartridge spent 16.704 ms in the display wait after submitting its sprite list. The port spent 0.034 ms there. A vertical blank interrupt fell on opposite sides of the wait. This accounts for the first one-refresh lead at update 4,673.

Saturn's S.O.Q.-025 primary route shows the same effect in Stage 2. On update 4,748 the disc waited 16.667 ms for display and the port waited 0.321 ms. From object update to geometry the port took 12.220 ms against 12.476 ms on the disc. Geometry to sprite submission took 3.489 ms against 3.544 ms, and submission to the display wait took 0.627 ms against 0.659 ms. Those three shorter intervals put the port into the wait 0.343 ms sooner relative to the start of object processing. The score first differed on update 4,819.

The ST-V controller processor (SMPC) now scans the cabinet pins that operate the EEPROM and sound hardware. The game reads both joysticks and their buttons through separate arcade I/O ports. In the gameplay capture the cabinet scan returned `00 F0` and preserved the other output bytes. The previous port reported a Saturn digital pad and zeroed the remaining bytes. The reference took 1,132 SMPC clocks to scan both ports. The corrected native scan takes 283 µs, down from 357.5 µs. [Cabinet register comparison](stv_cabinet_scan.py)

A separate experiment delayed the scan interrupt to its measured position before vertical blank. In the S.O.Q.-010 Stage 2 checkpoint, this moved the first timing difference from update 4,673 to 4,727 and the first score difference from 4,765 to 4,900. The cold six-stage stationary run then ended at 864,800 against the cartridge’s 863,800. Moving the vertical blank interrupt as well recovered the S.O.Q.-025 Stage 4 clear of 1,189,870, while S.O.Q.-004 lost its previously exact Stage 3 clear. The table uses the cabinet scan correction with the existing interrupt scheduling.

A timing experiment reproduced the S.O.Q.-010 Stage 2 total of 613,270. At S.O.Q.-004 Stage 3 update 4,114, the cartridge's two processors sorted sprites concurrently. The master executed the same 7,743 instructions in the experiment and the reference. Accounting for the secondary processor's memory requests restored the missed refresh at that point. In a replay from boot, the moving S.O.Q.-004 score still diverged at Stage 3 update 7,694, and the stationary route diverged at update 851. The ST-V scores in the table use the firmware correction. The experimental timing changes were excluded after the replay regressions. A separate ST-V test timed both reads of multiply-accumulate instructions. S.O.Q.-010’s first score difference moved from Stage 2 update 4,765 to 5,116, but its ending moved from 24 refreshes early to 2,334 late. The S.O.Q.-025 final score also moved 212,110 points farther from the cartridge. The published build retains the previous ST-V instruction timing.

On ST-V, the BIOS clock change restarts the vertical scan counter and preserves the horizontal scan position. With a blank cabinet EEPROM, the previous build differed on 24 of the 802 ranking pictures after entry, each time “INSERT COIN” blinked. All 802 matched after the BIOS change and before the sound-bus correction. The original opens the ranking on refresh 6,965 with either a blank or factory-programmed EEPROM. Before the sound-bus correction the port opened it on 6,967 with a blank EEPROM and 6,966 with a factory-programmed one. Each ranking lasts 803 refreshes. With a blank EEPROM, the scene byte in work RAM first changes from the BIOS test pattern on refresh 1,230 in the reference and 1,232 in the port. The attract demo began on refreshes 5,084 and 5,088 respectively. With the corrected sound-bus timing and a blank EEPROM, the ranking opens on refresh 6,971. It still lasts 803 refreshes, and 778 of the 802 pictures following entry match every pixel.

On the moving ST-V S.O.Q.-004 route, an enemy first aims in a different direction at Stage 4 update 396. The cartridge and port pass identical coordinates to the angle routine. Both then read address `060FFE26`, below the routine’s table on the game stack. The original reads `4B` and produces angle `75`. The port reads `05` and produces angle `BB`. At Stage 3 update 8,929, the cartridge’s DMA completion callback had stored interrupt vector `4B` in this word. The port handled that interrupt at a different stack depth. The random seed first diverges at Stage 4 update 537, followed by the score at 639.

An instruction-boundary DMA experiment checked for completion as soon as the estimated transfer time had elapsed. The stack still contained `05` at Stage 4 entry, and the moving S.O.Q.-004 Stage 3 clear fell from the exact 1,305,250 to 1,218,530. The published timing change applies only to the sound bus.

The master SH-2 now takes interrupts at translated instruction boundaries, preserves branch delay slots and writes the interrupted instruction address to the stack. The controller scan and slave restart keep the SMPC busy until their measured completion times. During stage loads, the ring decoder and texture catalog use instruction timing. Transfers from high work RAM to the video processors hold the CPU bus. During the Stage 4 load the original started a 128 KiB background transfer from cartridge address `02612080` to VDP2 address `05E00000`. Its vertical blank handler requested the video bus 7.43 ms later. The port now advances cartridge transfers over time and completes the active transfer when the CPU requests the shared bus.

A separate ST-V diagnostic applies inputs by gameplay update and restores the recorded stage seed. It matched 132,678 of 339,373 score samples and 9 of 18 stage-end totals on the moving routes. Each ship matched every score through Stage 3. The first Stage 4 score differences occurred at updates 639, 785 and 475 for S.O.Q.-004, -010 and -025 respectively. The sound-bus correction preserved all three aligned final scores and the 132,678 matched samples. An earlier timing pass matched 132,563 samples and nine stage ends. An earlier build matched all 339,373 aligned samples. With inputs aligned by gameplay update and seeds restored, the rebuilt Saturn port again matched all 683,475 score samples and all 36 stage-end scores. The three Saturn normal-lives recordings matched all 10,160 updates through game over on their original input schedule.

On ST-V, a separate comparison covered the first 1,800 gameplay updates on each ship. All 5,400 matched in score, timing, position, lives, bombs, rank and random state. Of the 5,400 pictures, 5,089 matched every pixel, compared with 5,092 before the sound-bus correction. The total differing pixels decreased from 388,746 to 385,206. The Game Over music check passed. The separate rank HUD brightness check still differs at refresh 5,310 on both builds.

The short Saturn fast-drive regression matched its recorded stereo PCM. All 20 selected pictures matched the Rev A disc pixel for pixel. At native refresh 3,806, the previous expected picture differed from the disc by 1,028 pixels. The updated checkpoint requires all 78,848 pixels on that refresh to match.

In a separate Saturn replay aligned by gameplay update, 801 consecutive pictures matched the disc across the final credits and initials entry. All 12,544 bytes of the Stage 6 turret texture also matched. Both macOS and Linux reproduced the same two of six fixed gameplay pictures. The differing pictures were Stage 5 updates 12,141 and 12,411 and Stage 6 updates 30 and 44,324.

Independent macOS and Linux runs produced identical per-stage and ending reports on all eleven recordings. Both builds included the brief-input correction. The macOS ST-V build also included the subsequent video clock reset correction described above.

A fresh Linux build reproduced every stage and ending result on all nine moving and both stationary routes after the ST-V cabinet scan correction. The macOS arcade build gave the same results on its three moving routes and its stationary route. The linked JSON reports identify the Linux executables. A player-controlled, one-credit Stage 6 clear at a competitive score remains unverified against either original.

The score report records each ending refresh, both final scores, the stage totals, every stage's initial seed and the first differing update. It includes the hashes of both tested executables and all nine recordings. It reports score equality and refresh equality separately. The refresh check covers every gameplay update and the transition to the ending. [Download the score comparisons](six-stage-scores.json)

Run the original-refresh check with the six Rev A and three JUET recordings. The command below requires every score and gameplay update count to match. It also fails if a gameplay update or the ending lands on a different refresh. Omit the final option to check scores and counts alone.

```sh
python3 qa/six_stage_scores.py SATURN_BINARY CUE SATURN_RECORDINGS STV_BINARY CARTRIDGE STV_RECORDINGS results.json --require-matching-refreshes
```

### Independent six-stage run with A held

Both originals were recorded again with S.O.Q.-004 on Normal and three spare lives held. The ship stayed stationary. The controller held A from the first scripted combat input through the ending. The ports used the original refresh schedule and generated their own stage seeds.

| Stage | Saturn disc | Saturn port | ST-V cartridge | ST-V port |
| --- | ---: | ---: | ---: | ---: |
| 1 | 6,000 | 6,000 | 5,000 | 5,000 |
| 2 | 8,000 | 8,000 | 7,000 | 7,000 |
| 3 | 11,000 | 11,000 | 12,000 | 12,000 |
| 4 | 11,800 | 11,800 | 12,800 | 12,800 |
| 5 | 62,800 | 62,800 | 63,800 | 63,800 |
| 6 | 865,800 | 865,800 | 863,800 | 863,800 |

Saturn matched all 115,149 score samples and reached the ending two refreshes early, compared with 17 on the preceding build. ST-V and Enhanced matched all 114,860 score samples and all six stage-clear refreshes, including the 863,800-point ending on refresh 118,551. The previous arcade build reached the ending one refresh early. Within the stages, 12 intervals between adjacent updates still differed. Both games generated the original first-update seed in each stage. The first ST-V refresh difference was in Stage 2. [Per-stage samples, seeds and ending scores](steady-fire-scores.json)

To compare an Enhanced campaign with the cartridge, run `qa/stv_score_replay.py compare` with `--fixed-refresh --enhanced stock` or `--fixed-refresh --enhanced default`. Both Enhanced configurations reproduced the complete ST-V stage reports on all three moving campaigns and the stationary control.

To reproduce the stationary test, record ship 1 with `--steady-fire` in `qa/behavior.py record` and `qa/stv_score_replay.py record`. Name the recordings `steady-saturn-original.csv.gz` and `steady-stv-original.csv.gz`. Run the six-stage command above with those recording directories and `--steady-fire`.

## Earlier six-stage picture and timing comparison, 1 December 2026

All nine recorded routes reached the ending. The tests used the original picture settings, Normal difficulty, and three spare lives held throughout. The fixed-refresh tests replayed buttons on their original refreshes and let the game generate each stage seed. Saturn used one startup offset at the first playable update. ST-V replayed from boot. The aligned tests supplied the recorded stage seed and applied buttons on the matching gameplay update.

| Stage | Saturn stage-end scores on the original schedule | ST-V stage-end scores on the original schedule | Saturn identical aligned pictures | ST-V identical aligned pictures |
| --- | ---: | ---: | ---: | ---: |
| 1 | 6/6 | 3/3 | 70,120/74,363 | 35,913/37,183 |
| 2 | 2/6 | 0/3 | 82,740/85,608 | 41,766/42,624 |
| 3 | 0/6 | 0/3 | 96,854/100,842 | 48,667/50,958 |
| 4 | 0/6 | 0/3 | 78,985/82,347 | 39,035/41,022 |
| 5 | 0/6 | 0/3 | 73,809/77,420 | 36,803/38,722 |
| 6 | 0/6 | 0/3 | 242,933/262,895 | 119,642/128,864 |
| **All six** | **8/36** | **3/18** | **645,441/683,475 (94.44%)** | **321,826/339,373 (94.83%)** |

On aligned inputs, all 36 Saturn and 18 ST-V stage-end scores matched, including all 1,022,848 sampled scores. Each identical picture matched at every visible pixel. The interval between successive updates differed 300 times on Saturn and 296 times on ST-V.

The preceding ST-V build matched 322,442 pictures and had 247 differing update intervals. The current build matched 616 fewer pictures and had 49 more differing intervals despite matching the measured tile-write duration more closely. The aligned endings arrived 67–94 refreshes early on ST-V and 7–35 early on Saturn. The ST-V player-state fields matched on every aligned update. On Saturn, the contents of active enemy records differed on 188 updates across Stages 2, 4, 5 and 6.

| Edition and weapon route | Ship | First Stage 2 update on a different refresh | Original final score | Port final score | Ending difference in refreshes |
| --- | --- | ---: | ---: | ---: | ---: |
| Saturn primary | S.O.Q.-004 | 4,717 | 3,277,630 | 2,570,430 | +1,183 |
| Saturn primary | S.O.Q.-010 | Matched throughout | 2,985,150 | 2,130,570 | -866 |
| Saturn primary | S.O.Q.-025 | 4,749 | 1,487,250 | 1,391,190 | -3,164 |
| Saturn alternate | S.O.Q.-004 | 4,708 | 3,587,170 | 1,966,210 | +4,737 |
| Saturn alternate | S.O.Q.-010 | Matched throughout | 1,728,490 | 3,395,580 | -5,278 |
| Saturn alternate | S.O.Q.-025 | 4,702 | 2,572,990 | 2,232,620 | +4,244 |
| ST-V Arcade | S.O.Q.-004 | 7,142 | 2,724,830 | 2,293,280 | -733 |
| ST-V Arcade | S.O.Q.-010 | 4,666 | 3,075,130 | 2,507,620 | +2,115 |
| ST-V Arcade | S.O.Q.-025 | 4,664 | 4,254,650 | 2,864,760 | -529 |

A positive ending difference means the port finished late. Saturn measures the last playable update and ST-V measures entry into the ending scene. The machine-readable report includes every stage score, the first scoring divergence, per-stage gameplay state mismatches, recording hashes and binary hashes. [Six-stage results](six-stage-accuracy.json)

### Timing fixes and the first remaining difference

Both builds now keep the video bus clock at the end of the current CPU slice when a hardware register uses the last available slot. In Stage 2 trace windows covering 119 refreshes on S.O.Q.-025, the timestamp previously stepped backwards by more than a microsecond 95 times on Saturn and 1,522 times on ST-V. Repeating both traces with the correction found zero backward steps of that size. The ST-V combat tilemap writer also charged for work already included in the translated loop. Across 31 successive writes, the original averaged 3.841 µs per tile. The previous port averaged 5.523 µs and the corrected port averaged 3.858 µs.

The earliest Stage 2 split occurs on ST-V S.O.Q.-025 and Saturn alternate S.O.Q.-025. Both involve finishing the next VDP1 sprite command list near a vertical blank. On the preceding update the original transferred 7,616 bytes to sprite memory in 4,052 SH-2 clocks on ST-V and 7,008 bytes in 3,728 clocks on Saturn. The native SCU copies those lists and raises its completion interrupt in the same operation. Reproducing the transfer duration in isolation still left the first split in place. The time spent linking sprite commands and the ordering of the CPU and video interrupts also differ in the traces.

The separate unassisted Saturn replays matched all 10,160 recorded updates through game over across the three stock ships. The Saturn credits check matched all 801 pictures spanning the end of the credits and initials entry and all 12,544 bytes of the Stage 6 turret texture. The ST-V build used in that earlier comparison entered the ranking display on refresh 6,965 and matched the following 802 refreshes.

Ōbu uses the prepared Sega media and isolated PS1 ship measurements. Both ports matched the 32-update beam test, including target release at Y = 384, and reached the ending with Ōbu. The nine original Sega routes use the three ships present in those originals.

## Stage 1 combat input response, 1 December 2026

The test presses Right or Fire and counts game refreshes from the input to the first rendered picture that differs from an idle replay. Each of the three original ships gave the same result.

The check compares decoded RGB pixels and watches the game's input word through each three-refresh press and release. In an independent ST-V cartridge recording, the game held Right on fields 3,052–3,054 and Fire on 3,059–3,061. Both native input paths reproduced those fields with original picture settings, using a scripted replay or the live controller interface.

| Picture settings | Saturn | ST-V Arcade |
| --- | ---: | ---: |
| Lag reduction and **Preview combat sprites** on (default) | 1 | 1 |
| Lag reduction on, preview off | 2 | 2 |
| Lag reduction off | 4 | 3 |

On both Mac builds, Ōbu also moved and fired after one refresh. The first stock ship repeated that result at six additional input times spanning 630 refreshes in Stage 1. The preview displays the latest sprite positions using the artwork already in video memory. A ship can begin moving one refresh before its banking artwork catches up.

On each Mac edition, a separate 960-refresh combat replay with preview on and off produced identical audio and identical work RAM and video dumps at 11 checkpoints. These measurements end at the rendered picture. Controller polling, presentation and monitor scanout can add time on a player's setup.

```sh
python3 qa/sprite_response.py SATURN_BINARY CUE --all-ships
python3 qa/sprite_response.py ARCADE_BINARY CARTRIDGE --arcade --all-ships
python3 qa/sprite_response.py ARCADE_BINARY CARTRIDGE --enhanced
```

The between-sample test queues a complete press and release before the next SDL sample. In Stage 1 of each edition, eight keyboard taps, eight gamepad button taps, eight remapped trigger taps and eight stick flicks each produced a single player update. The preceding build caught the Saturn keyboard and button cases and missed the other cases. The test also checks the two controller ports for a simultaneous press and release on consecutive fields. Run it with `python3 qa/combat_taps.py EDITION BINARY MEDIA`, where the edition is `saturn`, `stv` or `enhanced`.

The shared background renderer now decodes each eight-pixel tile row once while adjacent pixels use it. All 55 distinct captured video-memory snapshots reproduced the preceding renderer’s RGB output byte for byte. Across eight Apple Silicon scene benchmarks, the median of the scene composition times fell from 1.59 ms to 1.26 ms. Each scene used two pairs of 120 measured compositions after warm-up. The compositor benchmark can be repeated with `terra_compare_layers --benchmark < video-FIELD.bin > frame.ppm`.

On Linux x86-64, the software renderer presented 360 consecutive Stage 1 fields per edition in a separate container with the dummy display and VSync off. Mean intervals were 16.75 ms on Saturn, 16.81 ms on ST-V and 16.69 ms on Enhanced. The respective 95th percentiles were 25.48, 26.56 and 27.36 ms. A CPU-limited container sharing its allocation with campaign tests had much longer stalls. These timings end at SDL presentation and exclude physical controller and display latency.

### Movement during combat slowdown, 2 December 2026

The Mac builds also ran the fixed-clock campaign route from [no_slowdown.py](no_slowdown.py). The first two-refresh combat update on that route occurred between fields 20,989 and 20,991 on Saturn and between 6,210 and 6,212 on ST-V and Enhanced. Lag reduction and sprite preview were enabled throughout.

At each of three consecutive fields, a separate replay changed the movement direction while keeping Fire held. Saturn switched from Right + Up to Left + Down. ST-V and Enhanced added Right. Each result counts refreshes to the first RGB picture that differs from a control replay using the same settings and original controls.

| Edition | Input fields | Original slowdown | No slowdown enabled |
| --- | --- | --- | --- |
| Saturn | 20,988 / 20,989 / 20,990 | 2 / 3 / 2 | 1 / 1 / 1 |
| ST-V Arcade | 6,209 / 6,210 / 6,211 | 1 / 1 / 2 | 1 / 1 / 1 |
| Enhanced | 6,209 / 6,210 / 6,211 | 1 / 1 / 2 | 1 / 1 / 1 |

The two speed settings use the same input schedule. Enabling **No slowdown** can change which gameplay update falls on a given field. The Saturn and arcade checkpoints also occur in different encounters. These samples measure movement in the rendered game image. Physical controller and display latency require a separate measurement.

### Frame pacing measurements, 2 December 2026

The background compositor and CRT filters divide the current picture into batches of rows. The game thread and rendering workers take another batch as soon as they finish one. Input sampling stays at the game’s existing controller reads, and the frame is available for presentation as soon as the last rows finish.

Across eight Apple Silicon scene captures, the median of the per-scene median composition times fell from 1.21 ms to 1.03 ms. The median of the per-scene 95th percentiles fell from 3.13 ms to 2.75 ms. Six of eight scenes improved at the 95th percentile. Each scene used two runs of 120 timed compositions per build, with the build order reversed for the second pair. All 55 distinct video-memory captures produced identical RGB pictures. Both CRT filters also passed their reference-image, resize and scanline checks.

On Windows x64 the same eight compositor benchmarks gave 0.656 ms before and 0.653 ms after for the median, and 1.50 ms before and 1.45 ms after for the 95th percentile. On Mac, all three current builds showed Stage 1 movement and fire after one refresh and movement after one refresh at the tested busy checkpoint with **No slowdown** enabled. All 96 between-sample keyboard, button, trigger and stick taps reached one player update each.

A separate Linux x86-64 container ran each edition twice per build, one game at a time, reversing build order for the second pass. Each table entry combines 720 Stage 1 frames. Values give the preceding build followed by the build with shared row batches, in milliseconds.

| Edition | Mean presentation interval | 95th percentile presentation interval | Median pad sample to presentation | 95th percentile pad sample to presentation |
| --- | ---: | ---: | ---: | ---: |
| Saturn | 16.81 → 16.71 | 19.87 → 20.03 | 5.70 → 5.54 | 7.93 → 8.27 |
| ST-V Arcade | 16.80 → 16.65 | 20.02 → 19.94 | 7.69 → 7.71 | 10.64 → 10.88 |
| Enhanced | 16.76 → 16.78 | 20.16 → 18.83 | 7.48 → 6.87 | 10.87 → 9.25 |

The Mac also ran the full game twice per build and edition with 180 measured fields per run. Under heavy concurrent CPU load, the average of the two presentation-interval 95th percentiles was 101.0 → 101.6 ms on Saturn, 115.5 → 104.0 ms on ST-V and 136.6 → 128.7 ms on Enhanced. The large run-to-run variation limits comparisons of wall-clock latency on that host.

Run `python3 qa/frame_pacing.py EDITION BINARY MEDIA` on macOS or Linux to measure a fixed Stage 1 sequence. The test reports intervals between successful SDL presentations and elapsed time from the most recent desktop pad sample to presentation. It uses a dummy display, software rendering, VSync off and 360 measured frames after warm-up. These figures exclude the physical controller, desktop compositor and monitor.

### Skipping hidden pixels and reusing sprite rotation, 2 December 2026

The compositor now skips a background pixel when the current top layer fully hides it, taking the pattern’s maximum possible priority into account. It also decodes the second colour only for pixels that blend and calculates rotated sprite coordinates once per row. The renderer matched all 55 original RGB captures and 192 additional comparisons covering priority, windows, blending, shadows and signed sprite transforms.

Across the same eight captured scenes, the median of the per-scene 95th-percentile composition times fell from 0.704 to 0.595 ms on Apple Silicon and from 0.795 to 0.610 ms on Windows x64. Each scene improved on both machines. The Mac figures average four runs per build per scene and the Windows figures average two, with 120 timed compositions per run.

A separate Linux Stage 1 comparison pooled 720 presentations per build and edition, reversing build order halfway through. The baseline already includes shared row batches. The differences in full-game presentation timing are small.

| Edition | 95th-percentile presentation interval, ms | 95th-percentile pad sample to presentation, ms |
| --- | ---: | ---: |
| Saturn | 17.17 → 17.09 | 4.51 → 4.34 |
| ST-V Arcade | 17.10 → 17.16 | 5.98 → 6.06 |
| Enhanced | 17.17 → 17.23 | 6.11 → 5.98 |

In all three Mac editions, Stage 1 movement and fire each changed the rendered picture on the next refresh. Movement also took one refresh at the tested busy checkpoint in each edition with **No slowdown** enabled. These tests end at the rendered picture or SDL presentation and exclude controller hardware and monitor scanout.

### Indexed tile scanout and SH-2 cache lookup, 2 December 2026

The renderer decodes eight adjacent indexed background pixels together when horizontal zoom is 1:1. It preserves palette lookup at scanout, including ST-V's per-line colours. For fixed priorities, it visits the frontmost planes first and stops once an opaque pixel hides all remaining planes. The SH-2 timing model also handles hits in the most recently used cache way without moving tags. These changes run within the current emulated field.

The same eight captured scenes rendered faster on both test machines. The median of the eight per-scene 95th-percentile composition times fell from 0.535 to 0.389 ms on Apple Silicon (27%) and from 0.538 to 0.438 ms on Windows x64 (19%). Each scene had 120 timed compositions per run, with four runs per build on Mac and two on Windows, alternating build order.

In a separate 12,000-refresh headless run on the Mac, changing only cache lookup reduced mean user CPU time on ST-V from 20.28 to 19.18 seconds. Saturn measured 12.18 and 12.27 seconds. Each figure averages two runs per build in reversed order. A separate check compared hit/miss results and resulting tag order for 7,500 reads and writes, including empty ways and duplicate tags.

The Linux tests used a dummy SDL software display with VSync off and one game at a time. Each stage and edition contributed two runs of 360 measured presentations per build, reversing build order in the second round. Stage 1 used the standard frame pacing route. Stage 6 used the practice stage loader with rank 117, shot power 4, zero bombs and ten lives, then sampled during live play after handing control to the desktop input path at refresh 6,200. At refresh 6,600 the stage counter, score and RGB picture matched across all four runs of each edition.

| Edition | Stage 1 p95 frame interval, ms | Stage 6 p95 frame interval, ms | Stage 1 p95 pad sample to presentation, ms | Stage 6 p95 pad sample to presentation, ms |
| --- | ---: | ---: | ---: | ---: |
| Saturn | 17.14 → 17.06 | 17.08 → 17.00 | 4.51 → 4.28 | 4.76 → 4.53 |
| ST-V Arcade | 17.15 → 17.06 | 17.03 → 17.00 | 6.06 → 5.67 | 5.66 → 5.30 |
| Enhanced | 17.08 → 17.10 | 17.00 → 16.95 | 5.98 → 5.56 | 5.85 → 5.33 |

The median Stage 1 frame interval ranged from 16.70 to 16.73 ms across the six build and edition combinations. Every measured frame interval in both stages was below 25 ms in both builds. The pad measurements end at SDL presentation and exclude physical controller and display latency.

On macOS, all three editions showed movement and fire on the next refresh at the default Stage 1 checkpoint. Each also showed movement on the next refresh at the tested **No slowdown** combat checkpoint. All 96 short keyboard, button, trigger and stick taps reached exactly one player update, and simultaneous taps on both player ports shared the same press and release fields.

A before-and-after Mac regression ran 150,000 refreshes per edition with a fixed clock, the same ship and inputs, original video settings and three spare lives held. Every recorded timer, stage, gameplay-counter, button and score row matched. The 37 pictures sampled every 4,000 refreshes per edition were byte-identical.

| Edition | Recorded rows matched | First ending refresh in both builds | Score at ending in both builds |
| --- | ---: | ---: | ---: |
| Saturn | 150,000 | 120,831 | 2,022,960 |
| ST-V Arcade | 149,999 | 116,130 | 3,392,480 |
| Enhanced | 149,999 | 116,130 | 3,392,480 |

These scores compare native builds on the same six-stage route. The original-machine replay comparisons below use their own recordings and input schedules.

The desktop snapshot tool now uses the gameplay scanout compositor. Its output matched the previous build on 55 unique captured video-memory images and 192 additional register and sprite-transform comparisons. An independent pixel reference exercises tile flips, screen widths up to 704 pixels, interlace, 4- and 8-bit colour, scrolling across map boundaries, and transparent and opaque palette zero. Run it with `python3 qa/indexed_tiles.py /path/to/terra_compare_layers`.

## Six stages on the original refresh schedule, 1 December 2026

All nine routes reached the ending using the existing reference recordings. The game chose each stage's random seed. Both machines held three spare lives on Normal difficulty. Saturn aligned the first playable update once to account for the shorter native boot, then kept the original button schedule through all six stages. ST-V used the original schedule from boot. Both replay drivers sampled at the reference core's end-of-field scanline.

| Edition and route | Ship | First Stage 2 update on a different refresh | Original final score | Native final score | Ending difference in refreshes |
| --- | --- | ---: | ---: | ---: | ---: |
| Saturn primary | S.O.Q.-004 | 4,717 | 3,277,630 | 2,570,430 | +1,183 |
| Saturn primary | S.O.Q.-010 | None | 2,985,150 | 2,130,570 | −866 |
| Saturn primary | S.O.Q.-025 | 4,749 | 1,487,250 | 1,391,190 | −3,164 |
| Saturn alternate | S.O.Q.-004 | 4,708 | 3,587,170 | 1,966,210 | +4,737 |
| Saturn alternate | S.O.Q.-010 | None | 1,728,490 | 3,395,580 | −5,278 |
| Saturn alternate | S.O.Q.-025 | 4,702 | 2,572,990 | 2,232,620 | +4,244 |
| ST-V Arcade | S.O.Q.-004 | 7,142 | 2,724,830 | 2,672,930 | −1,039 |
| ST-V Arcade | S.O.Q.-010 | 4,666 | 3,075,130 | 2,130,670 | +216 |
| ST-V Arcade | S.O.Q.-025 | 4,664 | 4,254,650 | 2,935,450 | +203 |

A positive ending difference means the port finished late. Saturn measures the last playable update, and ST-V measures entry into the ending scene. All nine Stage 1 scores match. Saturn S.O.Q.-010 also matches through Stage 2 on both routes. That gives **8/36 Saturn and 3/18 ST-V stage-end scores**, with **0/9 matching final scores**. [Stage scores, refresh differences and recording hashes](fixed-refresh-results.json)

Saturn now schedules each scanline using the original fraction of 572,000/9 nanoseconds. On the primary S.O.Q.-004 route, the ending moved 212 refreshes closer and the final score moved 128,860 points closer to the original. On ST-V, removing a second charge for reading compressed graphics bytes moved S.O.Q.-004's first Stage 2 refresh difference from update 5,763 to 7,142. Its first score difference is still at update 7,582. All three ST-V routes reproduced build `126fcb3`'s final scores and ending refreshes. The earliest remaining Stage 2 difference on each edition is one refresh early, on S.O.Q.-025 at update 4,664 in ST-V and update 4,702 on the alternate Saturn route.

On Saturn's alternate S.O.Q.-025 route, Stage 2 update 4,701 set the ready flag at `0x0607AE04` on scanline 257 in the port and 262 in the reference. The original still showed update 4,701 on refresh 21,904, when the port had already reached 4,702. On ST-V, update 4,663 set the equivalent flag at `0x060788CC` on native scanline 219. The cartridge reached that write on scanline 2 of the following field. Its counter reached 4,664 on refresh 20,213, one refresh after the port.

A separate run aligned buttons to gameplay updates and supplied the recorded stage-entry seed. All 683,475 Saturn and 339,373 ST-V score updates matched. The intervals between adjacent gameplay updates differed 300 times on Saturn and 248 times on ST-V. The Saturn post-credits test also matched all 801 pictures and all 12,544 bytes of the Stage 6 turret texture. Ōbu matched its recorded PS1 ship checks and reached the ending on both Sega editions using prepared Sega media.

Each fixed-refresh check takes the matching recording and prepared Sega media.

```sh
python3 qa/saturn_refresh_replay.py BINARY CUE REFERENCE.csv.gz OUTPUT.json --ship N --require-match
python3 qa/stv_score_replay.py compare BINARY CARTRIDGE REFERENCE.csv.gz OUTPUT.json --ship N --fixed-refresh --require-exact-timing
```

Use `--alternate-weapons` for the Saturn alternate recording. Both commands write the per-stage results and return a failing status when the comparison differs.

## Build 126fcb3, 1 December 2026

The same three Sega ships played all six stages on six Saturn routes and three arcade routes. The aligned comparison holds spare lives at three, applies buttons on the matching gameplay update and uses the reference seed at each stage entry. To reproduce the original timing, turn off **Reduce input lag** on Saturn and **Reduce sprite lag** on ST-V Arcade. A picture counts only when every visible RGB pixel matches. A differing interval means the two games took different numbers of refreshes between adjacent gameplay updates in the same stage.

| Stage | Saturn scores | Saturn pictures | Saturn differing intervals | Arcade scores | Arcade pictures | Arcade differing intervals |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 6/6 | 70,118/74,363 | 0 | 3/3 | 35,955/37,183 | 0 |
| 2 | 6/6 | 82,745/85,608 | 35 | 3/3 | 41,791/42,624 | 91 |
| 3 | 6/6 | 96,856/100,842 | 1 | 3/3 | 48,726/50,958 | 20 |
| 4 | 6/6 | 78,917/82,347 | 5 | 3/3 | 39,087/41,022 | 12 |
| 5 | 6/6 | 73,817/77,420 | 27 | 3/3 | 36,904/38,722 | 4 |
| 6 | 6/6 | 242,929/262,895 | 232 | 3/3 | 119,965/128,864 | 126 |
| **All stages** | **36/36** | **645,382/683,475 (94.43%)** | **300** | **18/18** | **322,428/339,373 (95.01%)** | **253** |

Every cumulative score matched on all 683,475 Saturn and 339,373 arcade gameplay updates. The macOS and Linux builds also agreed with each other on every sampled refresh and picture. The local changes added 1,374 exact Saturn pictures and 304 exact arcade pictures. Saturn had 300 differing update intervals, previously 296. The arcade had 253 on both builds. Most occurred in Stage 6.

During combat, the translated master SH-2 now accounts for the SCSP read wait of 24 clocks per 16-bit bus transaction. The Saturn CD drive times the first data sector from the instant a seek finishes. The stage-loading graphics decoder now uses the measured 352-dot SH-2 clock of about 28.64 MHz. This preserves the ordinary-life replay on all three Saturn ships, including all 10,160 recorded updates and the three game-over pauses. All 801 pictures spanning the final credits and initials entry and all 12,544 bytes of the Stage 6 turret texture also match. The VDP1 fixes cover direct-colour transparency and end codes, palette blending, Gouraud shading and zero-size sprite commands.

### Six stages with buttons on the original refresh

These comparisons keep the three-life test assistance and let the game generate its own seeds. On Saturn the two machines start the input schedule together on the first playable update and retain that same offset through the ending. The arcade uses the same schedule from boot. Negative timing values mean the native game finished early. With the original input schedule, 8 of 36 Saturn stage-end scores and 3 of 18 arcade stage-end scores match. All nine final scores differ. On the aligned runs, the Saturn endings move from 2–31 refreshes early on the previous local build to 7–35 early.

| Arcade ship | First different Stage 2 score update | Original final score | Previous native score | Current native score | Fixed-input ending, previous → current | Aligned ending, previous → current |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| S.O.Q.-004 | 7,582 | 2,724,830 | 3,553,870 | 2,672,930 | -2,783 → -1,039 | -41 → -41 |
| S.O.Q.-010 | 4,765 | 3,075,130 | 1,663,370 | 2,130,670 | -711 → +216 | -75 → -70 |
| S.O.Q.-025 | 4,768 | 4,254,650 | 2,195,200 | 2,935,450 | -527 → +203 | -75 → -77 |

| Saturn ship and route | Stage-end scores matched | First different score | Original final score | Native final score | Fixed-input elapsed refresh difference | Aligned elapsed refresh difference |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| S.O.Q.-004, primary | 1/6 | Stage 2, update 4,832 | 3,277,630 | 2,441,570 | +1,395 | -35 |
| S.O.Q.-010, primary | 2/6 | Stage 3, update 1,054 | 2,985,150 | 2,130,570 | -866 | -33 |
| S.O.Q.-025, primary | 1/6 | Stage 2, update 4,819 | 1,487,250 | 1,391,190 | -3,164 | -15 |
| S.O.Q.-004, alternate | 1/6 | Stage 2, update 4,824 | 3,587,170 | 1,966,210 | +4,737 | -9 |
| S.O.Q.-010, alternate | 2/6 | Stage 3, update 894 | 1,728,490 | 3,395,580 | -5,278 | -7 |
| S.O.Q.-025, alternate | 1/6 | Stage 2, update 4,822 | 2,572,990 | 2,232,620 | +4,244 | -16 |

All six Saturn routes enter Stage 2 on the original refresh after the stage-loading change. S.O.Q.-010 matches every score through Stage 2 on both routes. Its first differences are in Stage 3, at updates 1,054 and 894. S.O.Q.-004 first differs at Stage 2 update 4,832, previously 833.

The Saturn fixed-refresh check reuses the existing reference recordings. Run `python3 qa/saturn_refresh_replay.py BINARY CUE REFERENCE.csv.gz OUTPUT.json --ship N` and add `--alternate-weapons` for the alternate route. The optional `--require-match` flag returns a failing exit status if the score, input, update count or refresh differs.

On the separate 5,400-update arcade test, timing, ship, position, lives, bombs, score, rank and random state all matched. This build matched 5,008 complete pictures, previously 5,017. Across those pictures 335,141 of 425,779,200 pixels differed, previously 351,668. The PS1 ship checks use prepared Sega media and recorded ship measurements. Ōbu reached the ending in both editions. [Results by ship, route and stage](refresh-parity-results.json)

## Previously packaged Saturn build

On Normal difficulty, all three ships reached every boss on two controller routes. All 683,475 score updates and all 36 stage-end scores matched. Each stage began with the same clock seed as its reference, and the campaign test held spare lives at three. The separate ordinary-life replays matched all 10,160 Stage 1 updates, including the game-over pauses of 872, 894 and 812 refreshes for S.O.Q.-004, -010 and -025.

| Stage | Whole pictures matched | Pictures compared | Differing update intervals | Updates with differing enemy data¹ |
| --- | ---: | ---: | ---: | ---: |
| 1 | 69,924 | 74,363 | 0 | 0 |
| 2 | 82,579 | 85,608 | 33 | 0 |
| 3 | 96,690 | 100,842 | 1 | 0 |
| 4 | 78,921 | 82,347 | 5 | 0 |
| 5 | 73,705 | 77,420 | 25 | 91 |
| 6 | 242,148 | 262,895 | 232 | 0 |
| **All stages** | **643,967** | **683,475** | **296** | **91** |

¹ Each record check compares all occupied enemy slots at the same SH-2 instruction. The 91 mismatches are consecutive updates 12,749 through 12,839 on the alternate S.O.Q.-004 route. The Stage 5 boss reads below its angle table into a return address left on the interrupt stack. Enemy positions, damage, destruction counts and scores match throughout the encounter.

The Stage 6 turret upload now waits for the busy CD DMA channel. All 12,544 bytes of its texture bank match. At update 19,800 the whole picture now matches, including 1,085 pixels that previously differed. The two-gun picture at update 22,080 also matches. At update 44,324, 23 pixels still differ in a 29 × 2 area. All 801 refreshes spanning the final credits and initials entry match. Across the campaign, 28,460 more complete pictures match than at commit `f2d390b`. The current trace contains all original updates. A separate check of 5,968 original pictures spread across every stage and route found 82,483 differing pixels in 470,564,864 (99.9825% identical).

Busy scenes still run faster overall. The original repeated 663 refreshes and the native game repeated 535 on the six routes. From the first playable update through the last, including all transitions, the native game finished 2 to 31 refreshes early. Before stage-loading work was timed, those runs finished 104 to 134 refreshes early. Each refresh is about 16.7 ms. The nominal NTSC gameplay clock is 59.825687 Hz in the port and 59.826105 Hz in the reference, a difference of about 0.42 ms per minute.

The table samples the native game at the start of vertical blanking, just after the last visible line. A second test reads the native update counter at the same blanking scanline as the original core. At that later point, it observed 683,112 paired updates and 185 differing intervals between comparable adjacent updates. 363 original counters had no separate native sample at that scanline. Every paired score matched.

Use **Reduce input lag Off** to reproduce the original controller and sprite timing. In this earlier build, movement and firing first appeared four refreshes after input in that mode, and two refreshes after input with the option on. Windows, macOS and Linux agreed for all three ships. A separate accelerated-drive replay produced 31 identical cross-platform screenshots over 180,000 refreshes. [Saturn results by ship, route and stage](campaign-fidelity-results.json)

## Previously packaged ST-V Arcade build

On the short combat replay, Stage 1 begins on refresh 2,805 for all three ships. Movement, timing, lives, bombs, score, rank and random state match on all 5,400 updates. 5,013 pictures match every pixel. Across all 425,779,200 pixels, 273,753 differ. Windows, macOS and Linux produce identical pictures on these replays.

The longer replay applies fixed controller inputs by refresh, holds three spare lives and lets each game generate its own random seed. The Stage 1 score matches for every ship. The first gameplay-state difference appears in Stage 2. From that point the same button can arrive on different game updates, and enemy sequences and scores diverge.

| Ship | First differing Stage 2 score update | Native final score | Original final score | Native ending |
| --- | ---: | ---: | ---: | --- |
| S.O.Q.-004 | 7,582 | 2,085,910 | 2,724,830 | 3,760 refreshes early |
| S.O.Q.-010 | 4,765 | 2,356,120 | 3,075,130 | 2,176 refreshes late |
| S.O.Q.-025 | 4,768 | 3,693,440 | 4,254,650 | 629 refreshes late |

The first ship previously reached the arcade ending 1,000 refreshes early on the same fixed-input route. The current build reaches it 3,760 early. Its opening picture is closer to the cartridge, but the full run has a larger timing error.

A second replay applied each button on the same **game update** and supplied the original stage-entry random seed. On all 339,373 updates the port matched the cartridge's player position, ship, spare lives, bomb stock, score, rank and random state. All 18 stage-end scores matched, including the three complete-game scores above. The port calculates every score in gameplay. On these aligned routes the endings arrived 80, 125 and 127 refreshes early for S.O.Q.-004, -010 and -025 respectively.

Stages 1 and 2 naturally produced the original seed on all three ships. Aligning the controller alone recovered every Stage 2 score. At Stage 3 entry the native seeds were already 21, 78 and 69 counts behind the cartridge for the three ships.

The aligned comparison captured the displayed picture at the start of vertical blank and read gameplay state at the reference core's later blanking scanline. Every original update had a paired native picture. Of these, 320,432 matched every pixel (94.42%). All three ships first differed on Stage 1 update 37. On S.O.Q.-004 that difference was 22 pixels on scanline 29, and the next eight pictures matched every pixel. The interval between adjacent gameplay updates differed 471 times across the six-stage runs.

| Stage | Whole pictures matched | Pictures compared | Differing update intervals |
| --- | ---: | ---: | ---: |
| 1 | 35,836 | 37,183 | 0 |
| 2 | 41,712 | 42,624 | 168 |
| 3 | 48,390 | 50,958 | 26 |
| 4 | 38,927 | 41,022 | 12 |
| 5 | 36,637 | 38,722 | 4 |
| 6 | 118,930 | 128,864 | 261 |
| **All stages** | **320,432** | **339,373** | **471** |

### Pictures with fixed controller timing

| Stage | Whole pictures matched | Paired updates | Original-only updates | Native-only updates |
| --- | ---: | ---: | ---: | ---: |
| 1 | 35,833 | 37,183 | 0 | 0 |
| 2 | 16,120 | 42,622 | 2 | 0 |
| 3 | 0 | 50,249 | 709 | 112 |
| 4 | 0 | 41,019 | 3 | 352 |
| 5 | 0 | 38,294 | 428 | 42 |
| 6 | 0 | 125,697 | 3,167 | 3,238 |
| **All stages** | **51,953** | **335,064** | **4,309** | **3,744** |

The comparison pairs the first complete picture for each stage and update number. The native macOS and Linux runs agreed on the refresh and every RGB pixel of all 338,808 gameplay pictures. Later differences from the cartridge include changes in gameplay that accumulated earlier in the run. The per-stage data also records the first and last refresh, the duration and the first differing update interval. [Arcade results by ship and stage](stv_accuracy_results.json)

## Reproduce the comparisons

Use the unfiltered software picture and original sprite timing. The scripts accept local copies of the supported disc or cartridge, the reference core and the BIOS. Record and compare each ship using the same edition and controller route.

- For Saturn, use [behavior.py](behavior.py) for controller traces, [behavior_boundary.py](behavior_boundary.py) for same-instruction enemy and score checks, and [campaign_video_trace.py](campaign_video_trace.py) for every gameplay picture. [campaign_pixels.py](campaign_pixels.py) counts differing RGB pixels in timestamped samples.
- For the Stage 6 textures and ranking sequence, run `python3 qa/credits_timing.py /path/to/TerraDiver /path/to/game.cue /path/to/ship-one.csv.gz --sprite-uploads`. Add `--stage-frames` to check the six fixed pictures. The current differing checkpoints are listed in the six-stage verification above.
- For arcade, use [stv_accuracy.py](stv_accuracy.py) for the short replay or the long score route. Record each ship with `record --all-frames` to measure total differing pixels. On the short replay, `compare --report-only` prints the measurements and `compare --check-baseline` checks the current limits. Add `--enhanced` to compare Enhanced Edition. To check the previously packaged build's limits, use `--check-against qa/stv_accuracy_results.json`. The [campaign video recorder](stv_campaign_video.py) accepts `--ship` and `--last-stage` for both native and reference captures.

To reproduce the aligned arcade replay, record the reference cartridge first, then run the native game against that recording. Select the same ship number in both commands. Add `--require-exact-timing` to the comparison to fail on a different update interval or stage-clear refresh as well as a score or state difference. The optional video trace hashes the displayed 352 × 224 RGB picture at each gameplay update.

```sh
python3 qa/stv_score_replay.py record /path/to/beetle_core /path/to/bios /path/to/sokyugrt.zip \
  /path/to/cartridge.bin /path/to/cabinet.bin private/original.csv.gz --ship 1
python3 qa/stv_score_replay.py compare /path/to/TerraDiverSTV /path/to/cartridge.bin \
  private/original.csv.gz private/aligned.json --ship 1 --video-out private/aligned-pictures.csv.gz
```

Use `qa/stv_campaign_video.py report` with the original cartridge picture trace and the aligned picture trace to compare every displayed pixel. The [Ōbu ship replay](../playstation/README.md) checks both Sega editions against the recorded PS1 ship measurements using only prepared Sega files.
