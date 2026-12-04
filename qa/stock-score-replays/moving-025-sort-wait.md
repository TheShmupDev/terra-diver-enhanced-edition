# Normal-lives arcade parity on the S.O.Q.-025 ending tape

The JUET 960821 cartridge cleared Stage 6 at refresh 108,507 and entered the ending one refresh later with 4,290,670. ST-V Arcade and Terra Diver Enhanced Edition both ended their credit in Stage 5 at refresh 65,254 with 1,844,100. The Linux and macOS runs played the entire 108,568-refresh tape and produced identical award and pixel digests across platforms.

## Development build

| Stage | JUET gameplay refreshes | Shared pictures | Pixel-exact | First differing picture | JUET clear refresh and score | Desktop clear refresh and score |
|---|---:|---:|---:|---:|---|---|
| 1 | 12,398 | 12,398 | 11,977 | 3,207 | 15,480 · 173,400 | 15,480 · 173,400 |
| 2 | 12,852 | 12,852 | 12,648 | 16,786 | 28,403 · 675,710 | 28,403 · 675,710 |
| 3 | 16,382 | 16,382 | 16,098 | 28,488 | 44,870 · 1,338,920 | 44,870 · 1,338,920 |
| 4 | 13,881 | 13,881 | 13,575 | 45,137 | 58,824 · 1,668,950 | 58,824 · 1,668,950 |
| 5 | 12,847 | 6,343 | 4,756 | 58,910 | 71,753 · 2,111,690 | Credit ended |
| 6 | 36,668 | 0 | 0 | — | 108,507 · 4,290,670 | Unreached |

The editions matched 59,054 of 61,856 shared gameplay pictures. The 2,802 differing pictures contained 81,397,827 differing RGB pixel positions. JUET played 43,172 additional gameplay refreshes. The first visual difference was 134 pixels at refresh 3,207. The first field-end game update difference was at 21,400. Stage 4 cleared on the same refresh, and Stage 5 began at 58,906 on JUET and 58,907 on desktop.

The first 27,515 of 47,147 cartridge awards matched in order, amount, running total and refresh. Desktop produced 27,776 awards. Award 27,516 took the score to 1,831,540 at 64,093 on JUET and 64,091 on desktop. The first movement difference was at 64,090. The three desktop death flags rose at 64,254, 64,725 and 64,988.

## Two consecutive waits in Stage 5

| Update | JUET display-wait entry | Development entry | Experimental worker entry |
|---:|---:|---:|---:|
| 5170 | +664 clocks | -1,260 clocks | -1,042 clocks |
| 5171 | +609 clocks | -504 clocks | -298 clocks |

Positive values mean the guest entered the wait after the VBlank-out interrupt. JUET had already finished its secondary sprite worker at the master’s completion read on both updates. Accounting for worker instructions and shared-bus access moved the waits later by 218 and 206 clocks. Both still caught the earlier interrupt.

The isolated two-wait intervention reproduced another 555 consecutive score awards and matched movement through 64,830. The next movement difference was at 64,831. The first different award moved to 64,838 on desktop and 64,841 on JUET. At the next split, update 5,888 entered the same display wait 1,769 clocks after VBlank-out on JUET and 1,489 before it in the diagnostic. The master entered its sprite sort 1,853 clocks early there, before the sorter itself accumulated further timing error. The diagnostic credit ended at 67,402 with 1,852,730.

## Cross-ship checks

| Ship | Development exact award prefix | Worker exact award prefix | Worker pictures restored | Previously exact pictures lost |
|---|---:|---:|---:|---:|
| S.O.Q.-004 | 32,893 | 32,893 | 12 | 9 |
| S.O.Q.-010 | 27,115 | 27,118 | 24 | 4 |
| S.O.Q.-025 | 27,515 | 27,515 | 4 | 1 |

The bounded worker introduced a 19-pixel difference at Stage 4 refresh 46,571. Across S.O.Q.-025 it produced 1,103 additional differing pixel positions. The simpler sorter-only model also lost the previously exact picture at 46,571. The verified development engine is retained.

The S.O.Q.-004 picture reference covers all 81,101 gameplay refreshes, and all 84,366 field-end samples agree with the independently saved stock-cartridge trace. The S.O.Q.-010 and S.O.Q.-004 image comparisons use the ST-V Arcade entry point. Both editions were checked individually on the S.O.Q.-025 ending tape.

## Run identifiers

- JUET 960821 cartridge SHA-256 `96e3369f56c433d7099f8367f3cc4caa3a162d9deb4c4f88f65fc420a74d2520`
- Reference core commit `7126d65b83b65b4316736434ecca2f5ff4f1a3dd`
- S.O.Q.-025 tape SHA-256 `9e9b6bbd023171f9f671f985b6c21d5c247de5ddd9448fa004139a4bcca2ef06`
- Video settings SHA-256 `2b370919f150bd741b4215611d8ded57e36b19eb63336c8987e543fbb6cf67a0`
- Development tooling `b5f04b684fe78d81f323efb3723bc580861d02cf` with local timing changes identified in the JSON.
- Linux development executable `8c4fee19b92287c36c9a59aeb857f1b335845ec52962dc6a37a356d37053fb9e`
- macOS development executable `e172498369efd4ad6d0e9a68925f82815925eb6a85fb77c8d692128bf6232da7`
- Linux experimental worker executable `6b06c375bbbdd58db577e81e8f0afbf7d174110113e2e895c3ce43450c0fa567`
- macOS experimental worker executable `cd77d790c7e31e81c73fc5ae757f2d7c587396b00b93a55e780e4e88dc3668bb`

WinBox kept its 14-CPU quota and 9 GiB memory limit. Host swap pressure interrupted Docker access during an unbounded diagnostic run. Three experimental processes were stopped, and the original captures completed in the same container.
