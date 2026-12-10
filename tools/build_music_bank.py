#!/usr/bin/env python3
"""Fetch CC0 Wikidata claims for curated, familiar music subjects.
Generate source-auditable JSON and a tiny immutable C bank.
No third-party quiz text, lyrics, artwork or audio is copied.
"""
import collections, hashlib, json, pathlib, random, re, sys, unicodedata
from official_trivia import api, snaks

ROOT = pathlib.Path(__file__).resolve().parent.parent
PROPS = {
    "composer": ("P86", "Who composed the music for {name}?"),
    "performer": ("P175", "Which act is credited with performing {name}?"),
    "album": ("P175", "Which act released the album {name}?"),
    "country": ("P495", "Which country did {name} originate in?"),
    "instrument": ("P1303", "Which instrument is {name} known to play?"),
    "member": ("P463", "Which group has {name} been a member of?"),
    "citizen": ("P27", "Which of these countries has {name} been a citizen of?"),
}
def norm(s):
    s = unicodedata.normalize("NFKD", s.casefold())
    s = "".join(c for c in s if not unicodedata.combining(c))
    return re.sub(r"[^a-z0-9]", "", s)
ALIASES = {
    "unitedstatesofamerica": "unitedstates",
    "republicofkorea": "southkorea",
    "peoplesrepublicofchina": "china",
    "republicofchina": "taiwan",
    "theeagles": "eagles",
    "celinedion": "celinedion",
    "thejimi hendrixexperience": "jimihendrixexperience",
    "prince": "prince",
    "nsync": "nsync",
    "drums": "drumkit",
}
def canonical(s):
    n = norm(s)
    return ALIASES.get(n,n)
def batches(items, n=5):
    for i in range(0,len(items),n):
        yield items[i:i+n]
def fetch_entities(titles):
    out={}
    def fetch(chunk):
        try:
            out.update(api(sites="enwiki",titles="|".join(chunk),props="claims|sitelinks",
                           sitefilter="enwiki",redirects="yes"))
        except OverflowError:
            if len(chunk)==1:
                print("Skipped oversized:",chunk[0],flush=True)
                return
            m=len(chunk)//2
            fetch(chunk[:m]);fetch(chunk[m:])
    for chunk in batches(titles):
        fetch(chunk)
    return out
def render(data):
    lines=["/* Generated from verified Wikidata CC0 claims. Do not edit manually. */"]
    for q in data:
        def c(s): return json.dumps(s,ensure_ascii=False)
        lines.append("    {UINT64_C(0x%016x), %s, {%s}}," %
            (q["id"],c(q["prompt"]),", ".join(c(x) for x in [q["answer"]]+q["wrong"])))
    return "\n".join(lines)+"\n"
def main():
    rows=[]
    for line in (ROOT/"data/music_seeds.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"): continue
        era,kind,title,expected,*display=line.split("|")
        rows.append((era,kind,title,expected,display[0] if display else title))
    entities=fetch_entities(sorted({r[2] for r in rows}))
    subjects={}
    for qid,e in entities.items():
        title=e.get("sitelinks",{}).get("enwiki",{}).get("title")
        if title and re.fullmatch(r"Q[1-9][0-9]*",qid): subjects[title]=(qid,e)
    pending=[]; ids=set()
    for era,kind,title,expected,display in rows:
        if title not in subjects: continue
        qid,e=subjects[title];prop,template=PROPS[kind]
        values={v["id"] for v in snaks(e,prop) if isinstance(v,dict) and "id" in v}
        if not values: continue
        pending.append((era,kind,qid,expected,display,values,template))
        ids.update(values)
    labels={}
    for chunk in batches(sorted(ids),40):
        for qid,e in api(ids="|".join(chunk),props="labels|aliases",languages="en").items():
            label=e.get("labels",{}).get("en",{}).get("value","")
            aliases=[a["value"] for a in e.get("aliases",{}).get("en",[])]
            labels[qid]=(label,{canonical(x) for x in [label]+aliases if x})
    verified=[]
    for era,kind,qid,expected,display,values,template in pending:
        if not all(v in labels and labels[v][0] for v in values): continue
        correct=[v for v in values if canonical(expected) in labels[v][1]]
        if len(correct)!=1: continue
        # Use reviewed display labels; all known correct claim values and aliases
        # are excluded when selecting incorrect alternatives.
        blocked=set().union(*(labels[v][1] for v in values))
        prompt=template.format(name=display)
        if len(prompt.encode())>110 or len(expected.encode())>48 or canonical(expected) in canonical(display): continue
        verified.append((era,kind,qid,expected,prompt,blocked))
    pool=collections.defaultdict(set)
    for era,kind,qid,answer,prompt,blocked in verified:
        pool[kind].add(answer)
    # Albums and songs use compatible distractor pools.
    acts=pool["performer"]|pool["album"];pool["performer"]=pool["album"]=acts
    out=[];seen=set()
    for era,kind,qid,answer,prompt,blocked in sorted(verified,key=lambda r:(r[0],r[1],r[2])):
        if prompt.casefold() in seen: continue
        wrong=sorted(x for x in pool[kind] if canonical(x) not in blocked and canonical(x)!=canonical(answer))
        # No duplicate alternatives after normalizing accents and punctuation.
        unique={canonical(x):x for x in wrong}
        if len(unique)<3: continue
        ident=int.from_bytes(hashlib.sha256(("builtin-music-v1\0"+prompt).encode()).digest()[:8],"big")
        ident=(ident&0x0fffffffffffffff)|0xd000000000000000
        rng=random.Random(ident)
        out.append(dict(id=ident,era=era,kind=kind,prompt=prompt,answer=answer,
                        wrong=rng.sample(list(unique.values()),3),
                        source="https://www.wikidata.org/wiki/"+qid,license="CC0"))
        seen.add(prompt.casefold())
    assert len({x["id"] for x in out})==len(out)
    counts=collections.Counter(x["era"] for x in out)
    print("Verified music bank:",len(out),dict(counts),flush=True)
    assert len(out)>=100 and all(counts[x]>=4 for x in ("1700s","1800s","1950s","1960s","1970s","1980s","1990s","2000s","2010s","2020s","global")),counts
    (ROOT/"data/music_bank.json").write_text(json.dumps(out,ensure_ascii=False,indent=2)+"\n")
    (ROOT/"src/library/music_bank.inc").write_text(render(out))
if __name__=="__main__":main()
