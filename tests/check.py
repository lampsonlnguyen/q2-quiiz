import pathlib, sqlite3, subprocess, tempfile
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)/"library.db"
    with sqlite3.connect(p) as db:
        db.execute("create table songtable(name text, songer text, album text)")
        db.executemany("insert into songtable values (?,?,?)", [(f"Track {i}", f"Artist {i%4}", f"Album {i%4}") for i in range(12)])
        db.executemany("insert into songtable values (?,?,?)", [("Ambiguous","Artist 0","Album 0"),("Ambiguous","Artist 1","Album 1")])
    before=p.read_bytes()
    for mode in ("artist","album"):
        r=subprocess.run(["./quiz",str(p),mode],input="1\n"*10,text=True,capture_output=True,check=True)
        assert "/10" in r.stdout and "Ambiguous" not in r.stdout
        prompts=[x for x in r.stdout.splitlines() if "in your library?" in x]
        assert len(prompts)==len(set(prompts))==10
        assert p.read_bytes()==before
    with sqlite3.connect(p) as db:
        db.execute("delete from songtable where songer='Artist 3'")
    r=subprocess.run(["./quiz",str(p)],input="",text=True,capture_output=True)
    assert r.returncode==1
print("Host smoke tests passed")
