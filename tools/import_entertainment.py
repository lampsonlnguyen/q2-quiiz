#!/usr/bin/env python3
"""Fetch bounded Wikidata structured facts for offline entertainment packs."""
import argparse
import collections
import datetime
import json
import pathlib
import random
import re
import time
import urllib.parse
import urllib.request
from build_entertainment import build

UA = "QUIIZ/0.1 (https://github.com/lampsonlnguyen/q2-quiiz)"
PREFIX = "http://www.wikidata.org/entity/"
TYPES = {"movie": "Q11424", "tv": "Q5398426"}

def sparql(category, limit):
    # Select works first; aggregate all years before testing ambiguity.
    kind = TYPES[category]
    return f"""SELECT ?work ?workLabel ?year WHERE {{
      {{ SELECT ?work (MIN(?y) AS ?year) WHERE {{
          {{ SELECT ?work WHERE {{
             ?work wdt:P31 wd:{kind}; wikibase:sitelinks ?links .
             FILTER(?links >= 20)
          }} ORDER BY DESC(?links) ?work LIMIT {limit} }}
          ?work p:P577 ?statement .
          ?statement a wikibase:BestRank; psv:P577 ?date .
          ?date wikibase:timePrecision ?precision; wikibase:timeValue ?time .
          FILTER(?precision >= 9)
          BIND(YEAR(?time) AS ?y)
        }} GROUP BY ?work HAVING(COUNT(DISTINCT ?y)=1) }}
      SERVICE wikibase:label {{ bd:serviceParam wikibase:language "en". }}
    }} ORDER BY ?work"""

def fetch(category, limit, role=None):
    query = person_sparql(category, limit, role) if role else sparql(category, limit)
    url = "https://query.wikidata.org/sparql?" + urllib.parse.urlencode({"query": query, "format": "json"})
    req = urllib.request.Request(url, headers={"User-Agent": UA, "Accept": "application/sparql-results+json"})
    time.sleep(1.1)
    with urllib.request.urlopen(req, timeout=90) as response:
        raw = response.read(4*1024*1024+1)
    if len(raw)>4*1024*1024:
        raise ValueError("response exceeds limit")
    return json.loads(raw)

def questions(category, payload, seed=2026):
    by_id = collections.defaultdict(set)
    rows = payload["results"]["bindings"]
    if len(rows)>10000:
        raise ValueError("too many results")
    for row in rows:
        work = row["work"]["value"]
        label = row["workLabel"]["value"].strip()
        year = row["year"]["value"]
        if not work.startswith(PREFIX):
            continue
        ident = work[len(PREFIX):]
        if not re.fullmatch(r"Q[1-9][0-9]*",ident) or label==ident or not label or len(label.encode())>65:
            continue
        if any(ord(c)<32 for c in label):
            continue
        if not re.fullmatch(r"[0-9]{4}",year) or not 1888<=int(year)<=datetime.date.today().year:
            continue
        by_id[ident].add((label,year))
    unique = [(i,*next(iter(v))) for i,v in sorted(by_id.items()) if len(v)==1]
    names = collections.Counter(label.casefold() for _,label,_ in unique)
    pool = sorted({year for _,_,year in unique})
    if len(pool)<4:
        return []
    rng = random.Random(seed)
    out=[]
    for ident,label,year in unique:
        if names[label.casefold()]!=1:
            continue
        # Prefer nearby years; no fabricated answer values.
        alternatives=sorted((x for x in pool if x!=year),key=lambda x:(abs(int(x)-int(year)),x))
        wrong=rng.sample(alternatives[:min(10,len(alternatives))],3)
        prompt=f"What year was the {'film' if category=='movie' else 'TV show'} {label} released?"
        out.append(dict(category=category,prompt=prompt,answer=year,wrong=wrong,
                        source="https://www.wikidata.org/wiki/"+ident,license="CC0"))
    return out

def person_sparql(category, limit, role):
    kind = TYPES[category]
    prop = {"director":"P57","cast":"P161","composer":"P86","creator":"P170"}[role]
    # Limit works, not people: never truncate a cast list to manufacture distractors.
    return f"""SELECT DISTINCT ?work ?workLabel ?person ?personLabel WHERE {{
      {{ SELECT ?work WHERE {{
         ?work wdt:P31 wd:{kind}; wikibase:sitelinks ?links .
         FILTER(?links >= 20)
      }} ORDER BY DESC(?links) ?work LIMIT {limit} }}
      ?work wdt:{prop} ?person .
      SERVICE wikibase:label {{ bd:serviceParam wikibase:language "en". }}
    }} ORDER BY ?work ?person"""

def person_questions(category, role, payload, seed=2026):
    if role not in ("director","cast","composer","creator"):
        raise ValueError("unsupported role")
    rows = payload["results"]["bindings"]
    if len(rows)>40000:
        raise ValueError("too many person results")
    titles=collections.defaultdict(set)
    people=collections.defaultdict(set)
    credits=collections.defaultdict(set)
    def qid(url):
        if url.startswith(PREFIX) and re.fullmatch(r"Q[1-9][0-9]*",url[len(PREFIX):]):
            return url[len(PREFIX):]
        raise ValueError("invalid entity URI")
    def label_ok(label,ident,limit):
        # Current device font is ASCII. Reject clipped or unreadable names.
        return bool(label and label!=ident and len(label)<=limit and label.isascii()
                    and all(32<=ord(c)<127 for c in label))
    for row in rows:
        work=qid(row["work"]["value"])
        person=qid(row["person"]["value"])
        title=row["workLabel"]["value"].strip()
        name=row["personLabel"]["value"].strip()
        titles[work].add(title)
        people[person].add(name)
        credits[work].add(person)
    # Count title collisions even when one work has unusable people.
    title_counts=collections.Counter(t.casefold() for ts in titles.values() for t in ts)
    labels={p:next(iter(ns)) for p,ns in people.items() if len(ns)==1}
    name_ids=collections.defaultdict(set)
    for p,ns in people.items():
        for name in ns:
            name_ids[name.casefold()].add(p)
    usable={p:n for p,n in labels.items() if label_ok(n,p,27) and len(name_ids[n.casefold()])==1}
    rng=random.Random(seed)
    out=[]
    for work,ts in sorted(titles.items()):
        if len(ts)!=1:
            continue
        title=next(iter(ts))
        if not label_ok(title,work,55) or title_counts[title.casefold()]!=1:
            continue
        credited=credits[work]
        if role!="cast" and len(credited)!=1:
            continue
        correct=sorted(credited & usable.keys())
        # Exclude every known credit, including people whose labels were rejected.
        blocked={name.casefold() for p in credited for name in people[p]}
        wrong=sorted(n for p,n in usable.items() if p not in credited and n.casefold() not in blocked)
        if not correct or len(wrong)<3:
            continue
        answer=usable[rng.choice(correct)]
        prompt={"director":f"Who directed {title}?","cast":f"Who is in the cast of {title}?","composer":f"Who composed music for {title}?","creator":f"Who created the TV show {title}?"}[role]
        out.append(dict(category=category,prompt=prompt,answer=answer,wrong=rng.sample(wrong,3),
                        source="https://www.wikidata.org/wiki/"+work,license="CC0"))
    return out

# Each template uses a single best-rank entity-valued property, and rejects
# subjects with multiple values. Limit subjects before collecting all values.
FACTS = {
    "geography": ("Q6256", "P36", "What is the capital of {subject}?"),
    "history": ("Q5", "P19", "Where was {subject} born?"),
    "science": ("Q11344", "P61", "Who discovered or invented {subject}?"),
    "sports": ("Q476028", "P17", "Which country is {subject} based in?"),
    "general": ("Q571", "P50", "Who wrote {subject}?"),
}
def fact_sparql(category, limit):
    kind, prop, _ = FACTS[category]
    if not 1 <= limit <= 1000:
        raise ValueError("invalid limit")
    # Limit only eligible subjects, not their answer rows.
    return f"""SELECT DISTINCT ?subject ?subjectLabel ?value ?valueLabel WHERE {{
      {{ SELECT ?subject WHERE {{
          ?subject wdt:P31 wd:{kind}; wikibase:sitelinks ?links .
          FILTER(?links >= 20)
          FILTER EXISTS {{ ?subject wdt:{prop} ?v }}
      }} ORDER BY DESC(?links) ?subject LIMIT {limit} }}
      ?subject wdt:{prop} ?value .
      SERVICE wikibase:label {{ bd:serviceParam wikibase:language "en". }}
    }} ORDER BY ?subject ?value"""

def fact_questions(category, payload, seed=2026):
    _, _, template = FACTS[category]
    rows = payload["results"]["bindings"]
    if len(rows)>10000:
        raise ValueError("too many fact results")
    def qid(uri):
        return uri[len(PREFIX):] if uri.startswith(PREFIX) and re.fullmatch(r"Q[1-9][0-9]*",uri[len(PREFIX):]) else None
    def usable(label, ident, limit):
        return bool(label and label!=ident and len(label.encode("utf-8"))<=limit
                    and all(32<=ord(c)!=127 for c in label))
    subjects=collections.defaultdict(set)
    values=collections.defaultdict(set)
    facts=collections.defaultdict(set)
    for row in rows:
        subject=qid(row["subject"]["value"])
        value=qid(row["value"]["value"])
        if not subject or not value:
            raise ValueError("non-entity fact")
        subjects[subject].add(row["subjectLabel"]["value"].strip())
        values[value].add(row["valueLabel"]["value"].strip())
        facts[subject].add(value)
    subject_names=collections.Counter(x.casefold() for names in subjects.values() for x in names)
    value_names=collections.Counter(x.casefold() for names in values.values() for x in names)
    pool={v:next(iter(names)) for v,names in values.items() if len(names)==1
          and usable(next(iter(names)),v,100) and value_names[next(iter(names)).casefold()]==1}
    rng=random.Random(seed)
    out=[]
    for subject,names in sorted(subjects.items()):
        if len(names)!=1 or len(facts[subject])!=1:
            continue
        label=next(iter(names))
        value=next(iter(facts[subject]))
        if not usable(label,subject,140) or subject_names[label.casefold()]!=1 or value not in pool:
            continue
        wrong=sorted(n for v,n in pool.items() if v!=value)
        if len(wrong)<3:
            continue
        out.append(dict(category=category,prompt=template.format(subject=label),
                        answer=pool[value],wrong=rng.sample(wrong,3),
                        source="https://www.wikidata.org/wiki/"+subject,license="CC0"))
    return out

def fetch_facts(category, limit):
    url="https://query.wikidata.org/sparql?"+urllib.parse.urlencode({"query":fact_sparql(category,limit),"format":"json"})
    req=urllib.request.Request(url,headers={"User-Agent":UA,"Accept":"application/sparql-results+json"})
    time.sleep(1.1)
    with urllib.request.urlopen(req,timeout=90) as response:
        raw=response.read(4*1024*1024+1)
    if len(raw)>4*1024*1024:
        raise ValueError("response exceeds limit")
    return json.loads(raw)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=pathlib.Path,help="reviewable question JSON")
    p.add_argument("--limit",type=int,default=200)
    p.add_argument("--pack",type=pathlib.Path,help="also build SQLite pack")
    p.add_argument("--expanded",action="store_true",help="include five additional trivia categories")
    a=p.parse_args()
    if not 10<=a.limit<=1000:
        p.error("limit must be 10–1000 per category")
    data=[]
    for category in TYPES:
        data.extend(questions(category,fetch(category,a.limit)))
        if category=='movie':
            data.extend(person_questions(category,'director',fetch(category,a.limit,'director')))
        data.extend(person_questions(category,'cast',fetch(category,a.limit,'cast')))
        role = 'composer' if category == 'movie' else 'creator'
        data.extend(person_questions(category,role,fetch(category,a.limit,role)))
    if a.expanded:
        for category in FACTS:
            data.extend(fact_questions(category,fetch_facts(category,a.limit)))
    if not data:
        raise ValueError("no unambiguous questions returned")
    a.output.parent.mkdir(parents=True,exist_ok=True)
    tmp=a.output.with_suffix(a.output.suffix+".tmp")
    tmp.write_text(json.dumps(data,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    tmp.replace(a.output)
    if a.pack:
        build(a.output,a.pack)
    print(f"Generated {len(data)} questions")
if __name__=="__main__":
    main()
