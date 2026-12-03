import importlib.util
import pathlib
import sqlite3
import tempfile
from unittest.mock import patch
spec=importlib.util.spec_from_file_location("sync",pathlib.Path("tools/musicbrainz_sync.py"))
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
a={"id":"00000000-0000-4000-8000-000000000001","name":"Example","score":100,"begin-area":{"name":"Example City"}}
assert m.match("Example",{"count":1,"artists":[a]})==a
assert m.match("Example",{"count":2,"artists":[a,a]}) is None
assert m.match("Example",{"count":26,"artists":[a]}) is None
assert list(m.facts(a))==[("begin_area","Example City")]
with tempfile.TemporaryDirectory() as d:
    src=pathlib.Path(d)/"library.db"; dst=pathlib.Path(d)/"facts.db"
    with sqlite3.connect(src) as db:
        db.execute("CREATE TABLE songtable(songer TEXT)")
        db.execute("INSERT INTO songtable VALUES ('Example')")
    before=src.read_bytes()
    with patch.object(m,"fetch",return_value={"count":1,"artists":[a]}) as fetch:
        m.sync(src,dst,25);m.sync(src,dst,25)
        assert fetch.call_count==1
    assert src.read_bytes()==before
    with sqlite3.connect(dst) as db:
        assert db.execute("SELECT value,license FROM facts").fetchone()==("Example City","CC0")
print("MusicBrainz sync tests passed")
