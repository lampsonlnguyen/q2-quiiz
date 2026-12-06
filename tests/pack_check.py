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

    for invalid in (
        json.dumps([{**q,"wrong":"BCD"}]),
        json.dumps([{**q,"wrong":["B","C"]}]),
        json.dumps([{**q,"extra":True}]),
        json.dumps([{**q,"prompt":"bad\x7ftext"}]),
        json.dumps([q]).replace('"category": "movie"', '"category": "tv", "category": "movie"'),
    ):
        src.write_text(invalid,encoding="utf-8")
        try:
            m.build(src,out)
        except ValueError:
            pass
        else:
            raise AssertionError("invalid community question accepted")
        assert out.read_bytes()==before

    for category in ("general","geography","history","science","sports"):
        src.write_text(json.dumps([{**q,"category":category}]))
        m.build(src,out)
        with sqlite3.connect(out) as db:
            assert db.execute("SELECT category FROM questions").fetchone()==(category,)
