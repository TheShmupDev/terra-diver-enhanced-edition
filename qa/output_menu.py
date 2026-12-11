"""Exercise the native shared Graphics output choice on a dummy 4K drawable."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, LEFT, DOWN, UP, F11 = 41, 40, 79, 80, 81, 82, 68
STORED = "[display]\noutput_resolution = native\nrenderer = marker\n[online]\nboard_name = QA only\n"


def check(binary, media, arcade, size):
    with tempfile.TemporaryDirectory(prefix="terra-output-menu-") as temp:
        work = Path(temp)
        fifo = work / "keys"
        os.mkfifo(fifo)
        prefs = work / "launcher.ini"
        prefs.write_text(STORED)
        settings = work / "settings.ini"
        settings.write_text("[display]\nvsync = off\ncrt_filter = off\npicture_scale = tv\nfullscreen = true\n")
        log = work / "game.log"
        display_fixture = work / "restrict-display"
        probe = work / "output.dylib"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "sdl3"], text=True))
        subprocess.run(["cc", "-dynamiclib", "-undefined", "dynamic_lookup", *flags,
                        Path(__file__).with_name("output_menu_probe.c"), "-o", probe], check=True)
        env = {**os.environ, "SDL_VIDEO_DRIVER": "dummy", "SDL_AUDIO_DRIVER": "dummy",
               "SDL_RENDER_DRIVER": "software", "TERRA_QA_CONTROLLERS": str(fifo),
               "TERRA_QA_OUTPUT_SIZE": size, "TERRA_OUTPUT_RESOLUTION": "1080p",
               "TERRA_QA_DISPLAY_MODES": str(display_fixture),
               "DYLD_INSERT_LIBRARIES": f"{build_pad(work)}:{probe}", "HOME": str(work),
               "CFFIXED_USER_HOME": str(work)}
        medium = ["--unified-arcade", "--cartridge", media] if arcade else ["--cue", media, "--fast-drive"]
        command = [binary, *medium, "--settings", "settings.ini", "--save", work / "backup", "--out", work,
                   "--scale", "3", "--resume", "1950", "--input", "1:"]
        with fifo.open("r+b", buffering=0) as pad, log.open("wb") as output:
            def press(*keys):
                for key in keys:
                    pad.write(bytes([ord("k"), 0, key]))
                    time.sleep(.13)

            def controller(button):
                pad.write(bytes([ord("b"), 0, button]))
                time.sleep(.2)
                pad.write(bytes([ord("u"), 0, button]))
                time.sleep(.12)

            game = None

            def contents():
                return log.read_text(errors="replace")

            def wait_for(check, label):
                stop = time.monotonic() + 15
                while not check():
                    if time.monotonic() > stop or game.poll() is not None:
                        raise AssertionError(f"{label}:\n{contents()[-2600:]}")
                    time.sleep(.04)

            def expect_preset(preset):
                wait_for(lambda: f"output_resolution = {preset}" in prefs.read_text(), f"saved {preset}")
                assert "renderer = marker" in prefs.read_text() and "board_name = QA only" in prefs.read_text()
                assert "output_resolution" not in settings.read_text()

            def open_output():
                press(ESC, *([DOWN] * 4), ENTER, DOWN, ENTER, DOWN, ENTER)

            try:
                game = subprocess.Popen(command, cwd=work, env=env, stderr=output, stdout=output)
                wait_for(lambda: "resumed at VBlank" in contents(), "initial game")
                assert f"QA drawable {size}" in contents()
                assert prefs.read_text() == STORED and "1920x1080 work canvas" not in contents()
                open_output()
                assert prefs.read_text() == STORED   # Entry is read-only, even with QA env override.
                press(*([DOWN] * 5), ENTER)  # Distinct resolutions only; duplicate 1080p refresh collapses.
                expect_preset("1920x1080")
                if size == "3840x2160":
                    wait_for(lambda: "1920x1080 work canvas" in contents(), "live capped Off")
                press(*([UP] * 5), ENTER)
                expect_preset("native")
                press(ESC, DOWN, DOWN, RIGHT)
                wait_for(lambda: "crt_filter = lottes-lite" in settings.read_text(), "existing neighboring CRT")
                width, height = map(int, size.split("x"))
                if width * 3 // 4 > height:
                    width = height * 4 // 3
                else:
                    height = width * 3 // 4
                width_native = f"QA CRT texture {width}x{height}"
                wait_for(lambda: width_native in contents(), "CRT at native")
                press(UP, UP, ENTER)
                pad.write(bytes([ord("+"), 0, 0])); time.sleep(.3)
                controller(10)  # RB: one page, into the lower half of the scrollable list.
                controller(10)  # Bottom is the real 320x240, not clamped to an HD minimum.
                assert "output_resolution = native" in prefs.read_text()  # Focus, not implicit choice.
                controller(0)
                expect_preset("320x240")
                wait_for(lambda: "320x240 work canvas" in contents(), "CRT low mode")
                wait_for(lambda: "QA CRT texture 320x240" in contents(), "real low-mode texture")
                native_count = contents().count(width_native)
                display_fixture.write_text("1")
                pad.write(bytes([ord("D"), 0, 0]))
                wait_for(lambda: contents().count(width_native) > native_count, "missing display mode falls back")
                expect_preset("320x240")  # Keep the saved preference for the original display.
                low_count = contents().count("QA CRT texture 320x240")
                display_fixture.unlink()
                pad.write(bytes([ord("D"), 0, 0]))
                wait_for(lambda: contents().count("QA CRT texture 320x240") > low_count, "stored low cap restored")
                # Move one row up to 400x300, then simulate an unwritable preference destination.
                previous = prefs.read_text()
                prefs.unlink()
                prefs.mkdir()
                controller(11); controller(0)
                wait_for(lambda: "Output resolution could not be saved:" in contents(), "rollback message")
                assert "Output resolution: 400x300" not in contents(), contents()
                assert "QA desktop" not in contents() and contents().count("QA drawable") == 1
                prefs.rmdir()
                prefs.write_text(previous)
                controller(11); controller(11); controller(0)  # From 400x300 focus to real 640x480.
                expect_preset("640x480")
                wait_for(lambda: "QA CRT texture 640x480" in contents(), "real 480p target")
                native_count = contents().count(width_native)
                display_fixture.write_text("0")
                pad.write(bytes([ord("D"), 0, 0]))
                wait_for(lambda: contents().count(width_native) > native_count, "empty display list")
                expect_preset("640x480")
                display_fixture.unlink()
                pad.write(bytes([ord("D"), 0, 0]))
                wait_for(lambda: contents().count("QA CRT texture 640x480") >= 2, "low mode available again")
                press(ESC)  # Move from the resolution list back to Graphics.
                low_count = contents().count("QA CRT texture 640x480")
                native_count = contents().count(width_native)
                press(F11)
                wait_for(lambda: "fullscreen = false" in settings.read_text(), "windowed mode saved")
                wait_for(lambda: contents().count(width_native) > native_count, "disable fullscreen cap in Windowed")
                assert contents().count("QA CRT texture 640x480") == low_count
                expect_preset("640x480")
                press(ENTER)  # Same row is Window size in Windowed; Enter opens it without changing preference.
                press(ESC)
                expect_preset("640x480")
                press(F11)
                wait_for(lambda: "fullscreen = true" in settings.read_text(), "borderless mode restored")
                wait_for(lambda: contents().count("QA CRT texture 640x480") > low_count, "restore cap in Borderless")

            finally:
                if game and game.poll() is None:
                    game.terminate()
                    game.wait(timeout=10)
        # New boot inherits the opposite preset from its environment. The launcher and game read the
        # active profile value, so restart/edition-switch isn't undone by a stale inherited environment.
        prefs.write_text(STORED.replace("= native", "= 1080p"))  # Legacy values remain valid; no rewrite on boot.
        reloaded = prefs.read_text()
        with log.open("wb") as output:
            game = subprocess.Popen(command, cwd=work, env={**env, "TERRA_OUTPUT_RESOLUTION": "native"},
                                    stderr=output, stdout=output)
            try:
                wait_for(lambda: "resumed at VBlank" in contents(), "restarted game")
                if size == "3840x2160":
                    wait_for(lambda: "1920x1080 work canvas" in contents(), "restored cap")
                assert prefs.read_text() == reloaded
            finally:
                if game.poll() is None:
                    game.terminate()
                    game.wait(timeout=10)
        print(f"{binary.name} {size}: real-mode list, Native/1080p/320x240, CRT resize, hot display change, scroll and rollback passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("media", type=Path)
    parser.add_argument("--arcade", action="store_true")
    parser.add_argument("--size", default="3840x2160")
    args = parser.parse_args()
    check(args.binary.resolve(), args.media.resolve(), args.arcade, args.size)
