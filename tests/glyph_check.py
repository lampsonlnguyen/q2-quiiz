"""Every Vietnamese letter must keep a visible tone mark in the 8x16 bitmap font."""
import re, subprocess, unicodedata
subprocess.run(["python3", "tools/glyphs.py"], check=True)
rows = re.findall(r"\{([0-9,]+)\}", open("build/glyphs.h").read())
ranges = [(32,127),(160,592),(0x370,0x530),(0x1ea0,0x1efa)]
index = {c: i for i, c in enumerate(c for lo, hi in ranges for c in range(lo, hi))}
lost = []
for c in range(0x1ea0, 0x1efa):
    parts = unicodedata.normalize("NFD", chr(c))
    if parts[-1] not in "̣̀́̃̉":
        continue
    base = unicodedata.normalize("NFC", parts[:-1])
    if ord(base) in index and rows[index[c]] == rows[index[ord(base)]]:
        lost.append(chr(c))
assert not lost, "tone mark lost: " + "".join(lost)
print("glyph tone marks ok")
