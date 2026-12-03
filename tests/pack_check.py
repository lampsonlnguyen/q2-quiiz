import pathlib
import tempfile
import json
import sqlite3
import importlib.util
spec=importlib.util.spec_from_file_location("pack","tools/build_entertainment.py")
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d);src=p/"questions.json";out=p/"entertainment.db"
    q={"category":"movie","prompt":"Synthetic fixture?","answer":"A","wrong":["B","C","D"],"source":"https://www.wikidata.org/wiki/Q1","license":"CC0"}
    src.write_text(json.dumps([q]))
    m.build(src,out)
    before=out.read_bytes()
    with sqlite3.connect(out) as db:
        assert db.execute("PRAGMA user_version").fetchone()==(1,)
        assert db.execute("SELECT answer FROM questions").fetchone()==("A",)
    src.write_text(json.dumps([q,q]))
    try:
        m.build(src,out)
    except ValueError:
        pass
    else:
        raise AssertionError("duplicate accepted")
    assert out.read_bytes()==before
