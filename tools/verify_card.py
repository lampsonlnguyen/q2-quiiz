"""Verify the native Q2 install archive before uploading."""
import struct
import sys
import zipfile
with zipfile.ZipFile(sys.argv[1]) as z:
    expected = {"q2-quiiz", "q2app", "LICENSE.txt", "icon.png", "icon-40.png", "pane.png"}
    assert sorted(z.namelist()) == sorted(".quiiz/" + n for n in expected)
    elf = z.read(".quiiz/q2-quiiz")
    assert elf[:6] == b"\x7fELF\x01\x01"
    assert struct.unpack_from("<H", elf, 18)[0] == 8
    assert z.getinfo(".quiiz/q2-quiiz").external_attr >> 16 & 0o111
    config = z.read(".quiiz/q2app").decode().splitlines()
    assert {"name=QUIIZ","row=games","game=1","wifi=0","audio=2"} <= set(config)
    for name, size in (("icon.png",52),("icon-40.png",40),("pane.png",96)):
        data = z.read(".quiiz/" + name)
        assert data[:8] == b"\x89PNG\r\n\x1a\n"
        assert struct.unpack(">IIBB",data[16:26]) == (size,size,8,6)
    assert z.read(".quiiz/LICENSE.txt")
print("Native card archive verified")
