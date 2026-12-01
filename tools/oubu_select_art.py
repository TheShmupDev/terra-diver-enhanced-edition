"""Pack the S.O.Q-026 pilot card from an SLPS-01172 selector VRAM capture.

The input is 1024 x 512 little-endian 16-bit GPU words, captured with the
fourth pilot highlighted. Texture pages hold the artwork without the HUD.
"""
from pathlib import Path
import struct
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
    # The nameplate uses white and amber lettering with a one-dot black shadow.
    colours = struct.unpack('<' + 'H' * (144 * 32), rectangle(172 * 2, 72, 144 * 2, 32))
    mask = bytearray(144 * 32)
    for y in range(32):
        for x in range(144):
            c = colours[y * 144 + x] & 0x7fff
            if (x < 82 and (y < 2 or (y > 16 and x < 31))) or c not in (0x7fff, 0x7fff - 0x421, 0x25f):
                continue
            mask[y * 144 + x] = 3 if c == 0x25f else 2
    for y in range(31, 0, -1):
        for x in range(143, 0, -1):
            if not mask[y*144+x] and max(mask[y*144+x-1], mask[(y-1)*144+x], mask[(y-1)*144+x-1]) >= 2:
                mask[y*144+x] = 1
    def text_bitmap(size, lines, shade=255):
        image = Image.new("L", size, shade)
        draw = ImageDraw.Draw(image)
        for x, y, point_size, text in lines:
            draw.text((x, y), text, font=ImageFont.truetype(font, point_size), fill=0, anchor="lt")
        return image.tobytes()

    english = text_bitmap((218, 88), [(8, 4, 16, "S.O.Q-026   PILOT"),
                                      (8, 23, 28, "Tetsuo Shimoniida"),
                                      (8, 61, 14, "Defense Section No. 2")])
    title = text_bitmap((144, 32), [(2, 1, 16, "S.O.Q-026"), (75, 12, 21, "OUBU")])
    return art + mask + english + title


if __name__ == '__main__':
    Path(sys.argv[2]).write_bytes(pack(Path(sys.argv[1]).read_bytes(), sys.argv[3]))
