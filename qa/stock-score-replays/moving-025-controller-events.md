# Controller interrupts and sprite transfers on the JUET cabinet replay

## 4 December 2026 qualification

A local candidate accounts for SH-2 cache fills when the scene dispatcher changes from block timing to instruction timing. Separate ST-V Arcade and Enhanced processes replayed the unchanged S.O.Q.-025 credit from power-on. Both matched JUET's 47,147 score awards, all 15 tracked gameplay fields at matching refreshes, every stage exit and entry, and the ending at 108,508 with 4,290,670. Each run compared 108,568 refreshes, including 105,028 gameplay pictures. The transition into Stage 5 and both refreshes of the former movement and award split now match.

| Normal-lives tape | Verified Windows editions | Exact timed awards | Final score and refresh | Exact / shared gameplay pictures | First differing picture |
|---|---|---:|---:|---:|---:|
| S.O.Q.-025 ending | ST-V Arcade and Enhanced | 47,147 | 4,290,670 at 108,508 | 103,284 / 105,028 | 3,082 |
| S.O.Q.-004 original | ST-V Arcade and Enhanced | 32,893 | 1,619,490 at 84,306 | 80,292 / 81,101 | 2,802 |
| S.O.Q.-010 original | ST-V Arcade and Enhanced | 35,279 | 1,976,800 at 83,242 | 79,035 / 80,037 | 2,927 |
| S.O.Q.-004 ending | ST-V Arcade and Enhanced | 39,695 | 3,011,730 at 114,052 | 109,549 / 110,850 | 2,802 |

S.O.Q.-004 original and S.O.Q.-010 original both end on JUET through loss of the credit. The separate S.O.Q.-004 ending tape and the S.O.Q.-025 tape reach the ending without a continue or stage reset. Factory-rule tests use separate settings for ST-V Arcade and Enhanced. The JUET comparison uses identical rules and the same input bytes for both editions.

| S.O.Q.-025 stage | Clear refresh | Clear score | Exact / compared pictures | Differing pixel positions | First differing refresh (positions) |
|---|---:|---:|---:|---:|---:|
| 1 | 15,480 | 173,400 | 12,137 / 12,398 | 7,944 | 3,082 (625) |
| 2 | 28,403 | 675,710 | 12,722 / 12,852 | 2,686 | 16,786 (6) |
| 3 | 44,870 | 1,338,920 | 16,265 / 16,382 | 1,355 | 29,685 (21) |
| 4 | 58,824 | 1,668,950 | 13,677 / 13,881 | 4,667 | 45,137 (7) |
| 5 | 71,753 | 2,111,690 | 12,571 / 12,847 | 3,247 | 58,906 (142) |
| 6 | 108,507 | 4,290,670 | 35,912 / 36,668 | 13,079 | 72,329 (12) |

The candidate matches 103,284 gameplay pictures. The 1,744 differing pictures contain 32,978 differing RGB pixel positions. The first is the HUD at refresh 3,082, with 625 positions inside x = 33–207 and y = 7–15. Refresh 3,207 and the ending picture itself are exact. Of 61 pictures starting with the ending, 59 match, with differences at 108,557 and 108,558. Before the shipped build's movement split at 64,090, the candidate gains 772 exact pictures and loses 11 previously exact pictures on the same gameplay refreshes. [Every differing picture, RGB hashes, pixel counts and bounds](moving-025-dispatch-cache-pixel-differences.csv.gz)

Windows capture build `3ef7678c336fdce5a67c93e4218907716ecf4d1c534aec9a5d9c60a4d69a0194` and uninstrumented Mac build `568cfe896a9ed1a3ac0bdf9877e8b6793da020f0bf3855eb930a2606b1af9d52` produced identical normalized award, RAM and RGB ledgers in both editions. An independent normal CMake build `f1eb588339435e4f49ebeae701fd1b99ca2b0fc06e694770d29bdb0932ff5016` emitted the Enhanced PNG used for each comparison with the original lossless framebuffer. Local source integration `6ad089096e63e012b092fe49f512cc4505515db4` also matches all S.O.Q.-025 awards on Enhanced. It differs from the qualified capture on 71 of the 108,568 rendered pictures, with the first difference between builds at refresh 4,660. The integration matches 103,275 gameplay pictures. Its master wait routine omitted one secondary-completion check. The S.O.Q.-025 input SHA-256 is `9e9b6bbd023171f9f671f985b6c21d5c247de5ddd9448fa004139a4bcca2ef06`. JUET 960821 reference source is `7126d65b83b65b4316736434ecca2f5ff4f1a3dd` and the golden core is `15a3fb32ef31ce0a2096fa5f5aedbaaf9f09945916e8aaa1c1fc6c0e3c1b48f3`. [Build and settings identifiers, stage entries, award ledgers and first differences](moving-025-cache-fill-results.json)

The alternative that times the entire dispatcher and shortens controller-register access gives 104,093 exact S.O.Q.-025 pictures and matches its ending. On S.O.Q.-004 it loses award 24,435. In the original trace the sound CPU clears the busy flag at PC `1126` before the SH-2 reads `25A004E0` at refresh 65,260. On this trial it clears the flag after that read. The game queues an additional pair of sound commands, takes 817 extra clocks between matched calls, and posts its draw request too late. JUET makes 57,649 master bus transfers and zero secondary transfers in the 340,490 clocks before the draw. The score-matching cache-fill build restores the order of the acknowledgement and read.

Local development commit `b5beda5` fixes mirrored cache-control readback, secondary BIOS cache enable and restoration from older gameplay slots. All eight Windows credits and both Mac S.O.Q.-025 credits retain the baseline award, RAM and picture streams. Modern and older saves were checked in both editions. The scoring candidate and the more recent rendering trials are on local research branches.

### Manual VDP1 drawing and opening HUD

A synthetic list of 24 skipped commands exposed a hardware difference outside the timed-award check. The JUET reference reports a command pointer of 0 at the PTMR write, 64 at clocks 1 through 263, and 96 at clock 264. The first candidate started both visits one clock early. Local commit `8259017` schedules the first manual visit at clock 1. Its framebuffer and sprite-DMA tests pass. A fresh ST-V Arcade credit on this revision matched all 47,147 S.O.Q.-025 awards and the complete preceding candidate's RGB stream. The Windows and Mac capture variants include the separate master wait routine. The first source integrations omitted its readiness check.

The original candidate branches started before the secondary BIOS fix. Both pass the factory-rules tests. Testing against the new development suite exposes the missing cache-control readback. Local commit `7bf46f7` combines the scheduling change with the cache-control and BIOS fix. Its normal executable passes both editions' factory-rule, practice, save, cold load, repeated retry and damaged-slot checks. It also restores four legacy and current save samples. The framebuffer and sprite-DMA unit tests pass on this combined revision.

On the combined build, the Enhanced comparison covers refreshes 1 through 108,568 of 108,568. It has 47,147 consecutive exact awards and 103,275 exact pictures among 105,028 comparable gameplay pictures. The credit reached its terminal refresh at 108,508.

On the combined build, the ST-V Arcade comparison covers refreshes 1 through 108,568 of 108,568. It has 47,147 consecutive exact awards and 103,275 exact pictures among 105,028 comparable gameplay pictures. The credit reached its terminal refresh at 108,508.

Source commit `209e7afa3eadc6200ea99d0c7fa4da1b8e830eee` restores the missing check in guest routine `0605EEFE`. The generated instruction bodies in all four affected modules agree with the scoring capture after excluding an unused diagnostic counter. The normal executable is `ef1df1ffce94bf2196607b4a978d94cd1e6d4578c48f14f6a62b885128d45f96`. Its sprite and framebuffer tests pass. Its six sampled ST-V Arcade pictures through refresh 5,000 match the scoring capture, including the earlier source-only split at 4,660. The new executable still requires cold full-credit qualification across both editions and the other ships.

A further trial issues the cartridge-to-sound-RAM copy one guest instruction at a time. It removes the 625-pixel opening HUD difference at 3,082 on S.O.Q.-025. On that tape the first remaining picture difference moves to 3,226 in both editions, with nine pixels on row 65 from x = 95 through 103. A separate sound-CPU trial services the sound mailbox before SH-2 shared-RAM accesses. It preserves the original S.O.Q.-004 acknowledgement ordering past the previously lost award. The following counts include every gameplay picture and award through the listed refresh.

| Trial | Tape and edition | Last graded / input refreshes | Exact timed awards / awards so far | Identical / shared gameplay pictures | First differing picture |
|---|---|---:|---:|---:|---:|
| Guest sound copy | 004 ST-V Arcade | 84,366 / 84,366 | 32,893 / 32,893 | 80,307 / 81,101 | 2,927 |
| Guest sound copy | 010 ST-V Arcade | 83,302 / 83,302 | 33,110 / 35,279 | 74,665 / 80,037 | 2,927 |
| Guest sound copy | 025 Enhanced | 106,938 / 108,568 | 46,961 / 46,961 | 101,721 / 103,460 | 3,226 |
| Guest sound copy | 025 ST-V Arcade | 108,568 / 108,568 | 47,147 / 47,147 | 103,289 / 105,028 | 3,226 |
| Guest sound copy | 004 ending ST-V Arcade | 107,706 / 114,112 | 39,039 / 39,039 | 103,269 / 104,506 | 2,927 |
| Manual VDP1 trigger | 010 ST-V Arcade | 65,536 / 83,302 | 27,559 / 27,559 | 61,634 / 62,422 | 2,927 |
| Sound CPU service | 004 ST-V Arcade | 84,366 / 84,366 | 32,893 / 32,893 | 80,661 / 81,101 | 3,084 |

The guest sound-copy trial is rejected for general use. S.O.Q.-010 award 33,111 arrives at 78,799 instead of 78,798, and the credit finishes 10 points below JUET. The separate sound-CPU service trial matches all 32,893 awards on the original S.O.Q.-004 credit and 80,661 of its 81,101 gameplay pictures. Its other ships still require qualification.

WinBox used four disjoint native job allocations with an aggregate ceiling of 14 logical CPUs and 8.5 GiB committed memory after the remote Docker filesystem became read-only. The largest reported job allocation for the main scoring candidate was 464 MiB peak commit. The optional 10-versus-14-CPU build benchmark missed its start window while the replay jobs were active. [Checksums, capture limits and full comparisons](moving-025-cache-fill-results.json)

## Baseline at the start of the investigation

Both ordinary editions reproduced the same S.O.Q.-025 result from power-on. JUET clears all six stages on the unchanged single credit with 4,290,670 points at refresh 108,508. ST-V Arcade and Enhanced both lose the credit in Stage 5 with 1,844,100 at 65,254. They clear Stage 4 on the cartridge refresh, 58,824, with 1,668,950. Stage 5 begins at 58,906 on JUET and 58,907 on desktop. The first movement split is at 64,090. Desktop awards the next 10 points at 64,091, two refreshes before JUET.

| Normal-lives tape | Power-on refreshes per edition | Exact consecutive awards / JUET awards | Pixel-identical / shared gameplay pictures | First picture difference | Desktop terminal score and refresh |
|---|---:|---:|---:|---:|---:|
| S.O.Q.-004 | 84,366 | 32,893 / 32,893 | 79,142 / 81,101 | 2,927 | 1,619,490 at 84,306 |
| S.O.Q.-010 | 83,302 | 27,115 / 35,279 | 59,997 / 62,099 | 2,927 | 1,479,910 at 65,218 |
| S.O.Q.-025 | 108,568 | 27,515 / 47,147 | 59,054 / 61,856 | 3,207 | 1,844,100 at 65,254 |

The comparison used separate ST-V Arcade and Enhanced processes through the normal launcher, player 1 alone, the original video settings and no saved game. Each tape finished even if the credit had already ended. JUET has 43,172 additional gameplay pictures on S.O.Q.-025 and 17,938 on S.O.Q.-010. The two desktop editions produced identical per-refresh RAM, RGB and award streams on each tape. The reference is the emulated JUET 960821 cartridge. A fresh reference build independently reproduced every recorded state row, every available RGB hash and every individual scoring write.

## What the controller actually does

Across the S.O.Q.-025 credit the game made 104,753 controller requests in 105,028 gameplay refreshes. The SMPC raised the status interrupt exactly 7,476 SH-2 clocks after each request. Each successful peripheral scan took 1,132 or 1,133 SMPC clocks. Every peripheral interrupt landed between 35,790 and 35,804 SH-2 clocks before the next VBlank-in service. The instrumentation observed no aborted scans during gameplay on any of the three tapes.

At refresh 3,207 the status interrupt was raised at field timestamp 23,410 and the peripheral interrupt at 388,253. Scheduling the two packets from command acceptance, the guest continuation, the previous scan duration and the raster restored all 134 text pixels on that picture. The same controller-only build reached just 8,836 consecutive awards on S.O.Q.-010. The effect on that ship is traceable to a different subsystem.

## Where the S.O.Q.-010 regression starts

On Stage 3 update 4,070, the controller-only build starts a 1,600-byte cartridge-to-sprite-RAM transfer within 241 clocks of JUET. Its completion interrupt reaches the guest 8,877 clocks after the measured request instruction. JUET takes 6,557. A second, 2,048-byte transfer takes 10,000 clocks through interrupt dispatch on desktop and 8,368 on JUET. The differences accumulate while the game polls its DMA result, before the master posts the sprite-sort job. A complete guest-instruction trace pairs 3,747 call and interrupt sites on this update.

Relative to the preceding VBlank-out handler, the master reaches the draw routine after 338,432 clocks on JUET and 341,907 in the controller-only build. Relative to the following VBlank-out handler, the display wait arrives 1,641 clocks before it on JUET and 963 clocks after it on desktop. The two observations use different interrupt anchors. A scheduler that publishes every eligible cartridge-to-sprite-RAM completion at its calculated transfer deadline recovers this S.O.Q.-010 boundary. Applied with the controller change alone, it moves S.O.Q.-025 award 4,345 one refresh early at 20,359.

The secondary CPU has a smaller, independently measurable discrepancy. On S.O.Q.-010 update 4,070 the real guest posts the FRT signal, the worker finishes its polling loop 14 clocks later and the return signal arrives after 7,343 clocks. A diagnostic that yields between individual secondary bus requests and timestamps the FRT writes returns the signal after 7,354 clocks. Its master sort takes 11,042 clocks against JUET’s 11,089. The ordinary build takes 10,539. Correcting the worker alone still loses the S.O.Q.-010 scoring sequence at award 8,837.

The audit records separate stage exits, entries, terminal scores, first state differences, frame counts and digests for each full capture. [Machine-readable comparison](moving-025-controller-events-audit.json)

## Full-picture test with the controller running at device speed

The controller model used the same scheduling code for every request. Both editions ran each tape from power-on and produced identical RGB and award streams. The first differing picture moved from 3,207 to 3,228 on S.O.Q.-025, from 2,927 to 2,928 on -004, and from 2,927 to 2,940 on -010.

| Ship | Consecutive matching awards | Exact / shared gameplay pictures | Exact pictures gained / lost on shared gameplay | Desktop game over |
|---|---:|---:|---:|---|
| S.O.Q.-004 | 24,433 | 61,198 / 62,579 | 578 / 603 | 1,020,080 at 65,698 |
| S.O.Q.-010 | 8,836 | 30,131 / 33,687 | 252 / 2,949 | 720,180 at 36,650 |
| S.O.Q.-025 | 27,495 | 59,363 / 61,736 | 499 / 190 | 1,842,840 at 65,134 |

A gain counts a picture that was different on the ordinary build and matched JUET on the controller trial. A loss counts the reverse. The comparison requires the same refresh to be in gameplay on all three runs. The first lost previously exact picture was 3,640 on S.O.Q.-025, 3,084 on -004 and 2,940 on -010.

## The second S.O.Q.-010 timing boundary

Servicing the sprite DMA at its deadline and timing the secondary worker kept S.O.Q.-010 aligned through the earlier Stage 3 split. At update 11,186 the master reached the draw routine 1,779 clocks early. Across 190 matched guest call intervals that use the multiply-accumulate instructions, 569 such instructions accounted for 647 clocks of missing time in those intervals. Their immediate instruction steps consumed 1,168 clocks on JUET and 569 in the instrumented desktop build. The ST-V timing decoder omitted both post-increment operand loads. Including them moved wait entry from 1,913 to 1,375 clocks before VBlank-out. JUET entered 664 clocks after it.

The last 32-byte sound-command copy before drawing provides a separate measurement. The game copied from high work RAM to the SCSP mailbox at 25A00700. Between the same two guest calls, JUET spent 786 clocks and the desktop took 424. The reference SCU acknowledges a posted write, then holds the peripheral bus while the target completes it. The stage update also exposed a scheduler discrepancy. Between VBlank-out and drawing, the desktop retired 316,215 master clocks, while its device clock advanced by only 315,115. Its instruction budget spends 257 slots on a normal 256-slot slice. This loses one 400 ns slot at each such boundary.

## Sound bus, CPU clock and cabinet counter

Timing the 16-bit peripheral bus and the multiply-accumulate instructions, alongside the corrected controller packets and sprite DMA service, preserved the S.O.Q.-025 award prefix of 27,515. It also removed the ordinary build’s transient update difference at refresh 21,400. The first differing random-number state was at the Stage 5 entry, refresh 58,906. The Stage 5 movement and first score differences persisted.

| First missed display boundary on this build | Update | JUET wait entry relative to VBlank-out | Desktop wait entry relative to VBlank-out | Consecutive exact awards |
|---|---:|---:|---:|---:|
| S.O.Q.-025, refresh 64,090 | 5,170 | +664 clocks | −630 clocks | 27,515 |
| S.O.Q.-010, refresh 40,768 | 11,186 | +664 clocks | −916 clocks | 11,340 |
| S.O.Q.-004, refresh 65,247 | 5,121 | +588 clocks | −446 clocks | 24,433 |

The three misses occur on different guest work. On S.O.Q.-004 the master reached the draw routine just four clocks after JUET when measured from the preceding VBlank-out handler. It posted the sort 326 clocks early and returned 268 clocks early. On S.O.Q.-010 it reached draw 782 clocks early and posted the sort 1,012 clocks early. On S.O.Q.-025 it reached draw 405 clocks early and posted the sort 639 clocks early.

Retiring each 400 ns CPU slot against the device clock changed an earlier S.O.Q.-010 random seed. The BIOS returned the same four-byte battery-backed counter that JUET uses. JUET supplied 15,279 to the seed routine and then incremented the counter to 15,282 at refresh 15,272. Both native builds wrote 15,282 at the same device time. The ordinary build read the old value 3,430,400 ns before that write. The trial read the new value 768,000 ns afterwards. Both entered Stage 2 on the correct displayed refresh. The resulting seed difference first changed the ship position at 15,713 and score at 16,151.

The display-only trial assigned VDP2 writes their sub-slot execution and bus-completion times. Both S.O.Q.-025 editions still matched all ordinary awards and exactly 59,054 gameplay pictures. Two already-different pictures changed. Across the shared credit, differing pixel positions rose from 81,397,827 to 81,397,841. The 134-pixel text discrepancy at 3,207 persisted.

## Independent capture and the Stage 2 sound upload

The ordinary macOS executable reproduced the Linux S.O.Q.-025 score trace. A headless capture that hashes the compositor’s RGB output matched all 108,568 Linux PNGs at their original refreshes. Its RGB sequence SHA-256 was `48710c63da447de974887a5b24805b6c933fd6de7fd40261a511bbcd878bf371`. The unmodified macOS executable also reproduced all 14 independently saved PNGs, including the early text difference, Stage 5 entry and first score split.

Before the first S.O.Q.-025 movement split at 64,090, 1,643 ordinary gameplay pictures differ by 945,561 pixel positions. Stage 5 accounts for 428 of those pictures and 749,189 positions. Comparing each differing desktop picture with the preceding and following JUET pictures found only one exact neighbor, at 58,910.

On the S.O.Q.-010 Stage 2 load, all 292 observed guest calls could be paired with JUET. The game uploads the same 396,734 sample bytes in 19 transfers. In the reference, 132 uninterrupted chunks of 2,048 bytes take exactly 49,152 SH-2 clocks. The ordinary desktop median is 50,010 clocks per chunk. Including interrupts, all 19 copies together take 9,593,602 clocks on JUET, 9,698,233 on ordinary desktop and 9,698,794 on the controller, worker and precise-slot trial. The complete sound-loading call finishes 96,163 clocks too slowly on ordinary desktop and 111,374 too slowly on the trial. Earlier differences in the ordinary loader compensate before it reads the cabinet counter.

The remote Docker filesystem reported I/O errors and remounted read-only during the subsequent experiments. The complete ordinary and controller-only captures for all three ships and both editions had already been copied. Further testing used the native macOS headless launcher. The audit identifies the binary and input for each completed run.

The 24-clock cartridge-to-SCSP loop also needs to account for interrupts during the upload. On S.O.Q.-010, correcting the copy alone brought the median 2,048-byte interval to 49,152 clocks, but the 19 transfers together finished 60,512 clocks early. Timing the interrupt handlers while the master copied samples brought the total to 9,592,802 clocks, 800 short of JUET. Both transfer trials restored the Stage 2 seed and matched 27,136 consecutive S.O.Q.-010 awards. The next award of 10 points came at 64,823, one field after JUET. With the global controller, worker and CPU-clock changes, both trials still lost S.O.Q.-025 award 4,354 in Stage 2.

Instruction tracing exposed a separate omission in the shared scene dispatcher. For each of the three critical updates, JUET retired 97 dispatcher-address instructions between the preceding VBlank-out and the draw call. The controller and worker trial timed ten. The translated dispatcher had sampled the timing mode when it entered, before it switched that mode on. Among the missing accesses were the literal loads at `06012A4C` and `06012A50`. Rechecking the existing timing flag at the switch restored the ordinary S.O.Q.-025 Stage 5 entry and random seed on refresh 58,906. The movement divergence at 64,090 persisted.

## Full S.O.Q.-004 ending credit

A second normal-lives input tape, `clear-004.tdr`, reaches the ending in both ordinary desktop editions. JUET, ST-V Arcade and Enhanced matched all 39,695 individual scoring writes, including their order and refresh, and every monitored gameplay RAM value. Stage 6 cleared with 3,011,730 at refresh 114,051. The ending began at 114,052 on all three. [Full score and picture comparison](clear-004-picture-results.json)

Of 110,850 shared gameplay pictures, 107,741 matched exactly. The 3,109 differing pictures contained 357,466 differing pixel positions in total. The first difference was 222 pixels at refresh 2,927. The ending picture matched. Of 61 ending and post-ending pictures, three differed, at 114,100 through 114,102. Each had 4,785 differing pixels in the text area. The background text appeared two refreshes later on desktop. The displayed sprite graphics in that area agreed. [JUET refresh ledger](clear-004-juet-fields.csv.gz) · [Pixel counts and bounds](clear-004-pixel-differences.csv.gz)

## S.O.Q.-025 sprite textures and later movement

On four Stage 1 pictures the complete RGB difference matched the preceding refresh’s VDP1 draw-buffer difference at exactly the same pixel positions. The counts were 1,586 at 9,652, 970 at 9,662, 1,277 at 9,674 and 1,273 at 9,680. Every command word and local coordinate in the four contributing command lists agreed. On the draw before 9,652, three commands saw different contents at texture address `05C7BB60`. Before 9,662 the texture hashes agreed at every command fetch, placing that discrepancy later in rendering.

A second probe observed each 16-bit transfer after the word actually reached sprite VRAM and recorded the texture seen by each sprite row. All 24,706 row reads paired by command, geometry and source address across refreshes 9,645–9,680. Every one of the 377 ordinary mismatches received exactly the same sequence of writes and intermediate row contents. The native renderer saw an older texture on 368 reads and a newer one on nine. On the four contributing updates, the median native DMA word arrived between 3,050 and 4,172 SH-2 clocks later than JUET.

The occupied-bank timing trial reduced those 377 texture-read discrepancies to 63. All 63 observed a newer texture. The median DMA arrival on those four updates differed from JUET by between −100 and +88 clocks. Three of the four formerly differing pictures became pixel-identical.

Giving the SH-2 divider its observed result latency removed nearly all the issue-time error from the matched instructions in two Stage 2 updates. Across 148,843 paired instructions on update 4,746 the net difference fell from about 1,900 clocks to 11. On update 4,754 it was 12 clocks across 148,239 instructions. The resulting whole-credit timing trial used the same controller, worker, DMA and CPU scheduling rules at every eligible operation. With ordinary input, it passed the movement boundary at 64,090 and matched 28,070 consecutive awards. Movement first differed at 64,831. The first differing award, number 28,071, was 10 points to 1,843,070 at 64,839 on desktop and 64,841 on JUET. The trial lost the credit in Stage 5 with 1,847,680 at 66,298.

On the same trial, honoring VDP2’s occupied VRAM bank during a high-work-RAM upload carried the credit through Stage 6. On update 5,170 the master entered drawing 56 clocks before JUET and entered the display wait 573 clocks after VBlank-out. JUET entered it 664 clocks after. On update 5,888 the corresponding wait entries were +1,661 and +1,769 clocks. The master was 60 clocks early at the draw call on this update. Neither result uses an injected wait, a ship selector or a refresh selector in the timing rule.

From power-on, ST-V Arcade matched all 47,147 individual score writes, all 15 monitored gameplay fields, every stage exit and entry, and the ending at 108,508. The Stage 4 clear was 1,668,950 at 58,824, Stage 5 cleared with 2,111,690 at 71,753, and Stage 6 cleared with 4,290,670 at 108,507. The instrumented macOS executable SHA-256 was `ea6942f5afebabb42faa1f0e599bc0d65082354d5cda9824c1405bc2aedad308`. This capture recorded timed awards, gameplay RAM and selected screenshots. Full-picture and additional-ship results are recorded separately.

## Separating the controller reply from sprite-worker timing

Reconstructing the SMPC's 4 MHz clock from each guest command, continuation and raster edge predicted the status interrupt, start of scan and peripheral interrupt at the exact JUET SH-2 clock on all 104,753 S.O.Q.-025 gameplay requests. The same calculation matched all 79,933 requests on S.O.Q.-010 and all 80,974 on S.O.Q.-004. After initialization, the calculation carried its own preceding scan duration. The controller waits an integer number of SMPC ticks and measures the previous scan by subtracting two integer counter readings. Fixing the reply at 1,250 microseconds before VBlank matched just 15,292 of the 104,753 S.O.Q.-025 replies. These comparisons use the reference guest's actual command and continuation times. The desktop guest and its interrupt delivery are independent measurements.

The secondary SH-2 cache trace identifies a fill by its four longword reads within a single 16-byte line. After the guest's cache purge, every line address and its fill count agreed between posting the worker and receiving its return. There were 95 fills on S.O.Q.-025 update 5,170, 105 and 103 in the two Stage 2 samples, 97 on S.O.Q.-010 update 11,186 and 95 on S.O.Q.-004 update 5,121. The secondary issued zero cache fills between the preceding VBlank-out and the draw call in all five samples. The master still had missing and additional fills before the sort.

## Ungated S.O.Q.-025 ending in both editions

Separate ST-V Arcade and Enhanced processes each replayed the unchanged normal-lives tape from power-on. Both matched all 47,147 scoring writes, all 15 monitored gameplay fields at matching refreshes, all six stage clear scores and the ending. The two runs produced identical score, RAM and RGB streams over 108,568 refreshes. JUET, ST-V Arcade and Enhanced cleared Stage 6 with 4,290,670 at 108,507 and entered the ending at 108,508.

| Stage | Clear refresh | Score | Identical gameplay pictures | Compared gameplay pictures | First differing refresh (pixels) |
|---|---:|---:|---:|---:|---:|
| 1 | 15,480 | 173,400 | 12,099 | 12,398 | 3,082 (625) |
| 2 | 28,403 | 675,710 | 12,685 | 12,852 | 16,786 (72) |
| 3 | 44,870 | 1,338,920 | 16,194 | 16,382 | 29,685 (130) |
| 4 | 58,824 | 1,668,950 | 13,601 | 13,881 | 45,426 (7) |
| 5 | 71,753 | 2,111,690 | 12,362 | 12,847 | 58,906 (142) |
| 6 | 108,507 | 4,290,670 | 35,626 | 36,668 | 72,329 (7) |
| All six stages | | | 102,567 | 105,028 | |

The 2,461 differing gameplay pictures contain 186,151 differing pixel positions in total. Before the ordinary movement split at 64,090, the count drops from 945,561 pixel positions across 1,643 pictures to 100,191 across 1,205. [Every differing gameplay refresh, both RGB hashes, pixel counts and bounds](moving-025-bank-pixel-differences.csv.gz)

The first remaining difference appears on the first gameplay picture, refresh 3,082. There are 625 differing pixel positions across HUD rows 7 through 15. Both machines write the same 58 text-map words on that refresh. Those stores reach VDP2 between 55 and 59 scanlines earlier on the trial. The 134 previously differing pixels at 3,207 now match. The ending picture and 59 subsequent pictures match. The sole differing post-ending picture is at 108,557.

The private RGB-capture executable SHA-256 is `b37c98579e3193c31e2cf4115fd50b8eb99db3ef06efe88a795085a5b555a6ec`. The uncompressed per-refresh comparison ledger has SHA-256 `74ddabfaecffc87b08473cbb7acd8c82384dcec6264fe615fbf7db18b2e88b49` in both editions. [Build, tape, reference and capture identifiers](moving-025-controller-events-audit.json)

On the S.O.Q.-010 ST-V Arcade regression, all five stage clears before Stage 6 matched JUET. The trial matched 33,110 consecutive awards and 74,118 of 76,549 shared gameplay pictures. Its first differing picture was 3,084. At 78,777 the two machines started from the same RNG state and advanced it ten times on JUET and twelve times on desktop. Award 33,111 brought the total to 1,876,260 at 78,798 on JUET and 78,799 on the trial. The trial credit ended with 1,916,930 at 79,754. JUET ended with 1,976,800 at 83,242.

A separate run exercised the unmodified macOS v0.4.13 executable from the shipped installer. On S.O.Q.-025, every one of its 108,568 ST-V Arcade picture-comparison rows matched the ordinary development capture. Its credit ended in Stage 5 at 65,254.

### Independent edition and ship checks

The ST-V Arcade and Enhanced processes produced identical award, RAM and RGB streams on all four tapes with the occupied-bank build. The original S.O.Q.-004 route matched all 32,893 awards and ended with 1,619,490 on refresh 84,306. It matched 79,791 of 81,101 gameplay pictures. The separate S.O.Q.-004 ending tape, `clear-004.tdr`, matched all 39,695 awards and ended with 3,011,730 on refresh 114,052. It matched 108,860 of 110,850 gameplay pictures. Both S.O.Q.-004 routes first differed visually on refresh 2,802.

The first S.O.Q.-010 object difference in a continuous comparison of the active object pool from 78,588 through 78,780 occurs at 78,739. One object at `0607E780` differs in 11 bytes. The cartridge and desktop pass identical coordinates to the direction calculation. Both get a signed quotient of −37 and read the same address, `060FFEBA`, 74 bytes below the lookup table on the guest stack. The cartridge reads `2030` and returns angle 48. The desktop reads `D9CC` and returns −52. Both machines had last written `060BD9CC` there on refresh 78,738. On JUET the controller status interrupt preempted the software divider at guest PC `06053224` on the next refresh. Its handler saved the return address `06002030` over the old word. The desktop retained the old pointer through the direction calculation. The first subsequent RNG difference occurs 38 refreshes later, and the first differing award occurs 59 refreshes later.

Using the measured 4 MHz controller clock in isolation reproduced all four device timings on 265,660 original gameplay requests across the three ships. With the desktop raster and CPU transaction times as inputs, the same controller model lost S.O.Q.-025 award 4,345 and S.O.Q.-004 award 24,434. Removing only the controller device model or only the secondary CPU cache purge from the occupied-bank build also lost S.O.Q.-025 award 4,345. Each regression came one refresh early.

### Where S.O.Q.-010 gets ahead of the controller

On refresh 78,739 the JUET controller-status dispatcher starts 8,909 SH-2 clocks after the preceding VBlank-out dispatcher. The occupied-bank desktop trial starts it at 8,912. By then the desktop has already returned from the software divider. JUET pushes guest PC `06053224` with a foreground stack pointer of `060FFF0C`. Desktop pushes `0602309C` with a stack pointer of `060FFF18`. The handler consequently saves its own return address 12 bytes higher in RAM. Substituting the independently verified controller sequencer still leaves the desktop stack at `060FFF18`.

The last matching divider instruction before the JUET interrupt executes 103 clocks earlier on desktop. The lead accumulates much earlier in the shared scene dispatcher. Eight intervals contain 79 guest instructions that the desktop accounts for in larger blocks. Together those intervals take 175 fewer clocks on desktop. Other instructions recover part of that difference. JUET makes 34 master cache-line fills within those eight intervals. Across the entire VBlank-out-to-interrupt interval it makes 490 master fills and zero secondary fills.

Timing the dispatcher instruction by instruction returns the interrupt to the divider. The handler then writes the correct `06002030` to `060FFEB8`. Its first RNG divergence moves from refresh 78,777 to 78,785. Award 33,111 still arrives at 78,799, one refresh later than JUET. That trial finishes with 1,916,320 at 79,706. [Interrupt, stack, bus and award evidence](moving-025-controller-events-audit.json)

### VDP1 texture reads across a full credit

A separate trial reads sprite texture rows when the reference drawing processor services a primitive. The S.O.Q.-025 ST-V Arcade credit still matches all 47,147 awards, six clear scores and the ending score of 4,290,670 at refresh 108,508. It matches 103,625 of 105,028 gameplay pictures. The 1,403 differing pictures contain 24,986 differing pixel positions. Compared with the occupied-bank trial, 1,080 pictures become exact and 22 formerly exact pictures differ. The corresponding pixel count falls from 186,151 to 24,986. Refresh 3,082 still differs by 625 HUD pixels. The executable SHA-256 is `6a435869c186bfd4a00d3966a8c2b0480126c75dca3349af6ae594ce07b712e3`.

On ST-V Arcade this change also makes 689 S.O.Q.-010 pictures exact and loses seven, for 74,800 of 76,549 shared pictures. On the original S.O.Q.-004 tape it gains 667 and loses three, for 80,455 of 81,101. Each tape retains the award timing of the occupied-bank build. Separately, replaying the shipped macOS v0.4.13 installer in both editions produces identical score, RAM and picture streams across all 108,568 refreshes of S.O.Q.-025. Both packaged credits end in Stage 5 at 65,254. [Per-build comparisons and checksums](moving-025-controller-events-audit.json)

### Independent Windows replay and the Stage 5 display request

The Windows x86-64 build reached the S.O.Q.-025 ending in separate ST-V Arcade and Enhanced processes. Both matched all 47,147 JUET awards, all six clear scores and refreshes, and the ending at 108,508. Both produced the same raw RGB hash stream across all 108,568 refreshes, SHA-256 `e4eaee1165e0841dfc93b422322a387a92ce5dad87fb6461573bf8e0eb9a1ccc`. The independent macOS processes produced that same stream. The Windows executable SHA-256 is `b16275ee43726689bd31e2c5c90aa62319f96b56c89912ba9bd1771df78ae4bf`. On all four runs, 103,625 of 105,028 gameplay pictures matched JUET. The first difference was 625 HUD pixels at refresh 3,082. [All 1,403 differing refreshes, both picture hashes, pixel counts and bounds](moving-025-draw-service-pixel-differences.csv.gz)

On Stage 5 update 5,170, the original master posts the request for the next displayed frame 694 SH-2 clocks after the nearest VBlank-out interrupt dispatcher. Desktop posts it at +596. On update 5,171 the desktop enters its display-wait function 114 clocks before the interrupt dispatcher, while JUET enters 609 clocks after it. Both still acknowledge the previous request at +493. The new request becomes visible at +527 on desktop and +639 on JUET. Both therefore wait for the same subsequent VBlank. On the later update 5,888, the corresponding request stores occur at +1,695 and +1,799. These measurements follow the actual master writes to guest RAM.

The first Stage 4 picture difference on S.O.Q.-025 consists of seven pixels on raster line 46 at refresh 45,426. The game clears text-map word `0006E28A` from `ED7A` to `EC00`. The display samples the row at clock 320. JUET writes the word at clock 333, and the desktop writes it at clock 284 with a measurement range of 283–285. The sprite buffers and end-of-refresh background memory agree. [Timing traces, frame hashes and register values](moving-025-controller-events-audit.json)

### S.O.Q.-010 controller register transfers

Across seven physical bus trace windows on three ships, 237 of 256 SMPC register reads took zero additional bus clocks and the other 19 took one. All 126 writes took zero. The previously tested desktop model added eight clocks at each such transfer. Charging this register window at the measured bus rate and timing the active scene dispatcher instruction by instruction allowed a fresh S.O.Q.-010 ST-V Arcade credit to match all 35,279 awards and all 15 monitored gameplay fields. Its five stage clear scores and refreshes matched. Both JUET and the trial lost the last life in Stage 6, finishing with 1,976,800 at refresh 83,242. Of 80,037 gameplay pictures, 79,534 were exact. The first difference was at refresh 3,084. The capture executable SHA-256 is `438a4b96799fab0228b84ee97e292cff85d2eb332d1aeb1c62c7ffaf71116504`.

The controller-status handler explains the earlier failure at refresh 78,749. JUET interrupts the guest divider at `0605320A` and its handler writes `06002030` to the stack. The prior dispatcher-only trial enters the interrupt with its foreground stack pointer 12 bytes higher. A subsequent direction-table lookup reads `060B` on that trial and `0600` on JUET. Matching the score stream on the register-bus trial still leaves differences inside interrupt service. It enters 14 of 19 observed interrupts with the same stack pointer and one at the identical guest PC. [Instruction, stack and full-credit evidence](moving-025-controller-events-audit.json)

### Cross-ship check of the controller register timing

Removing the diagnostic probes and running the trial from power-on preserved all 47,147 S.O.Q.-025 award refreshes, all six clear refreshes and scores, and the ending at 4,290,670 on refresh 108,508. The ST-V Arcade trial matched 104,093 of 105,028 gameplay pictures. The first difference was 625 HUD pixels at 3,082. On S.O.Q.-010 it matched all 35,279 awards and 79,534 of 80,037 gameplay pictures. The uninstrumented macOS executable SHA-256 is `4c9d784d1d390a5dce7bdf63a9a845a084a48ea21691e4094c0ab1dfc001a5bb`.

Both S.O.Q.-004 tapes exposed the same regression. JUET awards 10 points at refresh 65,261, bringing the score to 1,019,750. The trial awards them on 65,262. Award 24,435 is the first mismatch. Both trial credits end in Stage 5 with 1,020,320 at refresh 65,726. In update 5,131 JUET posts the next display request to guest address `060788CC` 491 SH-2 clocks before the VBlank-out interrupt dispatcher. The desktop posts it 893 clocks after. The desktop already starts drawing 741 clocks later relative to the previous VBlank-out. The preceding two updates reach the wait within 17 clocks of JUET. The timing trial remains experimental. [Register transfer costs, display request traces and full-credit comparisons](moving-025-controller-events-audit.json)

Replaying a recorded tape now accepts an explicit log path. Two 3,300-refresh cold checks, one per edition, produced identical score writes, monitored RAM and selected images with implicit and explicit logging. Playback continued to reject an external input override. [Replay log verification and checksums](moving-025-controller-events-audit.json)
