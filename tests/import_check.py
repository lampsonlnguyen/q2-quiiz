import sys
import pathlib
sys.path.insert(0,str(pathlib.Path("tools")))
from import_entertainment import questions,sparql
def row(i,label,year):
    return {"work":{"value":"http://www.wikidata.org/entity/Q"+str(i)},"workLabel":{"value":label},"year":{"value":str(year)}}
rows=[row(i,"Film "+str(i),1990+i) for i in range(1,8)]
rows += [row(8,"Ambiguous",2000),row(8,"Ambiguous",2001),row(9,"Film 1",2002)]
data=questions("movie",{"results":{"bindings":rows}})
assert len(data)==6
assert all(len(set([q["answer"]]+q["wrong"]))==4 for q in data)
assert all("Ambiguous" not in q["prompt"] and "Film 1 " not in q["prompt"] for q in data)
assert data==questions("movie",{"results":{"bindings":list(reversed(rows))}})
assert "Q11424" in sparql("movie",200)
assert "Q5398426" in sparql("tv",200)
