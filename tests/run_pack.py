import pathlib, subprocess, tempfile, sqlite3
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)
    good=p/"good.db"; bad=p/"bad.db"; dest=p/"installed.db"
    with sqlite3.connect(good) as db:
        db.executescript("PRAGMA user_version=1; CREATE TABLE questions(id INTEGER PRIMARY KEY,category TEXT,prompt TEXT,answer TEXT,wrong1 TEXT,wrong2 TEXT,wrong3 TEXT,source TEXT,license TEXT);")
        db.executemany("INSERT INTO questions VALUES (?,?,?,?,?,?,?,?,?)",[(i,c,"Question?","A","B","C","D","https://www.wikidata.org/wiki/Q1","CC0") for i,c in [(1,"movie"),(2,"tv")]])
    bad.write_bytes(b"not sqlite")
    subprocess.run(["build/pack-test",str(good),str(bad),str(dest),str(p)],check=True)
