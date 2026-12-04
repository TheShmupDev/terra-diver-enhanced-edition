# S.O.Q.-025 controller and sprite-sort timing

The ordinary ST-V Arcade and Terra Diver Enhanced Edition builds both end the unchanged single credit in Stage 5 with **1,844,100 at refresh 65,254**. The emulated JUET 960821 cartridge reaches the ending with **4,290,670 at refresh 108,508**. The first desktop movement difference is at 64,090. Award 27,516 adds 10 points to reach 1,831,540 at 64,091 on desktop and 64,093 on JUET.

Both ordinary editions played all 108,568 refreshes from power-on through the usual `port.py play` entry point. They produced identical field-end RAM, pictures and awards. Of 61,856 refreshes on which both desktop and JUET were in gameplay, 59,054 pictures matched exactly and 2,802 differed at 81,397,827 pixel positions. The first difference was 134 pixels at refresh 3,207. JUET played a further 43,172 gameplay refreshes. Stage 4 cleared at 58,824 with 1,668,950 on all three. Stage 5 began at 58,906 on JUET and 58,907 on desktop.

## What makes the Stage 5 wait arrive early

The controller command started within six SH-2 clocks of its JUET phase. The timing of its peripheral reply differed by almost an entire field. JUET dispatched it 373,764 clocks after the preceding VBlank-out and ordinary desktop dispatched it after 4,742. On JUET the interrupt displaces renderer instructions and data from the master CPU cache. The next pass through the same drawing code takes 620 additional clocks on game update 5,170 and 685 on 5,171. A probe delivered that reply at the controller's computed deadline and measured the resulting cache-line fills between the same guest instructions on all three runs.

| Work after the interrupt, before VBlank-in | JUET clocks, code/data fills | Desktop clocks, code/data fills | Timed reply clocks, code/data fills |
|---|---|---|---|
| Update 5,170, PC `06010482` to `0600C0B4` | 32,128 · 248/374 | 31,637 · 199/365 | 32,588 · 254/388 |
| Update 5,171, PC `0600C204` to `06058DDE` | 30,916 · 232/364 | 30,400 · 187/349 | 31,191 · 209/359 |

The second difference is inside the sprite sorter. Before each job, the secondary SH-2 reads its cache control register at `FFFFFE92`, sets the purge bit and writes it back at guest PC `0605EEDC`. An earlier desktop experiment modeled the worker's instructions and shared-bus traffic while retaining its cache across jobs. On each of these two jobs, that model issued 526 writes and two uncached reads, and missed all 17 instruction-line fills and 78 data-line fills. Honoring the guest's purge restored all 95 fills on **each** job. The resulting counts matched JUET by access type and physical address. The master sorter performed 13 instruction fills and 226 data fills on the first job, and 13 and 229 on the second.

JUET's secondary CPU contributed 567 newly observed bus clocks over 81 arbitration events during the first master sort and 518 over 67 during the second. These count clocks added while bringing the secondary forward at a master bus request. The observer recorded zero such clocks before job submission and from sort return to display-wait entry. The secondary was already waiting for its next job when the master checked completion.

| Checkpoint timing | Update 5,170 | Update 5,171 |
|---|---:|---:|
| JUET display wait relative to VBlank-out | +664 | +609 |
| Ordinary display wait, using the matched update for each measurement | −1,260 | −504 |
| Timed controller replies and cache-purging worker enabled only in the five-field test window | +744 | +1,489 |
| JUET master sort duration | 11,694 | 11,818 |
| Five-field experiment master sort duration | 11,764 | 11,889 |

Positive values put wait entry after the interrupt. In the five-field experiment all 36 observed rows from 64,084 to 64,119 matched JUET for update, score, RNG and both position words. There was no injected display delay. Hardware event timing and the one-field Stage 5 entry difference still need cross-ship qualification before this can establish parity on an ordinary build.

Keeping the timing worker warm across successive jobs separated the two CPUs’ purges. With controller replies timed and only the master purge honored, the first display wait still arrived 367 clocks before VBlank-out. With only the secondary purge honored, it arrived 573 clocks after VBlank-out, and the second wait arrived 962 clocks after it. The master also writes its cache control register when it acknowledges job completion, in the return delay slot at `0605EF18`. The zero-wait full-credit diagnostic honors this master write throughout the credit. Only the secondary work and the two controller reply deadlines use the five-field observation window.

## Background transfers on the other ships

The earlier background-transfer experiment charged occupied VDP2 banks for each write and advanced the existing 31-word high-RAM read counter. On S.O.Q.-010 the first affected game state was refresh 33,646. JUET had reached update 4,071 with pad value 1, while the experiment was still on update 4,070 with pad value 0. The first scoring error followed at 33,648. There was no background upload in the surrounding 62-refresh desktop observation. At update 4,070, JUET reached the display wait 1,641 clocks before VBlank-out. Ordinary desktop arrived 298 clocks before it, and the combined transfer experiment arrived 767 clocks after it.

Applying only the transfer duration preserved the S.O.Q.-010 baseline of 27,115 consecutive awards. Advancing only the counter also preserved the award at 33,648, then first lost award 11,341. Applying both lost award 8,837. Counting all high-RAM source reads, including palette transfers, restored the 27,115-award baseline even with the background duration enabled.

A separate power-on census traced the remaining counter offset back before the credit. The first 1,165 high-RAM transfers had identical source, destination, byte count and counter phase. JUET then began a background upload at refresh 1,959. Desktop first issued two more pairs of 160-byte and 128-byte sprite transfers and began the upload at 1,962. Those 144 extra longwords account for the change from phase 7 on JUET to phase 27 on desktop. By update 4,070 the first sprite command copy started at phase 15 on JUET, 0 on ordinary desktop, 29 in the earlier transfer trial, and 8 with complete source accounting.

On S.O.Q.-004, the original transfer experiment damaged 11 pixels at 12,725 and 3,259 at 27,579. All 15 recorded field-end gameplay values agreed with JUET on both pictures. The preceding background uploads ended thousands of refreshes earlier. Counter advance alone reproduced the first picture loss. The second required both the counter change and the transfer delay. Leaving the existing sprite counter alone preserved both of these pictures.

## Fresh complete-credit comparisons

Each desktop entry below represents two independent power-on runs, one in ST-V Arcade and one in Enhanced, with the same unchanged inputs, Normal difficulty and two starting spares. Both editions produced identical award, gameplay-state and picture streams in each pair. All 108,568 tape refreshes were captured. The fresh cartridge run reproduced all 108,568 RAM rows, all 106,069 available picture hashes starting before gameplay, and all 47,147 award writes.

| S.O.Q.-025 timing | Exact award prefix | Last credit event | Matched/shared gameplay pictures | Differing pixel positions |
|---|---:|---|---:|---:|
| Ordinary development | 27,515 | Game over at 65,254, score 1,844,100 | 59,054 / 61,856 | 81,397,827 |
| Computed peripheral reply, one imposed wait, timed background uploads | 47,147 | Ending at 108,508, score 4,290,670 | 101,284 / 105,027 | 1,244,079 |
| Controller replies, cache-purging worker, timed background uploads, zero imposed waits | 47,147 | Ending at 108,508, score 4,290,670 | 101,283 / 105,027 | 1,227,790 |

| JUET stage | JUET clear refresh and score | Zero-wait diagnostic clear refresh and score | Exact/shared gameplay pictures | First differing picture |
|---|---:|---:|---:|---:|
| 1 | 15,480 · 173,400 | 15,480 · 173,400 | 11,978 / 12,398 | 3,207 |
| 2 | 28,403 · 675,710 | 28,403 · 675,710 | 12,649 / 12,852 | 16,786 |
| 3 | 44,870 · 1,338,920 | 44,870 · 1,338,920 | 16,098 / 16,382 | 28,488 |
| 4 | 58,824 · 1,668,950 | 58,824 · 1,668,950 | 13,575 / 13,881 | 45,137 |
| 5 | 71,753 · 2,111,690 | 71,753 · 2,111,690 | 11,827 / 12,846 | 58,910 |
| 6 | 108,507 · 4,290,670 | 108,507 · 4,290,670 | 35,156 / 36,668 | 72,025 |

The diagnostic matched the picture on the ending refresh. Of the 61 ending and post-ending refreshes on the tape, 59 matched. The differing refreshes were 108,557, 108,558.

## Whole-credit cross-ship decision

The following counts compare the candidate and ordinary build at the same JUET gameplay refresh. A gain is a previously different picture becoming exact. A loss is a previously exact picture becoming different.

| Timing change | Ship | Exact award prefix | Exact pictures gained | Exact pictures lost |
|---|---|---:|---:|---:|
| Charge the occupied bank, preserve the sprite counter | S.O.Q.-004 | 32,893 | 5 | 7 |
| Charge the occupied bank, preserve the sprite counter | S.O.Q.-010 | 27,115 | 4 | 7 |
| Charge the occupied bank, preserve the sprite counter | S.O.Q.-025 | 27,515 | 6 | 1 |
| Charge the occupied bank, count all high-RAM reads | S.O.Q.-004 | 32,893 | 19 | 15 |
| Charge the occupied bank, count all high-RAM reads | S.O.Q.-010 | 27,115 | 5 | 6 |
| Charge the occupied bank, count all high-RAM reads | S.O.Q.-025 | 27,515 | 3 | 2 |

The full-credit sorter experiment applied the cache purge to every timed sprite job. S.O.Q.-004 first diverged in movement at 37,232 and score at 37,234. Its award prefix fell from 32,893 to 8,495, ending at 38,230 with 509,560. The five-field diagnostic isolates the cache and controller mechanisms. Its field gate and the cross-ship regressions prevent using it to qualify an ordinary world-record run.

## Removing the test window

These power-on trials applied the specified change on every eligible guest operation in the credit. The values are consecutive JUET awards matched on the original refresh.

| Whole-credit timing change | S.O.Q.-004 | S.O.Q.-010 | S.O.Q.-025 |
|---|---:|---:|---:|
| Honor master cache purge only | 32,893 | 11,340 | 27,515 |
| Timed sprite worker, honor its own purge only | 8,495 | 8,836 | 27,515 |
| Timed worker, honor both CPUs’ purges | 8,495 | 8,836 | 27,515 |
| Publish controller packets at the device deadline, with both cache purges | 8,495 | 8,836 | 4,353 |

On the zero-wait diagnostic, 287 shared pictures changed relative to the two-wait diagnostic. Five previously different pictures became exact and six previously exact pictures differed. Across the credit the total fell by 16,289 differing pixel positions. The first change between diagnostics occurred at 5,075. The master cache-purge rule also acts before the Stage 5 test window.

The standalone master purge restored S.O.Q.-025 pictures 20,142 and 46,390, and lost the previously exact picture at 46,571. On S.O.Q.-010 this standalone change first altered the update and input at 40,768 and the score at 40,769. Applying only the secondary purge and timed worker across gameplay reproduced the S.O.Q.-004 split at 37,232 and the S.O.Q.-010 split at 33,646.

## Reproduction identifiers

| Artifact | SHA-256 |
|---|---|
| S.O.Q.-025 single-credit input | `9e9b6bbd023171f9f671f985b6c21d5c247de5ddd9448fa004139a4bcca2ef06` |
| JUET 960821 cartridge ZIP | `96e3369f56c433d7099f8367f3cc4caa3a162d9deb4c4f88f65fc420a74d2520` |
| JUET award-observer executable | `c503cc29b4361ac5d77140003c95cecc481c947c2ff8e16024615dc15a160c04` |
| Desktop video settings | `2b370919f150bd741b4215611d8ded57e36b19eb63336c8987e543fbb6cf67a0` |
| Ordinary Linux executable | `0d2297529a57eb54ea9c8c81d7e36deb7893cf04f24138261c8ece84f5f9eae2` |
| One-wait Linux diagnostic | `770c5153ff42d5703d0d5e87a67a208f50d7ad0c2162cdb9c93e66861ef00e7a` |
| Zero-wait Linux diagnostic | `7dbfaaf37f859a0d898f3c6e24fd894a51481ec19b4b7f507bbd80171e5579f8` |

The runtime source was `f05d1e54366f000d576108fd2659f78a7042ff9f`. The container limit was 14 CPUs and 9 GiB. Peak sampled total container memory was 5.47 GiB, including file cache. Its memory pressure and out-of-memory counters remained zero.

The machine-readable audit contains both editions’ per-stage counts, first differences, archive hashes, and results from the rejected timing probes. [Audit JSON](moving-025-controller-cache-audit.json)
