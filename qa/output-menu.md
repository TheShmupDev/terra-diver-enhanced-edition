# Display-reported output resolutions

Game: Escape → Options → Graphics → Fullscreen resolution, immediately below Window
in Borderless or Fullscreen. In Windowed, that row is Window size and the
renderer always uses Native. The saved fullscreen choice returns when
reentering either fullscreen mode. Native leaves the renderer uncapped. Other rows are distinct dimensions reported by SDL for the game
window's current display; refresh variants collapse. The picker shows seven
rows at a time. Up/down or the mouse wheel scroll; PgUp/PgDn, Left/Right or
controller shoulders move by a page. Enter/A commits the focused choice; Back
returns to Graphics without applying a merely focused row.

The selected resolution sets the internal render raster, not the OS or CRT
signal's fullscreen mode. On a drawable large enough for that raster, 320x240
and 640x480 stay exactly 4:3; projection uses one scale for both axes. Gameplay
Picture size and integer scaling retain their existing calculation in that
raster. Smaller windows render no larger than their drawable. The regular
native-texture path still uses the guest's low-resolution texture (CRT Off
does not add an unnecessary intermediate filter pass).

Only an explicit change writes the existing launcher.ini display/output_resolution
key (native or WxH). Older 1080p settings load as 1920x1080; opening a menu or
falling back never rewrites the profile. When a saved size is absent from a new
display, use Native until it becomes available again. Save failures leave
both the current rendering and file untouched. A standalone session without
an identifiable launcher profile can use the choice without creating one.

Private QA: run qa/output_menu.py GAME OWNED_MEDIA [--arcade] with the real
native Mac game. The fixture uses SDL dummy video/audio, a 4K drawable by
default, an intentionally unsorted synthetic display list (including duplicate
refresh rates, real CRT dimensions and invalid fixture rows), and keyboard
and virtual controller events. It switches to restricted/empty enumerations,
recreates CRT textures, verifies the cap does not itself change window mode,
checks cap removal/restoration when changing Window mode, checks failed saves
and restarts with a contradictory inherited environment. Repeat with
--size 1920x1080. qa/output_resolution.cpp covers unchanged legacy math,
parse/validation and centering of the 4:3 rasters. Real Windows monitor mode
availability and GPU backend testing are outside this Mac fixture.
