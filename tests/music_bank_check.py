import json,pathlib,re
root=pathlib.Path(__file__).resolve().parent.parent
ids=set();prompts=set()
for name in ("bank","extra"):
    rows=json.loads((root/f"data/music_{name}.json").read_text())
    inc=(root/f"src/library/music_{name}.inc").read_text()
    assert len(re.findall(r"UINT64_C\(",inc))==len(rows)
    for q in rows:
        ident=int(q["id"]);assert ident not in ids and f"0x{ident:016x}" in inc
        ids.add(ident)
        p=q["prompt"].casefold();assert p not in prompts;prompts.add(p)
        choices=[q["answer"]]+q["wrong"];assert len({x.casefold() for x in choices})==4
        assert all(0<len(x.encode())<512 for x in [q["prompt"]]+choices)
        assert q["source"].startswith("https://")
assert len(ids)>=200
print(f"Built-in music bank: {len(ids)} source-traceable unique questions")
