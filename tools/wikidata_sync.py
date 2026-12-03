#!/usr/bin/env python3
"""Optional desktop enrichment of already matched MusicBrainz artists."""
import argparse
import datetime
import json
import pathlib
import sqlite3
import time
import urllib.parse
import urllib.request
import uuid

UA = "QUIIZ/0.1 (https://github.com/lampsonlnguyen/q2-quiiz)"
def query(mbid):
    # A typed UUID is safe in this literal; never send artist names or paths.
    mbid = str(uuid.UUID(mbid))
    sparql = ('SELECT DISTINCT ?item ?kind ?year WHERE { '
              '?item wdt:P434 "' + mbid + '". '
              '{ ?item wdt:P31 wd:Q5; p:P569/psv:P569 ?date. BIND("birth_year" AS ?kind) } UNION '
              '{ ?item wdt:P31/wdt:P279* wd:Q215380; p:P571/psv:P571 ?date. BIND("formation_year" AS ?kind) } '
              '?date wikibase:timePrecision ?precision; wikibase:timeValue ?time. FILTER(?precision >= 9) '
              'BIND(YEAR(?time) AS ?year) } LIMIT 30')
    url = "https://query.wikidata.org/sparql?" + urllib.parse.urlencode({"query": sparql, "format": "json"})
    req = urllib.request.Request(url, headers={"User-Agent": UA, "Accept": "application/sparql-results+json"})
    time.sleep(1.1)
    with urllib.request.urlopen(req, timeout=30) as response:
        data = response.read(524289)
    if len(data) > 524288:
        raise ValueError("response exceeds limit")
    return json.loads(data)

def extract(payload):
    rows = payload["results"]["bindings"]
    if len(rows) >= 30:
        return []
    entities = {r["item"]["value"] for r in rows}
    if len(entities) != 1:
        return []
    item = next(iter(entities))
    prefix = "http://www.wikidata.org/entity/"
    if not item.startswith(prefix) or not item[len(prefix):].startswith("Q") or not item[len(prefix)+1:].isdigit():
        return []
    values = {(r["kind"]["value"], r["year"]["value"]) for r in rows}
    if len(values) != 1:
        return []
    kind, year = next(iter(values))
    if kind not in ("birth_year", "formation_year") or not year.isascii() or not year.isdigit() or not 1000 <= int(year) <= datetime.date.today().year:
        return []
    return [(kind, year, item)]

def sync(cache, limit):
    if not cache.is_file():
        raise ValueError("MusicBrainz cache not found")
    today = datetime.date.today().isoformat()
    with sqlite3.connect(cache) as db:
        db.execute("CREATE TABLE IF NOT EXISTS wikidata_lookups(mbid TEXT PRIMARY KEY,checked TEXT NOT NULL)")
        db.execute("CREATE TABLE IF NOT EXISTS fact_sources(mbid TEXT,predicate TEXT,source TEXT,PRIMARY KEY(mbid,predicate))")
        rows = db.execute("""SELECT DISTINCT mbid,artist FROM facts WHERE predicate='begin_area'
          AND license='CC0' AND mbid NOT IN (SELECT mbid FROM wikidata_lookups WHERE checked>=date('now','-30 days'))
          ORDER BY artist LIMIT ?""", (limit,)).fetchall()
        for mbid, artist in rows:
            facts = extract(query(mbid))
            with db:
                db.execute("DELETE FROM facts WHERE mbid=? AND predicate IN ('birth_year','formation_year')", (mbid,))
                db.execute("DELETE FROM fact_sources WHERE mbid=? AND predicate IN ('birth_year','formation_year')", (mbid,))
                for kind, value, source in facts:
                    db.execute("INSERT OR REPLACE INTO facts VALUES (?,?,?,?,?,?)", (mbid,artist,kind,value,today,"CC0"))
                    db.execute("INSERT OR REPLACE INTO fact_sources VALUES (?,?,?)", (mbid,kind,source))
                db.execute("INSERT OR REPLACE INTO wikidata_lookups VALUES (?,?)", (mbid,today))
        print(f"Checked {len(rows)} MusicBrainz IDs")

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cache", type=pathlib.Path)
    p.add_argument("--consent", action="store_true")
    p.add_argument("--limit", type=int, default=25)
    a = p.parse_args()
    if not a.consent or not 1 <= a.limit <= 100:
        p.error("explicit --consent and limit 1–100 required")
    sync(a.cache, a.limit)
