import importlib.util
spec=importlib.util.spec_from_file_location("wd","tools/wikidata_sync.py")
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
def row(q,kind,year):
    return {"item":{"value":"http://www.wikidata.org/entity/"+q},"kind":{"value":kind},"year":{"value":year}}
def payload(*rows):
    return {"results":{"bindings":list(rows)}}
a=row("Q1","birth_year","1980")
assert m.extract(payload(a))==[("birth_year","1980","http://www.wikidata.org/entity/Q1")]
assert not m.extract(payload(a,row("Q2","birth_year","1980")))
assert not m.extract(payload(a,row("Q1","birth_year","1981")))
assert not m.extract(payload(row("Q1","birth_year","0")))
assert not m.extract(payload())
