"""Pack the S.O.Q-026 pilot card from an SLPS-01172 selector VRAM capture.

The input is 1024 x 512 little-endian 16-bit GPU words, captured with the
fourth pilot highlighted. Texture pages hold the artwork without the HUD.
"""
import argparse
import ctypes
import hashlib
from pathlib import Path
import tempfile
import sys
from PIL import Image, ImageDraw, ImageFont


def pack(vram, font):
    if len(vram) != 1024 * 512 * 2:
        raise ValueError("Expected one PlayStation GPU VRAM image.")

    def rectangle(left, top, width, height):
        return b"".join(vram[y * 2048 + left:y * 2048 + left + width] for y in range(top, top + height))

    # Preserve the two independent 256-colour CLUTs and their indexed art.
    art = rectangle(0, 488, 512, 1) + rectangle(896, 112, 168, 92)
    art += rectangle(0, 487, 512, 1) + rectangle(1152, 256, 320, 88)
    # The fourth nameplate starts four texels into its 4-bit VRAM page.
    # Preserve its CLUT, including the antialiasing and opaque black shadow.
    packed_name = rectangle(1026, 464, 72, 32)
    name = bytes(index for pair in packed_name for index in (pair & 15, pair >> 4))
    name_palette = rectangle(512, 482, 32, 1)

    def text_bitmap(size, lines, shade=255):
        image = Image.new("L", size, shade)
        draw = ImageDraw.Draw(image)
        for x, y, point_size, text in lines:
            draw.text((x, y), text, font=ImageFont.truetype(font, point_size), fill=0, anchor="lt")
        return image.tobytes()

    english = text_bitmap((218, 88), [(8, 4, 16, "S.O.Q-026   PILOT"),
                                      (8, 24, 24, "Tetsuo Shimoniida"),
                                      (8, 61, 14, "Defense Section No. 2")])
    title = text_bitmap((144, 32), [(2, 1, 16, "S.O.Q-026"), (75, 12, 21, "OUBU")])
    return art + name + english + title + name_palette


def from_disc(cue, core, bios, font, expected):
    """Read the selector through the standard libretro save-state API."""
    root = Path(__file__).resolve().parents[1]
    sys.path[:0] = [str(root / "qa/playstation"), str(root / "vendor/saturn-recomp/src")]
    from replay_rank import PlayStation, menu, BUTTONS
    events = menu(1)
    options = {"pcsx_rearmed_bios": "auto", "pcsx_rearmed_show_bios_bootlogo": "disabled",
               "pcsx_rearmed_drc": "disabled", "pcsx_rearmed_region": "NTSC"}
    with tempfile.TemporaryDirectory() as work:
        game = PlayStation(str(core.resolve()), str(bios.resolve()), str(cue.resolve()),
                           save_dir=work, ports=1, options=options)
        try:
            for field in range(1708):
                if field in events:
                    key = events[field]
                    game.pads[0] = set() if key == "NONE" else {BUTTONS[key]}
                game.run()
            game.lib.retro_serialize_size.restype = ctypes.c_size_t
            size = game.lib.retro_serialize_size()
            state = ctypes.create_string_buffer(size)
            if not game.lib.retro_serialize(state, size):
                raise ValueError("The core could not save the selector state.")
            data = state.raw
        finally:
            game.close()
    # PCSX-ReARMed stores uncompressed GPU RAM in its state. Locate the
    # displayed texture palette, verifying the complete result to distinguish
    # it from duplicate copies of that palette elsewhere in main memory.
    marker = bytes.fromhex("ff7f21044208630c8410a514c618e71c082129258c31ad35ce39ef3d10423146")
    pos = data.find(marker, 488 * 2048)
    while pos >= 0:
        start = pos - 488 * 2048
        vram = data[start:start + 1024 * 1024]
        if len(vram) == 1024 * 1024:
            card = pack(vram, font)
            if hashlib.sha1(card).hexdigest() == expected:
                return card
        pos = data.find(marker, pos + 1)
    raise ValueError("Could not verify the SLPS-01172 pilot card. Check the core, BIOS, disc and font.")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    sys.path[:0] = [str(root), str(root / "vendor/saturn-recomp/src")]
    from tools.oubu import SELECT_SHA1
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--vram", type=Path, help="raw 1024x512 GPU image at the fourth pilot")
    source.add_argument("--disc", type=Path, help="Japanese PlayStation SLPS-01172 CUE")
    parser.add_argument("--core", type=Path, help="PCSX-ReARMed libretro core")
    parser.add_argument("--bios", type=Path, help="directory containing the Japanese PlayStation BIOS")
    parser.add_argument("--font", required=True, help="Times New Roman Bold TrueType file")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.disc and not (args.core and args.bios):
        parser.error("--disc needs --core and --bios")
    if args.vram:
        card = pack(args.vram.read_bytes(), args.font)
    else:
        card = from_disc(args.disc, args.core, args.bios, args.font, SELECT_SHA1)
    args.output.write_bytes(card)
