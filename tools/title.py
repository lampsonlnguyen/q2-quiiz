#!/usr/bin/env python3
"""Convert approved artwork to a landscape RGB565 asset at build time."""
from pathlib import Path
from PIL import Image, ImageOps
import struct

def build():
    root = Path(__file__).resolve().parents[1]
    image = Image.open(root / "assets/emblem.png").convert("RGBA")
    image = ImageOps.contain(image, (375, 264), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (375, 264), (12, 8, 37, 255))
    canvas.alpha_composite(image, ((375-image.width)//2, (264-image.height)//2))
    data = bytearray()
    for r, g, b in canvas.convert("RGB").getdata():
        data.extend(struct.pack("<H", ((r>>3)<<11)|((g>>2)<<5)|(b>>3)))
    out = root / "build/title.h"
    out.parent.mkdir(exist_ok=True)
    values = struct.unpack("<%dH" % (len(data)//2), data)
    lines = [",".join("0x%04x" % v for v in values[i:i+20]) for i in range(0,len(values),20)]
    out.write_text("static const uint16_t title_pixels[375*264] = {\n" + ",\n".join(lines) + "\n};\n")

if __name__ == "__main__":
    build()
