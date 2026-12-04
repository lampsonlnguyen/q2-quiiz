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

from import_entertainment import person_questions,person_sparql
def credit(w,t,p,n):
    return {"work":{"value":"http://www.wikidata.org/entity/Q"+str(w)},
            "workLabel":{"value":t},"person":{"value":"http://www.wikidata.org/entity/Q"+str(p)},
            "personLabel":{"value":n}}
credits=[credit(i,"Title "+str(i),100+i,"Actor "+str(i)) for i in range(1,7)]
credits.append(credit(1,"Title 1",102,"Actor 2"))
payload={"results":{"bindings":credits}}
cast=person_questions("movie","cast",payload)
assert len(cast)==6
q=next(q for q in cast if q["prompt"].endswith("Title 1?"))
assert q["answer"] in ("Actor 1","Actor 2")
assert not set(q["wrong"]) & {"Actor 1","Actor 2"}
directors=person_questions("movie","director",payload)
assert len(directors)==5
assert cast==person_questions("movie","cast",{"results":{"bindings":list(reversed(credits))}})
assert "wdt:P57" in person_sparql("movie",200,"director")
assert "wdt:P161" in person_sparql("tv",200,"cast")

# Expanded credit types must reject multi-credit works and preserve deterministic choices.
for category, role, prop in [("movie","composer","P86"),("tv","creator","P170")]:
    expanded=person_questions(category,role,payload)
    assert len(expanded)==5
    assert all(len({q["answer"],*q["wrong"]})==4 for q in expanded)
    assert all("Title 1?" not in q["prompt"] for q in expanded)
    assert expanded==person_questions(category,role,{"results":{"bindings":list(reversed(credits))}})
    assert "wdt:"+prop in person_sparql(category,200,role)
