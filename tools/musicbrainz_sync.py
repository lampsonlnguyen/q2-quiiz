#!/usr/bin/env python3
"""Explicitly opt-in desktop sync; only individual artist names leave the machine."""
import argparse
import datetime
import json
import pathlib
import sqlite3
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid

UA = "QUIIZ/0.1 (https://github.com/lampsonlnguyen/q2-quiiz)"
SCHEMA = """CREATE TABLE IF NOT EXISTS facts (
mbid TEXT NOT NULL, artist TEXT NOT NULL, predicate TEXT NOT NULL,
value TEXT NOT NULL, retrieved TEXT NOT NULL, license TEXT NOT NULL,
PRIMARY KEY(mbid,predicate));
CREATE TABLE IF NOT EXISTS lookups (
artist TEXT PRIMARY KEY, checked TEXT NOT NULL);"""
def match(name, payload):
    # Reject ambiguous exact names, even if one candidate scores higher.
    matches = [a for a in payload.get("artists", [])
               if a.get("name", "").casefold() == name.casefold()]
    if len(matches) != 1 or payload.get("count", 0) > len(payload.get("artists", [])):
        return None
    a = matches[0]
    if a.get("score") != 100:
        return None
    try:
        uuid.UUID(a["id"])
    except (KeyError, ValueError, TypeError):
        return None
    return a

def facts(a):
    # Use an explicit begin-area rather than equating associated country with origin.
    area = a.get("begin-area") or {}
    name = area.get("name")
    if isinstance(name, str) and 0 < len(name.encode()) < 512:
        yield "begin_area", name

def fetch(name):
    escaped = name.replace("\\", "\\\\").replace('"', '\\"')
    q = urllib.parse.urlencode({"query": 'artist:"' + escaped + '"', "fmt": "json", "limit": 25})
    for attempt in range(3):
        time.sleep(1.1 if attempt == 0 else 5 * 2 ** attempt)
        try:
            req = urllib.request.Request("https://musicbrainz.org/ws/2/artist/?" + q, headers={"User-Agent": UA, "Accept": "application/json"})
            with urllib.request.urlopen(req, timeout=15) as response:
                raw = response.read(524289)
            if len(raw) > 524288:
                raise ValueError("oversized response")
            return json.loads(raw)
        except urllib.error.HTTPError as e:
            if e.code not in (429, 503) or attempt == 2:
                raise
            retry = e.headers.get("Retry-After", "")
            if retry.isdigit():
                if int(retry) > 60:
                    raise
                time.sleep(int(retry))
        except (TimeoutError, urllib.error.URLError):
            if attempt == 2:
                raise

def sync(library, output, limit):
    if library.resolve() == output.resolve():
        raise ValueError("cache must be separate from library")
    today = datetime.date.today().isoformat()
    cutoff = (datetime.date.today() - datetime.timedelta(days=30)).isoformat()
    with sqlite3.connect(library.resolve().as_uri() + "?mode=ro", uri=True) as src, sqlite3.connect(output) as dst:
        dst.executescript(SCHEMA)
        names = src.execute("SELECT min(songer) FROM songtable WHERE trim(songer)<>'' GROUP BY songer COLLATE NOCASE ORDER BY songer COLLATE NOCASE")
        done = 0
        for (name,) in names:
            if done >= limit:
                break
            if not isinstance(name, str) or not 0 < len(name.encode()) <= 160:
                continue
            if dst.execute("SELECT 1 FROM lookups WHERE artist=? AND checked>=?", (name, cutoff)).fetchone():
                continue
            a = match(name, fetch(name))
            with dst:
                dst.execute("DELETE FROM facts WHERE artist=?", (name,))
                if a:
                    dst.executemany("INSERT OR REPLACE INTO facts VALUES (?,?,?,?,?,?)",
                                    [(a["id"], name, k, v, today, "CC0") for k, v in facts(a)])
                dst.execute("INSERT OR REPLACE INTO lookups VALUES (?,?)", (name, today))
            done += 1
        print(f"Checked {done} artist names; cache: {output}")

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("library", type=pathlib.Path)
    p.add_argument("output", type=pathlib.Path)
    p.add_argument("--limit", type=int, default=25)
    p.add_argument("--consent", action="store_true", help="allow artist names to be sent to MusicBrainz")
    args = p.parse_args()
    if not args.consent or not 1 <= args.limit <= 100:
        p.error("explicit --consent and a limit of 1–100 are required")
    sync(args.library, args.output, args.limit)
if __name__ == "__main__":
    main()
