import hashlib, pathlib, subprocess, tempfile
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)/"input"
    for data in (b"",b"abc",b"a"*55,b"a"*56,b"a"*64,b"a"*1000000,bytes(range(256))*37):
        p.write_bytes(data)
        subprocess.run(["build/digest-test",str(p),hashlib.sha256(data).hexdigest()],check=True)
