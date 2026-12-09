# Desktop OpenGL CRT qualification

SDL owns the compatibility OpenGL context, the destination texture, composition, and present. Both Lottes filters upload only the guest-sized picture. Lite runs one fragment pass; full Lottes runs separate horizontal and vertical passes, with a floating-point intermediate. The final texture is reused by SDL, without CPU readback, at the existing working-raster dimensions. This change does not alter output layout, game timing, renderer selection, or Direct3D. Set `TERRA_CRT_GPU=0` locally to compare the same filter using the existing reference CPU path. Royale still uses that reference path on OpenGL; Direct3D keeps its existing shader backends.

## Hidden correctness fixture

Compile `qa/crt_lottes_gl.cpp` with the release SDL headers/library and `src/desktop/crt_{filters,lottes,lottes_lite,royale}.cpp`, adding `-Isrc/desktop` and the configured build directory (the generated Royale preset header). Use a video backend with native OpenGL, such as Cocoa on macOS. The fixture creates only an SDL hidden window. It compares an asymmetric image to the reference CPU filter, resizes the texture, checks unchanged-frame reuse, and ensures SDL clearing and subsequent overlay drawing still work.

## Gameplay checks

On a real display, run one fixed replay with an isolated settings file containing `[display]`, `crt_filter=lottes-lite`, `vsync=off` and the desired picture mode. Set process-only `SDL_RENDER_DRIVER=opengl`, use `TERRA_OUTPUT_RESOLUTION=1080p` or `native` as intended, and assert that the run logs `CRT: full-quality Lottes Lite on OpenGL GPU` without falling back. Repeat the same replay with `TERRA_CRT_GPU=0`, and then with CRT Off, preserving the renderer, target, output mode, audio driver, screen and replay. Compare in-game picture, overlay, frame cadence, and end-of-run audio queue counts. A hidden fixture or a software driver is not a hardware performance result.
