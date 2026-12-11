# Desktop OpenGL CRT qualification

SDL owns the compatibility OpenGL context, the destination texture, composition, and present. The filters upload only the guest-sized picture. PVM and Lottes Lite each run one fragment pass. Full Lottes runs separate horizontal and vertical passes with a floating-point intermediate. Royale preserves all seven reference stages (beam, downsample, vertical and horizontal diffusion, bright/residual, horizontal bloom, and final vertical-bloom composition) and uses the reference preset/beam lookup. Its intermediate textures never leave the GPU. The final texture is reused by SDL, without CPU readback, at the existing working-raster dimensions. Output layout and game timing are unchanged. On macOS, an automatic launch with Royale or PVM already selected prefers the full-quality OpenGL shader. Other presets, explicit drivers, and the CPU comparison override keep their original behavior. If OpenGL cannot start, SDL can try its remaining renderers. Set `TERRA_CRT_GPU=0` locally to compare the same filter using the existing reference CPU path. Royale requires floating-point render targets and at least two draw buffers; unsupported drivers or allocation failures use the reference CPU path. Direct3D 11 runs PVM as a single compute pass with the same shader math.

## Hidden correctness fixture

Compile `qa/crt_lottes_gl.cpp` with the release SDL headers/library and `src/desktop/crt_{filters,lottes,lottes_lite,pvm,royale}.cpp`, adding `-Isrc/desktop` and the configured build directory (the generated Royale preset header). Use a video backend with native OpenGL, such as Cocoa on macOS. The fixture creates only an SDL hidden window. It compares consecutive asymmetric frames to the CPU references, validates unchanged-frame reuse, resizes the texture and source, switches filters in the same context, and ensures SDL clearing and later overlay drawing still work. More than four code values of per-channel error is a failure.

## Gameplay checks

On a real display, run one fixed replay with an isolated settings file containing `[display]`, `crt_filter=lottes-lite`, `vsync=off` and the desired picture mode. Set process-only `SDL_RENDER_DRIVER=opengl`, use `TERRA_OUTPUT_RESOLUTION=1080p` or `native` as intended, and assert that the run logs `CRT: full-quality Lottes Lite on OpenGL GPU` without falling back (use `lottes-fast`, `pvm` or `royale` for the other filters and check the corresponding names in the log). Repeat the same replay with `TERRA_CRT_GPU=0`, and then with CRT Off, preserving the renderer, target, output mode, audio driver, screen and replay. Compare in-game picture, overlay, frame cadence, and end-of-run audio queue counts. A hidden fixture or a software driver is not a hardware performance result.

For an independent gameplay-pixel comparison, build `qa/crt_royale_gameplay.cpp` the same way and pass one locally captured raw 352×224 or 352×448 BGRX frame. It compares every pixel of the complete 4:3 working image at 1080p and 4K. Keep proprietary reference images out of the repository. `qa/mac_crt_renderer.cpp` separately checks that other presets and explicit driver choices retain SDL's normal selection.

## Measuring application submissions during gameplay

For a private SDL build, add `-DTERRA_QA_SUBMIT_TRACE=ON` to the existing engine CMake configuration. Set `TERRA_SUBMIT_TRACE` to a writable CSV path before launching that engine. Use the same recording, renderer, resolution and audio settings for both runs. Exit normally or use a fixed `--vblanks` endpoint to flush the final samples. Stable builds use the default OFF setting.

The CSV records the guest field, timestamps immediately before and after SDL presentation, and cumulative audio queue counters. Run `python3 qa/submit_timing.py trace.csv FIRST_FIELD LAST_FIELD` on the same combat fields in each recording. It reports submission intervals, time inside SDL, gaps in presented fields and changes in the audio counters within that window. Physical scanout requires a separate measurement.

New traces also record when drawing begins and how long the frame pacing delay was requested to sleep and actually took. The report breaks the longest submission interval into the previous SDL present, the pacing delay, other work or scheduling time before drawing, and the draw before submission. The timestamps measure wall time on the application thread. Older captures retain the original interval and queue reports.

## Mac CRT Royale comparison for 0.4.44

On an Apple M5 running macOS 26.5.2, the packaged 0.4.43 and 0.4.44 games played the same input with CRT Royale, automatic renderer selection, VSync off and muted CoreAudio. Each row covers four runs in the order 0.4.43, 0.4.44, 0.4.44, 0.4.43. The rates and 95th-percentile intervals below are measured at the application's call to SDL present in a hidden Cocoa window. Each run contributes its final 599 intervals. These measurements cover submission timing only.

| Scene and requested size | 0.4.43 submissions/s | 0.4.44 submissions/s | 0.4.43 p95 (ms) | 0.4.44 p95 (ms) | Empty audio queues per run, 0.4.43 → 0.4.44 |
| --- | ---: | ---: | ---: | ---: | --- |
| Arcade Stage 3, 1920×1080 | 59.83–59.87 | 59.82–59.83 | 19.01–19.39 | 17.16–17.53 | 0, 7 → 1, 0 |
| Arcade Stage 3, 3840×2160 | 45.48–45.58 | 59.82–59.83 | 24.23–24.86 | 17.22–18.61 | 547, 548 → 0, 0 |
| Saturn Stage 1, 1920×1080 | 59.83 | 59.82–59.84 | 17.09–17.15 | 18.27–18.59 | 0, 0 → 0, 0 |
| Saturn Stage 1, 3840×2160 | 54.87–55.75 | 59.82–59.84 | 19.12–19.43 | 18.30–18.73 | 187, 228 → 0, 0 |

Arcade resumed at field 32000 and ended at 32720. Saturn resumed at 4200 and ended at 4920. The native game image at field 32600 (Arcade) and 4800 (Saturn) matched across all eight runs for each edition. The audio counters cover each whole run and recorded zero dropped chunks in all 16 runs. At 1080p, Saturn's 95th-percentile interval increased in both repetitions despite its similar average submission rate.

## Windows GTX 1060 comparison for 0.4.44

The Windows console tests used a GTX 1060 6GB, driver 560.94, an i5-2500K and a 3840×2160 display. The game ran borderless with VSync and Reflex off. The 1080p setting used a 1920×1080 work canvas on the same display. Each timing run used WASAPI with muted game volume and the shipped audio buffering settings.

The table uses a private timing build of the 0.4.44 release source. Each row is one run. Arcade loaded the same Stage 3 slot, played the same inputs and measured fields 5100–5499. Saturn played the same Stage 1 route and measured fields 4301–5500. All fields in these windows were presented, and the sampled native game image matched across runs within each edition. The counts refer to the application's audio queue during the measured fields. No chunks were dropped.

| Scene | Work canvas | Renderer and CRT | Submissions/s | p95 interval (ms) | Intervals over 25 ms | Empty queues |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Arcade Stage 3 | 1080p | OpenGL Lottes Lite | 59.93 | 17.40 | 0 | 40 |
| Arcade Stage 3 | 4K | OpenGL Lottes Lite | 59.94 | 17.64 | 0 | 37 |
| Saturn Stage 1 | 1080p | OpenGL Lottes Lite | 59.84 | 17.15 | 0 | 0 |
| Saturn Stage 1 | 4K | OpenGL Lottes Lite | 59.84 | 17.17 | 0 | 0 |
| Saturn Stage 1 | 1080p | Auto, Direct3D 11 Royale | 59.66 | 17.21 | 9 | 9 |
| Saturn Stage 1 | 4K | Auto, Direct3D 11 Royale | 59.90 | 17.03 | 0 | 0 |

A separate Arcade comparison isolated the raster change using the original Windows compiler and cached objects. Both builds used the same instrumented host object. Each resolution ran the 0.4.43 raster, the changed raster twice, then the 0.4.43 raster again. Every run reproduced the reference Stage 3 image at field 5500.

| Work canvas | Raster | Submissions/s, runs 1 / 2 | p95 interval (ms), runs 1 / 2 | Intervals over 25 ms, runs 1 / 2 | Empty queues, runs 1 / 2 |
| --- | --- | ---: | ---: | ---: | ---: |
| 1080p | 0.4.43 | 59.94 / 59.69 | 17.65 / 17.84 | 0 / 0 | 44 / 48 |
| 1080p | Changed | 59.84 / 59.46 | 17.29 / 17.75 | 6 / 7 | 4 / 15 |
| 4K | 0.4.43 | 59.26 / 59.77 | 18.43 / 17.91 | 0 / 0 | 90 / 48 |
| 4K | Changed | 60.03 / 59.34 | 17.55 / 18.18 | 0 / 0 | 0 / 48 |

The changed raster reduced empty-queue observations in both 1080p repetitions, while the slowest intervals increased. At 4K the repeated results overlapped. These measurements establish application submission cadence on this PC. Display scanout and audible gaps need independent measurements.

Two further 1080p runs recorded drawing and pacing timestamps across fields 3500–5499 of the same Stage 3 slot. The 0.4.43 raster had 27 intervals over 25 ms and the changed raster had eight. In all 35 intervals most elapsed time was between the previous SDL return and the next draw, after subtracting the pacing delay. That span accounted for 82.28 ms of the slowest 83.77 ms interval with the original raster and 51.86 ms of the slowest 52.25 ms interval with the changed raster. Neither interval requested a pacing sleep. The remaining work to isolate is game processing, event handling or Windows scheduling within that span.

### Packaged Windows audio

Separate 1080p OpenGL Lottes Lite runs captured the output of each 0.4.44 game process through WASAPI and recorded the engine's generated stereo PCM. The game volume was 20%. Each capture was restricted to the game process. The rest of the desktop audio was excluded.

- **Saturn Stage 1.** All 5,400 fields produced the same engine PCM as the 0.4.43 reference. The process recording aligned with the engine audio over seconds 55–65, 68–78 and 79–89. A level comparison in 10 ms bins found no attenuations of at least 24 dB lasting 20 ms or longer in either channel in these three windows. The game recorded zero empty queues and zero dropped chunks over the run.
- **Arcade Stage 3.** The image at field 5500 and the last five seconds of generated PCM matched the established Stage 3 reference. The process recording aligned at a constant offset over one eight-second window. In each of two later eight-second windows, matching cues shifted by up to 100 ms relative to one another. A separate level check covered 15.90 seconds of active audio between matched cues across the three windows. It found no stereo losses of 24 dB or more lasting at least 20 ms across the tested alignment range. The game recorded 523 empty-queue observations and zero dropped chunks over the full run. The changing timing remains an open Arcade audio issue.

## Arcade Stage 3 audio comparison for 0.4.45

On the same GTX 1060 and i5-2500K, the game replayed the Stage 3 save at 1080p with OpenGL, Lottes Lite and WASAPI. Windows recorded only the game process. Each run sampled three eight-second windows in the final 30 seconds. The stock and candidate native builds used the same Windows toolchain and the same Arcade rasterizer. A separate run used the public 0.4.44 executable. The candidate skips zero-valued mixer contributions and reuses the upcoming raster deadline. All builds used the existing device queue settings.

| Executable | Empty-queue observations in each complete run | Eight-second windows with constant measured offset |
| --- | --- | --- |
| Public 0.4.44 | 463 | 0 of 3 |
| Native control with the 0.4.44 Arcade renderer | 202, 243 | 4 of 6 |
| Native 0.4.45 candidate | 0, 16, 35 | 9 of 9 |

Each candidate window had constant cue alignment at the 10 ms measurement resolution, with no stereo level losses flagged by the screening tool. Every run reproduced the reference Stage 3 image at field 5500 and the last five seconds of stereo PCM. All six runs reported zero dropped chunks. The queue-empty counter records producer observations. The recordings cover the game output before the physical speakers.

On Apple Silicon, the packaged Arcade executable replayed 5,400 fields headlessly in the same input sequence. Over four runs per version in alternating order, median process CPU time fell from 14.93 to 14.52 seconds (2.8%). The runs generated identical PCM, machine-state traces and seven sampled pictures in a separate parity check. Both packaged Saturn English modes and Japanese matched 0.4.44 through two title loops, including stereo PCM and all sampled pictures.

## Packaged CPU and audio comparison for 0.4.47

The 0.4.46 and 0.4.47 Arcade executables replayed the same 5,400 fields headlessly, four times each in interleaved order. The table shows median process CPU time. The GTX 1060 PC wrote stereo PCM, three native pictures, their video-memory dumps and a state trace in each timed run. All eight runs matched byte for byte on those outputs. The Mac timed the replay without writing captures. Separate package checks matched the full PCM, seven pictures and dumps, and the state trace on Windows, macOS and Linux.

| Hardware | 0.4.46 | 0.4.47 | CPU time saved |
| --- | ---: | ---: | ---: |
| Windows, Core i5-2500K and GTX 1060 | 36.29 s | 35.47 s | 2.3% |
| Apple Silicon | 14.10 s | 13.82 s | 2.0% |

A second test on the GTX 1060 played the Arcade Stage 3 save at 1080p with OpenGL, Lottes Lite, WASAPI and 20% volume. The 0.4.46 controls recorded 155 and 168 empty-queue observations. Three runs of the final 0.4.47 game code recorded 157, 140 and 134. A fourth run using the executable extracted from the release ZIP recorded 166. All six reproduced the reference picture and generated PCM and reported zero dropped chunks. The game-process recordings still showed variable cue timing in Stage 3. The queue counts alone do not measure audible dropouts.

A private diagnostic build of each version cleared the SDL stream once at fields 4200, 4500, 4800 and 5100. Both builds used identical instrumentation and the same gameplay setup. After the last two events, 0.4.47 reached 25 ms of queued audio in 14 and 12 fields. The 0.4.46 control did not reach 25 ms within 120 fields at any of the four points. Both versions stayed below 25 ms for 120 fields after the first two events. Both used the normal 50 ms startup lead and 250 ms capacity.

## CPU and audio comparison for 0.4.48

The 0.4.47 and 0.4.48 Arcade executables replayed the same 5,400 fields four times each, in interleaved order. The table shows median headless process CPU time. Windows wrote the WAV, three pictures, their dumps and a state trace during each timed run. macOS and Linux ran without captures. Compare versions within each row.

| Hardware | 0.4.47 | 0.4.48 | Change |
| --- | ---: | ---: | ---: |
| Windows, Core i5-2500K and GTX 1060 | 35.85 s | 35.58 s | 0.8% less |
| Apple Silicon | 13.95 s | 13.79 s | 1.2% less |
| Linux on WinBox | 15.46 s | 15.50 s | 0.2% more |

Each platform separately matched the previous release's PCM, seven native pictures, video-memory dumps and state trace in Arcade. Saturn matched two title loops in Japanese, Raizing English and Full English, including audio and machine state. The same mode produced the same PCM across all three platforms.

### GTX 1060 Stage 3 playback

These 1080p runs used the same Stage 3 save, Lottes Lite, WASAPI and 20% volume. Windows recorded only the game process. The first candidate used the projected playback lead after the frame wait on both graphics backends. The release uses that prediction on OpenGL and the previous observed-underrun policy on Direct3D 11. Both policies use the original 50 ms startup lead and 250 ms limit.

| Renderer | 0.4.47 empty-queue counts | First candidate | 0.4.48 release executable |
| --- | --- | --- | --- |
| OpenGL | 206, 236, 107, 91 | 68, 56 | 92 |
| Direct3D 11 | 178, 411, 521, 690, 936 | 772, 542, 601, 842 | 709, 704 |

The last two Direct3D controls bracketed the release runs at 690 and 936. An additional diagnostic with the new CPU and mixer code and the unmodified 0.4.47 playback host recorded 867. Direct3D results varied considerably over time. All runs matched the field-5500 picture and final five seconds of generated stereo PCM and reported zero dropped chunks. Cue timing still varied within the eight-second recordings. Each count records the producer finding its audio queue empty.

### Renderer coverage

The packaged executables matched the 0.4.47 reference game image and generated PCM for the same route in both Arcade and Saturn across 70 runs. The GTX 1060 ran Direct3D 11, OpenGL and software rendering. Apple Silicon ran Metal, OpenGL and software rendering in hidden windows. The Linux builder used Xvfb, software OpenGL and SDL software rendering with dummy audio. Each renderer ran with CRT off, Lottes Lite, Lottes and Royale. Each operating system also ran Auto with Royale. The log confirmed the GPU filter path on Direct3D 11 and OpenGL. Comparisons use native game pictures before CRT processing.

A final OpenGL diagnostic cleared the same SDL stream at fields 4200, 4500, 4800 and 5100 in otherwise identical private builds. At the frame boundary, 0.4.48 regained 25 ms of queued audio after 17, 18, 14 and 18 fields. In this comparison 0.4.47 stayed below the threshold for the first 120 fields after the first interruption and reached it after 10, 14 and 58 fields in the other three cases.
