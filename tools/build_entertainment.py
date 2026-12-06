#!/usr/bin/env python3
"""Build a deterministic, local-only SQLite pack from reviewed CC0 structured facts."""
import argparse
import hashlib
import json
import os
import pathlib
import re
import sqlite3
import tempfile

def clean(s, limit):
    if not isinstance(s, str) or not s.strip() or len(s.encode("utf-8")) > limit or any(ord(c)<32 or ord(c)==127 for c in s):
        raise ValueError("invalid display text")
    return s.strip()

def unique_object(pairs):
    result={}
    for key,value in pairs:
        if key in result:
            raise ValueError("duplicate JSON key")
        result[key]=value
    return result

def build(source, output):
    if source.stat().st_size > 16*1024*1024:
        raise ValueError("source too large")
    data=json.loads(source.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    if not isinstance(data,list) or not 1<=len(data)<=50000:
        raise ValueError("expected 1–50000 questions")
    rows=[];seen=set();ids=set()
    for q in data:
        if not isinstance(q,dict) or set(q)!={"category","prompt","answer","wrong","source","license"}:
            raise ValueError("invalid question fields")
        if not isinstance(q["wrong"],list) or len(q["wrong"])!=3:
            raise ValueError("expected three distractors")
        category=q["category"]
        if category not in ("movie","tv","general","geography","history","science","sports") or q["license"]!="CC0":
            raise ValueError("unsupported category or license")
        src=q["source"]
        if not isinstance(src,str) or not re.fullmatch(r"https://www\.wikidata\.org/wiki/Q[1-9][0-9]*",src):
            raise ValueError("Wikidata provenance required")
        prompt=clean(q["prompt"],240)
        answers=[clean(q["answer"],120)]+[clean(x,120) for x in q["wrong"]]
        if len(answers)!=4 or len({x.casefold() for x in answers})!=4:
            raise ValueError("need four unique choices")
        key=(category,prompt.casefold())
        if key in seen:
            raise ValueError("duplicate or conflicting prompt")
        seen.add(key)
        ident=int.from_bytes(hashlib.sha256((category+"\0"+prompt).encode()).digest()[:8],"big")&((1<<60)-1)
        if not ident or ident in ids:
            raise ValueError("id collision")
        ids.add(ident)
        rows.append((ident,category,prompt,*answers,src,"CC0"))
    output.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(dir=output.parent,suffix=".db")
    os.close(fd)
    try:
        with sqlite3.connect(tmp) as db:
            db.executescript("""PRAGMA user_version=1;
            CREATE TABLE questions(id INTEGER PRIMARY KEY,category TEXT NOT NULL,prompt TEXT NOT NULL,
            answer TEXT NOT NULL,wrong1 TEXT NOT NULL,wrong2 TEXT NOT NULL,wrong3 TEXT NOT NULL,
            source TEXT NOT NULL,license TEXT NOT NULL);
            CREATE INDEX category_idx ON questions(category,id);""")
            db.executemany("INSERT INTO questions VALUES (?,?,?,?,?,?,?,?,?)",sorted(rows))
            db.commit()
            if db.execute("PRAGMA integrity_check").fetchone()!=("ok",):
                raise ValueError("invalid SQLite output")
        if os.path.getsize(tmp)>32*1024*1024:
            raise ValueError("pack exceeds device budget")
        os.replace(tmp,output)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)
    digest=hashlib.sha256(output.read_bytes()).hexdigest()
    print(f"{len(rows)} questions, SHA-256 {digest}")
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=pathlib.Path)
    p.add_argument("output",type=pathlib.Path)
    a=p.parse_args()
    build(a.source,a.output)
