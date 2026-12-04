# Community quiz packs (M7.5)

Create a UTF-8 JSON array with 1–50,000 questions. Each object must contain exactly these fields:

```json
[
  {
    "category": "movie",
    "prompt": "Who directed Jurassic Park (1993)?",
    "answer": "Steven Spielberg",
    "wrong": ["James Cameron", "Ridley Scott", "George Lucas"],
    "source": "https://www.wikidata.org/wiki/Q167726",
    "license": "CC0"
  }
]
```

Use movie or tv, four distinct choices, and reviewed CC0 Wikidata structured facts. Verify the example and every submitted fact against its source before distribution. Do not include copyrighted descriptions, lyrics, images or audio. The source URL format is checked, not the truth of the fact or its license.

Build on a computer with Python 3:

    python3 tools/build_entertainment.py questions.json entertainment.db

The builder prints the question count and SHA-256. Maximum JSON size is 16 MiB; maximum database size is 32 MiB. Prompts are limited to 240 UTF-8 bytes and choices to 120 bytes. Avoid characters unsupported by the current device font.

Copy the database to .quiiz/incoming.db on the SD card. Select Quiz Packs > Install / update from SD and confirm. This replaces the single active entertainment pack after validation; it does not merge packs. Keep backups of packs you want to reuse. Practice works offline without a music library.

For sharing, distribute the reviewed JSON, generated database, SHA-256 and attribution together. A checksum from the same untrusted source is not proof of authenticity. No automatic community downloads or executable content are supported. Signed manifests, multiple installed packs and a community catalog are future work.

Run make check (see Makefile for current host checks) before submitting changes. Device installation and rendering still need hardware validation.
