# Desktop OpenGL CRT qualification

SDL owns the compatibility OpenGL context, the destination texture, composition, and present. The filters upload only the guest-sized picture. Lite runs one fragment pass; full Lottes runs separate horizontal and vertical passes with a floating-point intermediate. Royale preserves all seven reference stages (beam, downsample, vertical and horizontal diffusion, bright/residual, horizontal bloom, and final vertical-bloom composition) and uses the reference preset/beam lookup. Its intermediate textures never leave the GPU. The final texture is reused by SDL, without CPU readback, at the existing working-raster dimensions. Output layout, game timing, and Direct3D are unchanged. On macOS, an automatic launch with Royale already selected prefers the full-quality OpenGL shader. Other presets, explicit drivers, and the CPU comparison override keep their original behavior. If OpenGL cannot start, SDL can try its remaining renderers. Set `TERRA_CRT_GPU=0` locally to compare the same filter using the existing reference CPU path. Royale requires floating-point render targets and at least two draw buffers; unsupported drivers or allocation failures use the reference CPU path. Direct3D keeps its existing shader backends.

## Hidden correctness fixture

Compile `qa/crt_lottes_gl.cpp` with the release SDL headers/library and `src/desktop/crt_{filters,lottes,lottes_lite,royale}.cpp`, adding `-Isrc/desktop` and the configured build directory (the generated Royale preset header). Use a video backend with native OpenGL, such as Cocoa on macOS. The fixture creates only an SDL hidden window. It compares consecutive asymmetric frames to the CPU references, validates unchanged-frame reuse, resizes the texture and source, switches filters in the same context, and ensures SDL clearing and later overlay drawing still work. More than four code values of per-channel error is a failure.

## Gameplay checks

On a real display, run one fixed replay with an isolated settings file containing `[display]`, `crt_filter=lottes-lite`, `vsync=off` and the desired picture mode. Set process-only `SDL_RENDER_DRIVER=opengl`, use `TERRA_OUTPUT_RESOLUTION=1080p` or `native` as intended, and assert that the run logs `CRT: full-quality Lottes Lite on OpenGL GPU` without falling back (use `lottes-fast` or `royale` for the other filters and check the corresponding names in the log). Repeat the same replay with `TERRA_CRT_GPU=0`, and then with CRT Off, preserving the renderer, target, output mode, audio driver, screen and replay. Compare in-game picture, overlay, frame cadence, and end-of-run audio queue counts. A hidden fixture or a software driver is not a hardware performance result.

For an independent gameplay-pixel comparison, build `qa/crt_royale_gameplay.cpp` the same way and pass one locally captured raw 352×224 or 352×448 BGRX frame. It compares every pixel of the complete 4:3 working image at 1080p and 4K. Keep proprietary reference images out of the repository. `qa/mac_crt_renderer.cpp` separately checks that other presets and explicit driver choices retain SDL's normal selection.

## Measuring application submissions during gameplay

For a private SDL build, add `-DTERRA_QA_SUBMIT_TRACE=ON` to the existing engine CMake configuration. Set `TERRA_SUBMIT_TRACE` to a writable CSV path before launching that engine. Use the same recording, renderer, resolution and audio settings for both runs. Exit normally or use a fixed `--vblanks` endpoint to flush the final samples. Stable builds use the default OFF setting.

The CSV records the guest field, timestamps immediately before and after SDL presentation, and cumulative audio queue counters. Run `python3 qa/submit_timing.py trace.csv FIRST_FIELD LAST_FIELD` on the same combat fields in each recording. It reports submission intervals, time inside SDL, gaps in presented fields and changes in the audio counters within that window. Physical scanout requires a separate measurement.

## Mac CRT Royale comparison for 0.4.44

On an Apple M5 running macOS 26.5.2, the packaged 0.4.43 and 0.4.44 games played the same input with CRT Royale, automatic renderer selection, VSync off and muted CoreAudio. Each row covers four runs in the order 0.4.43, 0.4.44, 0.4.44, 0.4.43. The rates and 95th-percentile intervals below are measured at the application's call to SDL present in a hidden Cocoa window. Each run contributes its final 599 intervals. These measurements cover submission timing only.

| Scene and requested size | 0.4.43 submissions/s | 0.4.44 submissions/s | 0.4.43 p95 (ms) | 0.4.44 p95 (ms) | Empty audio queues per run, 0.4.43 → 0.4.44 |
| --- | ---: | ---: | ---: | ---: | --- |
| Arcade Stage 3, 1920×1080 | 59.83–59.87 | 59.82–59.83 | 19.01–19.39 | 17.16–17.53 | 0, 7 → 1, 0 |
| Arcade Stage 3, 3840×2160 | 45.48–45.58 | 59.82–59.83 | 24.23–24.86 | 17.22–18.61 | 547, 548 → 0, 0 |
| Saturn Stage 1, 1920×1080 | 59.83 | 59.82–59.84 | 17.09–17.15 | 18.27–18.59 | 0, 0 → 0, 0 |
| Saturn Stage 1, 3840×2160 | 54.87–55.75 | 59.82–59.84 | 19.12–19.43 | 18.30–18.73 | 187, 228 → 0, 0 |

Arcade resumed at field 32000 and ended at 32720. Saturn resumed at 4200 and ended at 4920. The native game image at field 32600 (Arcade) and 4800 (Saturn) matched across all eight runs for each edition. The audio counters cover each whole run and recorded zero dropped chunks in all 16 runs. At 1080p, Saturn's 95th-percentile interval increased in both repetitions despite its similar average submission rate.
