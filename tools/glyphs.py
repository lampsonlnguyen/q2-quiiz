# Generate fixed-size bitmap glyphs using DejaVu Sans Mono.
from PIL import Image, ImageDraw, ImageFont
from pathlib import Path
font = ImageFont.truetype("DejaVuSansMono.ttf", 11)
ranges = [(32,127),(160,592),(0x370,0x530),(0x1ea0,0x1efa)]
rows = []
for lo, hi in ranges:
    for c in range(lo, hi):
        im = Image.new("1", (8, 16))
        ImageDraw.Draw(im).text((0, 13), chr(c), font=font, fill=1, anchor="ls")
        rows.append("{" + ",".join(str(sum(int(im.getpixel((x,y))) << x for x in range(8))) for y in range(16)) + "}")
p = Path("build/glyphs.h")
p.parent.mkdir(exist_ok=True)
p.write_text("static const unsigned char glyphs[][16]={\n" + ",\n".join(rows) + "\n};\n")
