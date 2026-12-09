"""Exercise the native shared Graphics output choice on a dummy 4K drawable."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import time

from pad_fixture import build_pad

ESC, ENTER, RIGHT, LEFT, DOWN = 41, 40, 79, 80, 81
STORED = "[display]\noutput_resolution = native\nrenderer = marker\n[online]\nboard_name = QA only\n"


def check(binary, media, arcade, size):
    with tempfile.TemporaryDirectory(prefix="terra-output-menu-") as temp:
        work = Path(temp)
        fifo = work / "keys"
        os.mkfifo(fifo)
        prefs = work / "launcher.ini"
        prefs.write_text(STORED)
        settings = work / "settings.ini"
        settings.write_text("[display]\nvsync = off\ncrt_filter = off\npicture_scale = tv\n")
        log = work / "game.log"
        probe = work / "output.dylib"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "sdl3"], text=True))
        subprocess.run(["cc", "-dynamiclib", "-undefined", "dynamic_lookup", *flags,
                        Path(__file__).with_name("output_menu_probe.c"), "-o", probe], check=True)
        env = {**os.environ, "SDL_VIDEO_DRIVER": "dummy", "SDL_AUDIO_DRIVER": "dummy",
               "SDL_RENDER_DRIVER": "software", "TERRA_QA_CONTROLLERS": str(fifo),
               "TERRA_QA_OUTPUT_SIZE": size, "TERRA_OUTPUT_RESOLUTION": "1080p",
               "DYLD_INSERT_LIBRARIES": f"{build_pad(work)}:{probe}", "HOME": str(work),
               "CFFIXED_USER_HOME": str(work)}
        medium = ["--unified-arcade", "--cartridge", media] if arcade else ["--cue", media, "--fast-drive"]
        command = [binary, *medium, "--settings", "settings.ini", "--save", work / "backup", "--out", work,
                   "--resume", "1950", "--input", "1:"]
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
                press(ESC, *([DOWN] * 6), ENTER, DOWN, DOWN)

            try:
                game = subprocess.Popen(command, cwd=work, env=env, stderr=output, stdout=output)
                wait_for(lambda: "resumed at VBlank" in contents(), "initial game")
                assert f"QA drawable {size}" in contents()
                assert prefs.read_text() == STORED and "1920x1080 work canvas" not in contents()
                open_output()
                assert prefs.read_text() == STORED   # Entry is read-only, even with QA env override.
                press(RIGHT)
                expect_preset("1080p")
                if size == "3840x2160":
                    wait_for(lambda: "1920x1080 work canvas" in contents(), "live capped Off")
                press(LEFT)
                expect_preset("native")
                press(DOWN, RIGHT)
                wait_for(lambda: "crt_filter = lottes-lite" in settings.read_text(), "existing neighboring CRT")
                widths_native = "QA CRT texture 2880x2160" if size == "3840x2160" else "QA CRT texture 1440x1080"
                wait_for(lambda: widths_native in contents(), "CRT at native")
                press(81)  # VSync; do not change it.
                press(41, ENTER, DOWN, DOWN)  # Return to Graphics; focus Output resolution again.
                pad.write(bytes([ord("+"), 0, 0])); time.sleep(.3)
                controller(14)  # D-pad Right
                expect_preset("1080p")
                if size == "3840x2160":
                    wait_for(lambda: "QA CRT texture 1440x1080" in contents(), "CRT resized to cap")
                controller(13)  # D-pad Left
                expect_preset("native")
                if size == "3840x2160":
                    wait_for(lambda: contents().count(widths_native) >= 2, "CRT resized back to native")
                previous = prefs.read_text()
                prefs.unlink()
                prefs.mkdir()  # A filesystem save failure, even when QA is running as an admin.
                press(RIGHT)
                wait_for(lambda: "Output resolution could not be saved:" in contents(), "rollback message")
                assert contents().count("Output resolution: 1080p") == 2, contents()
                assert "QA desktop" not in contents() and contents().count("QA drawable") == 1
                prefs.rmdir()
                prefs.write_text(previous)
            finally:
                if game and game.poll() is None:
                    game.terminate()
                    game.wait(timeout=10)
        # New boot inherits the opposite preset from its environment. The launcher and game read the
        # active profile value, so restart/edition-switch isn't undone by a stale inherited environment.
        prefs.write_text(STORED.replace("= native", "= 1080p"))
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
        print(f"{binary.name} {size}: live Native/1080p, CRT resizing, input, re-entry and rollback passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("media", type=Path)
    parser.add_argument("--arcade", action="store_true")
    parser.add_argument("--size", default="3840x2160")
    args = parser.parse_args()
    check(args.binary.resolve(), args.media.resolve(), args.arcade, args.size)
