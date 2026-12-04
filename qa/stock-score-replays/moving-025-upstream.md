# S.O.Q.-025 Stage 5 transfer and ending audit

Local development revision `f05d1e54366f000d576108fd2659f78a7042ff9f`. The JUET 960821 reference, ST-V Arcade and Terra Diver Enhanced Edition each ran the unchanged 108,568-refresh tape from power-on with one credit, two starting spares, Normal difficulty and stock video. The tape recorded one coin and one Start. The cartridge and desktop runs used fixed controller inputs and clock.

| S.O.Q.-025 run | Consecutive matching awards | Credit outcome | Refresh | Score |
|---|---:|---|---:|---:|
| JUET 960821 | 47,147 | Ending | 108,508 | 4,290,670 |
| ST-V Arcade, development | 27,515 | Stage 5 game over | 65,254 | 1,844,100 |
| Enhanced, development | 27,515 | Stage 5 game over | 65,254 | 1,844,100 |
| Two forced waits alone, ST-V diagnostic | 28,070 | Stage 5 game over | 67,402 | 1,852,730 |
| Two forced waits with the VDP2 timing experiment, ST-V diagnostic | 47,147 | Ending | 108,508 | 4,290,670 |
| Two forced waits with the VDP2 timing experiment, Enhanced diagnostic | 47,147 | Ending | 108,508 | 4,290,670 |

The ordinary editions produced identical pictures, field-end state and award sequences across all 108,568 refreshes. Stage 4 cleared at 58,824 with 1,668,950. Stage 5 began at 58,906 on JUET and 58,907 on desktop. The first movement difference on Stage 5 was at 64,090. The first of two 10-point awards arrived at 64,091 on desktop and 64,093 on JUET. Desktop lost the last ship at 64,988. JUET also cleared Stage 5 at 71,753 with 2,111,690 and Stage 6 at 108,507 with 4,290,670.

Of 61,856 shared gameplay pictures, 59,054 matched outright. The remaining 2,802 differed at 81,397,827 pixel positions. Another 43,172 gameplay refreshes occurred solely on JUET. The first visual difference was 134 pixels at 3,207. Stage 4's first picture difference was at 45,137. Its score and clear refresh still matched. The reference replay reproduced all 47,147 award writes, all 108,568 field-end RAM rows and all 106,069 recorded image hashes from refresh 2,500 onward.

## Where update 5,888 gets ahead

Master CPU instruction traces followed the same controller command, DMA requests, sprite sort and display wait on both systems. The earlier diagnostic delayed the display waits on game updates 5,170 and 5,171, which allowed the desktop to reach update 5,888 on the same input and position as JUET. Loading the desktop checkpoint reproduced the cold two-wait run's update, score and both position words on all 26 checked refreshes around the split. The checkpoint with the added transfer timing reproduced those values on all 821 checked refreshes.

At refresh 64,830, during update 5,887, both systems requested 2,048 bytes from high work RAM `06094998` to VDP2 VRAM `05E7B000`. JUET's SCU took 3,072 clocks to transfer the page. Each 32-bit word used two 16-bit writes to a bank whose active display allocation added two clocks per halfword. The reference reproduced this rate across 13 consecutive 2,048-byte pages and one 992-byte tail. The ordinary engine copies this class of gameplay background transfers immediately. The cold two-wait desktop dispatched the completion interrupt 206 clocks after the guest enabled the DMA. JUET took 3,290. The experimental timing measured 3,287 on desktop.

From the preceding VBlank-out dispatch, JUET entered the master sort after 464,675 clocks and the cold two-wait desktop after 462,122, a 2,553-clock lead. The next VBlank-out dispatch was itself about 700 clocks later on JUET relative to the preceding one. Measuring against that next dispatch gives the previously observed 1,853-clock lead. Charging the background transfer moved the cold desktop display wait from 1,489 clocks before the interrupt to 1,638 clocks after it. JUET entered 1,769 clocks after it.

There is an earlier interrupt-order difference. Both systems wrote the same INTBACK command with nearly identical phase. In the checkpoint trace, JUET serviced its status and peripheral replies 8,953 and 373,769 clocks after the preceding VBlank-out dispatch. Desktop serviced them after 1,821 and 4,731. The isolated background-transfer correction moved the display wait across the boundary while retaining the existing controller schedule.

## What still prevents ordinary ending parity

The reference issued no high-RAM-to-VDP2 upload in the two earlier split fields. On update 5,170 the ordinary desktop entered the display wait 1,260 clocks before VBlank-out, and JUET entered 664 clocks after. A separate checkpoint test removed one forced wait at a time from the combined experiment. Keeping only the wait on update 5,170 restored movement through refresh 64,091. Keeping only the wait on update 5,171 still split movement at 64,090. The work needed to replace these waits remains open. JUET's secondary CPU had returned to its polling loop 4,412 and 4,557 clocks before the master read completion on these two updates. Matching the observed 606-clock shortfall in the first master sort alone would still leave its display wait about 654 clocks early, with the other work held fixed.

Both combined diagnostics matched all six clear scores and refreshes and every individual award. Their 105,027 shared gameplay pictures included 101,284 exact matches and 3,743 differing pictures, for 1,244,079 differing pixel positions. One original gameplay picture at the Stage 5 entry had no matching desktop gameplay scene. The field-end update counter differed at 21,400 and 84,869. P1 position, latched input, score, lives, bombs and rank agreed throughout the diagnostic credit. Both diagnostics still showed the 134-pixel difference at 3,207. These runs establish the effect of the two injected waits on this tape. World-record parity remains unverified on the ordinary builds.

## Cross-ship decision

| Ship | Development exact award prefix | Transfer experiment exact award prefix | Pictures restored | Previously exact pictures lost |
|---|---:|---:|---:|---:|
| S.O.Q.-004 | 32,893 | 32,893 | 10 | 12 |
| S.O.Q.-010 | 27,115 | 8,836 | 1 | 2,880 |
| S.O.Q.-025 | 27,515 | 27,515 | 5 | 2 |

The standalone bank correction moved S.O.Q.-010 award 8,837 from refresh 33,648 to 33,649 and ended the credit in Stage 3 at 720,180. On S.O.Q.-004 it introduced an 11-pixel difference at 12,725 and a 3,259-pixel difference at 27,579. A second implementation published VRAM writes at the SCU's 127-clock service intervals and reproduced both losses. The earlier S.O.Q.-004 transfers use the same high-RAM source, destination bank and write rate as the Stage 5 uploads. These results support retaining the development engine.

The sampled WinBox container maximum was 5.28 GiB, including cache and other jobs. The quota stayed at 14 CPUs and 9 GiB. The container recorded zero out-of-memory kills during the measurements.

| Identifier | SHA-256 |
|---|---|
| Development Linux executable | `0d2297529a57eb54ea9c8c81d7e36deb7893cf04f24138261c8ece84f5f9eae2` |
| S.O.Q.-025 tape | `9e9b6bbd023171f9f671f985b6c21d5c247de5ddd9448fa004139a4bcca2ef06` |
| JUET cartridge ZIP | `96e3369f56c433d7099f8367f3cc4caa3a162d9deb4c4f88f65fc420a74d2520` |
| Video settings | `2b370919f150bd741b4215611d8ded57e36b19eb63336c8987e543fbb6cf67a0` |
| Two-wait Linux diagnostic | `7639d9f57d5fb9ac9957b96b9ee6f8d530eb0c91ab0d5d7556472fa4c426e443` |
| Combined Linux diagnostic | `8a0a24ff910093edef580d2ef8fa54b5859daa60fce85d0db6692943ab678859` |

The machine-readable audit includes the per-stage pixel and award counters, SH-2 event timestamps, build and reference identities, and each experiment's first remaining discrepancy. [Audit JSON](moving-025-upstream-audit.json)
