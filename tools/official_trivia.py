#!/usr/bin/env python3
"""Build a curated first-party pack from verified Wikidata claims (CC0).

Only explicitly selected, familiar subjects and expected answers are used.
No live query may silently substitute a different answer. A missing or
conflicting claim is skipped; insufficient category coverage fails closed.
"""
import collections
import json
import pathlib
import random
import re
import time
import urllib.parse
import urllib.request

from build_entertainment import build

UA = "QUIIZ official trivia pack/1 (https://github.com/lampsonlnguyen/q2-quiiz)"
API = "https://www.wikidata.org/w/api.php"
CATEGORIES = {
    "movie": ("P577", "In what year was the film {name} first released?", "year", """
The Godfather|1972
Jaws (film)|1975
Rocky|1976
E.T. the Extra-Terrestrial|1982
Back to the Future|1985
Jurassic Park (film)|1993
Titanic (1997 film)|1997
The Matrix|1999
Gladiator (2000 film)|2000
Finding Nemo|2003
The Dark Knight|2008
Avatar (2009 film)|2009
Inception|2010
Frozen (2013 film)|2013
Interstellar (film)|2014
Inside Out (2015 film)|2015
Coco (2017 film)|2017
Parasite (2019 film)|2019
Oppenheimer (film)|2023
Casablanca (film)|1942
"""),
    "tv": ("P580", "In what year did the TV series {name} begin?", "tvyear", """
Friends|1994
Seinfeld|1989
The Simpsons|1989
The X-Files|1993
Lost (2004 TV series)|2004
Breaking Bad|2008
Game of Thrones|2011
Stranger Things|2016
The Crown (TV series)|2016
The Office (American TV series)|2005
House (TV series)|2004
Sherlock (TV series)|2010
The Walking Dead (TV series)|2010
The Mandalorian|2019
Better Call Saul|2015
The Big Bang Theory|2007
Modern Family|2009
Squid Game|2021
Wednesday (TV series)|2022
The Sopranos|1999
"""),
    "general": ("P50", "Who wrote {name}?", "entity", """
Pride and Prejudice|Jane Austen
Jane Eyre|Charlotte Brontë
Wuthering Heights|Emily Brontë
Oliver Twist|Charles Dickens
The Adventures of Tom Sawyer|Mark Twain
The Great Gatsby|F. Scott Fitzgerald
The Old Man and the Sea|Ernest Hemingway
The Hobbit|J. R. R. Tolkien
Nineteen Eighty-Four|George Orwell
Animal Farm|George Orwell
Frankenstein|Mary Shelley
Dracula|Bram Stoker
The Picture of Dorian Gray|Oscar Wilde
The Little Prince|Antoine de Saint-Exupéry
The War of the Worlds|H. G. Wells
Treasure Island|Robert Louis Stevenson
The Time Machine|H. G. Wells
Little Women|Louisa May Alcott
Moby-Dick|Herman Melville
The Secret Garden|Frances Hodgson Burnett
"""),
    "geography": ("P36", "What is the capital of {name}?", "entity", """
France|Paris
Germany|Berlin
Italy|Rome
Spain|Madrid
Portugal|Lisbon
Canada|Ottawa
Australia|Canberra
Japan|Tokyo
South Korea|Seoul
Vietnam|Hanoi
Thailand|Bangkok
Philippines|Manila
New Zealand|Wellington
Argentina|Buenos Aires
Chile|Santiago
Peru|Lima
Greece|Athens
Norway|Oslo
Sweden|Stockholm
Finland|Helsinki
"""),
    "history": ("P569", "In what year was {name} born?", "year", """
George Washington|1732
Abraham Lincoln|1809
Thomas Jefferson|1743
Benjamin Franklin|1706
Napoleon|1769
Queen Victoria|1819
Florence Nightingale|1820
Harriet Tubman|1822
Martin Luther King Jr.|1929
Nelson Mandela|1918
Mahatma Gandhi|1869
Winston Churchill|1874
Franklin D. Roosevelt|1882
John F. Kennedy|1917
Theodore Roosevelt|1858
Rosa Parks|1913
Eleanor Roosevelt|1884
Susan B. Anthony|1820
Helen Keller|1880
Amelia Earhart|1897
"""),
    "science": ("P1086", "What is the atomic number of {name}?", "number", """
Hydrogen|1
Helium|2
Lithium|3
Beryllium|4
Boron|5
Carbon|6
Nitrogen|7
Oxygen|8
Fluorine|9
Neon|10
Sodium|11
Magnesium|12
Aluminium|13
Silicon|14
Phosphorus|15
Sulfur|16
Chlorine|17
Argon|18
Potassium|19
Calcium|20
Iron|26
Copper|29
Silver|47
Gold|79
Mercury (element)|80
"""),
    "sports": ("P641", "Which sport is {name} associated with?", "entity", """
Serena Williams|tennis
Roger Federer|tennis
Rafael Nadal|tennis
Tiger Woods|golf
Jack Nicklaus|golf
Michael Phelps|swimming
Katie Ledecky|swimming
Usain Bolt|athletics
Eliud Kipchoge|athletics
Simone Biles|artistic gymnastics
LeBron James|basketball
Stephen Curry|basketball
Lionel Messi|association football
Cristiano Ronaldo|association football
Wayne Gretzky|ice hockey
Sidney Crosby|ice hockey
Muhammad Ali|boxing
Mike Tyson|boxing
Lewis Hamilton|Formula One
Max Verstappen|Formula One
Tadej Pogačar|road bicycle racing
Kelly Slater|surfing
Tom Brady|American football
Patrick Mahomes|American football
"""),
}
# A handful of common display aliases; never silently change a subject or answer.
ALIASES = {
    "aluminium": "aluminium", "aluminum": "aluminium",
    "track and field": "athletics", "athletics": "athletics",
    "association football": "association football", "football": "association football",
    "formula 1": "formula one", "formula one": "formula one",
    "road cycling": "road bicycle racing", "road bicycle racing": "road bicycle racing",
    "j.r.r. tolkien": "j. r. r. tolkien",
    "h.g. wells": "h. g. wells",
}
def norm(value):
    value = " ".join(value.casefold().split())
    return ALIASES.get(value, value)

def api(**params):
    url = API + "?" + urllib.parse.urlencode(dict(action="wbgetentities", format="json", **params))
    for attempt in range(4):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": UA, "Accept": "application/json"})
            with urllib.request.urlopen(req, timeout=45) as response:
                raw = response.read(8 * 1024 * 1024 + 1)
            if len(raw) > 8 * 1024 * 1024:
                raise OverflowError("Wikidata response too large")
            data = json.loads(raw)
            if "error" in data:
                raise ValueError(str(data["error"]))
            time.sleep(0.5)
            return data["entities"]
        except (OSError, ValueError, KeyError) as err:
            if attempt == 3:
                raise
            print("Wikidata retry:", err, flush=True)
            time.sleep(2 ** attempt)

def subject_entities(titles):
    """Bound each request; subdivide oversized entities rather than retrying them."""
    result = {}
    def fetch(chunk):
        try:
            result.update(api(sites="enwiki", titles="|".join(chunk),
                              props="claims|sitelinks", redirects="yes"))
        except OverflowError:
            if len(chunk) == 1:
                print("Skipping oversized Wikidata entity:", chunk[0], flush=True)
                return
            middle = len(chunk) // 2
            fetch(chunk[:middle])
            fetch(chunk[middle:])
    for start in range(0, len(titles), 5):
        fetch(titles[start:start + 5])
    return result

def snaks(entity, prop):
    statements = [x for x in entity.get("claims", {}).get(prop, []) if x.get("rank") != "deprecated"]
    best = [x for x in statements if x.get("rank") == "preferred"] or statements
    if any(x.get("mainsnak", {}).get("snaktype") != "value" for x in best):
        return []
    return [x["mainsnak"]["datavalue"]["value"] for x in best]

def years(values):
    result = set()
    for x in values:
        if isinstance(x, dict) and x.get("precision", 0) >= 9:
            m = re.match(r"^\+0*([1-9][0-9]{0,3})-", x.get("time", ""))
            if m:
                result.add(int(m.group(1)))
    return result

def main():
    selected = {}
    for category, (prop, template, kind, raw) in CATEGORIES.items():
        subjects = dict(line.split("|", 1) for line in raw.strip().splitlines())
        entities = subject_entities(list(subjects))
        pending = []
        ids = set()
        for qid, entity in entities.items():
            if not re.fullmatch(r"Q[1-9][0-9]*", qid):
                continue
            title = entity.get("sitelinks", {}).get("enwiki", {}).get("title", "")
            if title not in subjects:
                continue
            expected = subjects[title]
            values = snaks(entity, prop)
            if kind == "tvyear" and not values:
                values = snaks(entity, "P577")
            if kind == "entity":
                value_ids = {v["id"] for v in values if isinstance(v, dict) and "id" in v}
                if len(value_ids) != 1:
                    continue
                ident = next(iter(value_ids))
                ids.add(ident)
                pending.append((qid, title, expected, ident))
            elif kind == "number":
                actual = {str(int(v["amount"])) for v in values if isinstance(v, dict)
                          and re.fullmatch(r"\+?[0-9]+", v.get("amount", ""))}
                if actual == {expected}:
                    pending.append((qid, title, expected, None))
            else:
                actual = years(values)
                # Release/start years may vary by country. Verify the earliest
                # best-ranked recorded year equals the curated answer.
                if actual and (str(min(actual)) == expected if category in ("movie", "tv")
                               else actual == {int(expected)}):
                    pending.append((qid, title, expected, None))
        labels = {}
        if ids:
            for ident, entity in api(ids="|".join(sorted(ids)), props="labels", languages="en").items():
                labels[ident] = entity.get("labels", {}).get("en", {}).get("value", "")
        verified = []
        for qid, title, expected, ident in pending:
            if ident is not None and norm(labels.get(ident, "")) != norm(expected):
                continue
            verified.append((qid, title, expected))
        # Preserve disambiguators for source titles where they matter.
        pool = sorted({answer for _, _, answer in verified})
        if len(verified) < 10 or len(pool) < 4:
            raise ValueError(f"{category}: only {len(verified)} verified questions / {len(pool)} answers")
        rng = random.Random(20261209)
        rows = []
        for qid, title, answer in sorted(verified):
            wrong = [x for x in pool if x != answer]
            if kind in ("year", "tvyear", "number"):
                wrong.sort(key=lambda x: (abs(int(x) - int(answer)), int(x)))
                wrong = wrong[:8]
            rows.append(dict(category=category, prompt=template.format(name=title), answer=answer,
                             wrong=rng.sample(wrong, 3),
                             source="https://www.wikidata.org/wiki/" + qid, license="CC0"))
        selected[category] = rows
        print(f"{category}: {len(rows)} verified questions", flush=True)
    data = [row for category in CATEGORIES for row in selected[category]]
    target = pathlib.Path("build/official")
    target.mkdir(parents=True, exist_ok=True)
    source = target / "entertainment.json"
    source.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    build(source, target / "entertainment.db")

if __name__ == "__main__":
    main()
