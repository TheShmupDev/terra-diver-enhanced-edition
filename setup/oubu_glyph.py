"""Generate the launcher-only U+014C fallback from bundled Inter Regular.

Use FontTools 4.61.1 with input Inter-Regular.ttf and output oubu_glyph.h.
The resulting font remains under SIL OFL 1.1 (packaged licenses/inter.txt).
"""
from io import BytesIO
from pathlib import Path
import sys
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont

source = TTFont(sys.argv[1])
glyphs = source.getGlyphSet()
outline = DecomposingRecordingPen(glyphs)
glyphs["O"].draw(outline)
pen = TTGlyphPen(None)
outline.replay(pen)
pen.moveTo((486, 1601))
pen.lineTo((486, 1709))
pen.lineTo((1080, 1709))
pen.lineTo((1080, 1601))
pen.closePath()

fb = FontBuilder(source["head"].unitsPerEm, isTTF=True)
fb.setupGlyphOrder([".notdef", "Omacron"])
fb.setupCharacterMap({0x014C: "Omacron"})
fb.setupGlyf({".notdef": TTGlyphPen(None).glyph(), "Omacron": pen.glyph()})
fb.setupHorizontalMetrics({".notdef": source["hmtx"][".notdef"], "Omacron": source["hmtx"]["O"]})
h = source["hhea"]
fb.setupHorizontalHeader(ascent=h.ascent, descent=h.descent, lineGap=h.lineGap)
fb.setupNameTable({
    "familyName": "Terra Launcher Accent",
    "styleName": "Regular",
    "uniqueFontIdentifier": "Terra Launcher Accent 1.0",
    "fullName": "Terra Launcher Accent",
    "psName": "TerraLauncherAccent",
    "copyright": "Copyright (c) 2016 The Inter Project Authors",
    "licenseDescription": "SIL Open Font License, Version 1.1",
    "licenseInfoURL": "https://openfontlicense.org/",
})
o = source["OS/2"]
fb.setupOS2(sTypoAscender=o.sTypoAscender, sTypoDescender=o.sTypoDescender, sTypoLineGap=o.sTypoLineGap,
            usWinAscent=o.usWinAscent, usWinDescent=o.usWinDescent)
fb.setupPost()
fb.font["head"].created = fb.font["head"].modified = source["head"].created
fb.font.recalcTimestamp = False
output = BytesIO()
fb.save(output)
b = output.getvalue()
Path(sys.argv[2]).write_text('''#pragma once
// Terra Launcher Accent: a one-glyph derivative of the bundled Inter Regular subset.
// The Inter project's SIL Open Font License 1.1 applies; see packaged licenses/inter.txt.
// Regeneration source: setup/oubu_glyph.py.
inline constexpr unsigned char terra_launcher_accent[] = {
'''+''.join('    '+', '.join(f'0x{v:02x}' for v in b[i:i+12])+',\n' for i in range(0,len(b),12))+'};\n')
