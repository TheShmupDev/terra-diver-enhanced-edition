# How closely the native games match the originals

These comparisons use the Japanese Rev A Saturn disc and the JUET 960821 ST-V cartridge in Beetle Saturn with their Japanese BIOSes. They measure the rendered game and guest state. Physical-console output, display latency, other difficulty settings and other controller routes remain unverified.

## Saturn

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

The Stage 6 turret upload now waits for the busy CD DMA channel. All 12,544 bytes of its texture bank match. At update 19,800 the whole picture now matches, including 1,085 pixels that previously differed. The two-gun picture at update 22,080 also matches. At update 44,324, 23 pixels still differ in a 29 × 2 area. All 801 ranking-screen refreshes after the credits match. Across the campaign, 28,460 more complete pictures match than at commit `f2d390b`. The current trace contains all original updates. A separate check of 5,968 original pictures spread across every stage and route found 82,483 differing pixels in 470,564,864 (99.9825% identical).

Busy scenes still run faster overall. The original repeated 663 refreshes and the native game repeated 535 on the six routes. From the first playable update through the last, including all transitions, the native game finished 2 to 31 refreshes early. Before stage-loading work was timed, those runs finished 104 to 134 refreshes early. Each refresh is about 16.7 ms. The nominal NTSC gameplay clock is 59.825687 Hz in the port and 59.826105 Hz in the reference, a difference of about 0.42 ms per minute.

The table samples the native game at the start of vertical blanking, just after the last visible line. A second test reads the native update counter at the same blanking scanline as the original core. At that later point, it observed 683,112 paired updates and 185 differing intervals between comparable adjacent updates. 363 original counters had no separate native sample at that scanline. Every paired score matched.

Use **Reduce input lag Off** to reproduce the original controller and sprite timing. Movement and firing first appeared four refreshes after input in that mode, and two refreshes after input with the option on. Windows, macOS and Linux agreed for all three ships. A separate accelerated-drive replay produced 31 identical cross-platform screenshots over 180,000 refreshes. [Saturn results by ship, route and stage](campaign-fidelity-results.json)

## ST-V Arcade

On the short combat replay, Stage 1 begins on refresh 2,805 for all three ships. Movement, timing, lives, bombs, score, rank and random state match on all 5,400 updates. 5,013 pictures match every pixel. Across all 425,779,200 pixels, 273,753 differ. Windows, macOS and Linux produce identical pictures on these replays.

The longer replay applies fixed controller inputs by refresh, holds three spare lives and lets each game generate its own random seed. The Stage 1 score matches for every ship. The first gameplay-state difference appears in Stage 2. From that point the same button can arrive on different game updates, and enemy sequences and scores diverge.

| Ship | First differing Stage 2 score update | Native final score | Original final score | Native ending |
| --- | ---: | ---: | ---: | --- |
| S.O.Q.-004 | 7,582 | 2,085,910 | 2,724,830 | 3,760 refreshes early |
| S.O.Q.-010 | 4,765 | 2,356,120 | 3,075,130 | 2,176 refreshes late |
| S.O.Q.-025 | 4,768 | 3,693,440 | 4,254,650 | 629 refreshes late |

The first ship previously reached the arcade ending 1,000 refreshes early on the same fixed-input route. The current build reaches it 3,760 early. Its opening picture is closer to the cartridge, but the full run has a larger timing error.

A second replay applied each button on the same **game update** and supplied the original stage-entry random seed. All 339,373 score samples and all 18 stage-end scores then matched. The port calculates those scores in gameplay. Even on these aligned routes the endings arrived 80 to 127 refreshes early.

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
- For the Stage 6 textures and ranking sequence, run `python3 qa/credits_timing.py /path/to/TerraDiver /path/to/game.cue /path/to/ship-one.csv.gz --sprite-uploads`. Add `--stage-frames` to check the six fixed pictures. The three currently differing checkpoints are listed in the Saturn results.
- For arcade, use [stv_accuracy.py](stv_accuracy.py) to reproduce the short replay or the long score route. Use [stv_campaign_video.py](stv_campaign_video.py) to record and compare every picture. Both capture commands accept `--ship` and `--last-stage`.
