# Generate fixed-size bitmap glyphs using DejaVu Sans Mono.
import unicodedata
from PIL import Image, ImageDraw, ImageFont
from pathlib import Path
font = ImageFont.truetype("DejaVuSansMono.ttf", 11)
ranges = [(32,127),(160,592),(0x370,0x530),(0x1ea0,0x1efa)]
# DejaVu Sans Mono sets the Vietnamese tone mark beside a circumflex, breve or
# horn, past the 8-pixel cell, so letters such as ấ, ề, ổ and ử lost their tone.
# Those letters are drawn as the base letter plus a compact tone mark kept in the cell.
TONES = {"́": ["..#", ".#."], "̀": ["#..", ".#."],
         "̉": ["##.", "..#", ".#."], "̃": [".#.#", "#.#."]}
def cell(ch):
    im = Image.new("1", (8, 16))
    ImageDraw.Draw(im).text((0, 13), ch, font=font, fill=1, anchor="ls")
    return [[int(im.getpixel((x, y))) for x in range(8)] for y in range(16)]
def fits(ch):
    l, t, r, b = font.getbbox(ch, anchor="ls")
    return l >= 0 and t + 13 >= 0 and r <= 8 and b + 13 <= 16
def glyph(ch):
    parts = unicodedata.normalize("NFD", ch)
    if fits(ch) or not 0x1ea0 <= ord(ch) < 0x1efa or len(parts) < 3 or parts[-1] not in TONES:
        return cell(ch)
    g = cell(unicodedata.normalize("NFC", parts[:-1]))
    mark = TONES[parts[-1]]
    w, h = len(mark[0]), len(mark)
    x0 = 8 - w
    top = min(y for y in range(16) if any(g[y]))
    def clash(y0):
        return any(mark[j][i] == "#" and 0 <= y0 + j < 16 and
                   (g[y0 + j][x0 + i] or (x0 + i > 0 and g[y0 + j][x0 + i - 1]))
                   for j in range(h) for i in range(w))
    y0 = max(0, top - h + 1)
    while y0 > 0 and clash(y0):
        y0 -= 1
    for j in range(h):
        for i in range(w):
            if mark[j][i] == "#" and 0 <= y0 + j < 16:
                g[y0 + j][x0 + i] = 1
    return g
rows = []
for lo, hi in ranges:
    for c in range(lo, hi):
        g = glyph(chr(c))
        rows.append("{" + ",".join(str(sum(g[y][x] << x for x in range(8))) for y in range(16)) + "}")
p = Path("build/glyphs.h")
p.parent.mkdir(exist_ok=True)
p.write_text("static const unsigned char glyphs[][16]={\n" + ",\n".join(rows) + "\n};\n")
