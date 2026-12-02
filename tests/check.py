import pathlib, sqlite3, subprocess, tempfile
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)/"library.db"
    with sqlite3.connect(p) as db:
        db.execute("create table songtable(name text, songer text)")
        db.executemany("insert into songtable values (?,?)", [(f"Track {i}", f"Artist {i}") for i in range(4)])
    before=p.read_bytes()
    r=subprocess.run(["./quiz",str(p)],input="1\n"*10,text=True,capture_output=True,check=True)
    assert "Score:" in r.stdout and "/10" in r.stdout
    assert p.read_bytes()==before
    with sqlite3.connect(p) as db:
        db.execute("delete from songtable where songer='Artist 3'")
    r=subprocess.run(["./quiz",str(p)],input="",text=True,capture_output=True)
    assert r.returncode==1
print("Host smoke tests passed")
