# Generate a bounded Latin and Vietnamese bitmap font from the system's DejaVu Sans Mono.
from PIL import Image, ImageDraw, ImageFont
from pathlib import Path
font=ImageFont.truetype("DejaVuSansMono.ttf", 9)
rows=[]
for c in list(range(32,127))+list(range(160,592))+list(range(0x1ea0,0x1efa)):
    im=Image.new("1",(8,8)); ImageDraw.Draw(im).text((0,-2),chr(c),font=font,fill=1)
    rows.append("{"+",".join(str(sum(int(im.getpixel((x,y)))<<x for x in range(8))) for y in range(8))+"}")
p=Path("build/glyphs.h");p.parent.mkdir(exist_ok=True)
p.write_text("static const unsigned char glyphs[617][8]={\n"+",\n".join(rows)+"\n};\n")
