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

def fetch(category, limit):
    query = sparql(category, limit)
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

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=pathlib.Path,help="reviewable question JSON")
    p.add_argument("--limit",type=int,default=200)
    p.add_argument("--pack",type=pathlib.Path,help="also build SQLite pack")
    a=p.parse_args()
    if not 10<=a.limit<=1000:
        p.error("limit must be 10–1000 per category")
    data=[]
    for category in TYPES:
        data.extend(questions(category,fetch(category,a.limit)))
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
