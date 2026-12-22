# QUIIZ

<img width="375" height="125" alt="banner" src="https://github.com/user-attachments/assets/05175255-9c94-4066-8eb5-4fcb4ddb7055" />


Hardware-inspired palette: champagne gold `#E4C9A3`, purple `#B9A5E5`, burgundy `#805068`, silver `#D4D6DC`, orange `#FF9850`, graphite `#303039`. These are creative approximations, not official finish specifications.

**Two I's. One music quiz.** The double I represents Roman numeral II, a nod to the Q2.

An iQuiz-inspired native card game for Shanling Q2 / Q2 Pod: music quizzes built from your own library, offline trivia packs, practice, daily challenges, survival and local two-player mode. Official v1.0.0; physical Q2 validation is incomplete.

## Install
Download `quiiz.zip` and `SHA256SUMS` from the latest release on the Releases page, check `sha256sum -c SHA256SUMS`, then extract `quiiz.zip` to the SD card root so the `.quiiz` folder sits at the top level. QUIIZ appears in the Games row. Back up `.quiiz` (settings, scores and packs) before updating. Trivia packs are installed separately from Quiz Packs.

## Roadmap
1. M1: native C engine, deterministic scoring, host tests, read-only songtable adapter.
2. M2: Q2 framebuffer, clickwheel, theme, lifecycle, MIPS build and card packaging.
3. M3: local audio snippets via firmware ffmpeg; exclusive audio ownership and cleanup, artist/title/album modes.
4. M4: opt-in online sync via TLS libcurl, MusicBrainz IDs and Wikidata enrichment; bounded cache, retries, cancellation.
5. M5: desktop/server database builder, versioned signed SQLite packs, music/movie/TV categories, source provenance.
6. M6: personalized question templates, difficulty, ambiguity rejection, multilingual aliases, daily/practice modes.
7. M7: hardware profiling, audio restoration, release CI and community packs.
8. M8: native UI polish, community pack slots and pack-specific high scores.
9. M9: survival, missed-answer review, replay and two-player pass-and-play.
10. M10: verified alpha and beta publication from release tags.

## Host prototype
Install a C compiler and SQLite development headers. Run make check, then ./quiz /path/to/database.db .
The Q2 library is /mnt/data/database.db (reference: DiamondBond/q2-mixtape src/lib.c and src/mixtape.h). Open read-only; never modify firmware data. Host prototype uses terminal input, not hardware controls.

## Database policy
Use MusicBrainz CC0 core data and Wikidata CC0 structured facts. Keep supplemental licensed data separate; TMDB optional only subject to its terms. Store source entity ID, predicate, value, retrieval date, license and provenance. Do not copy copyrighted biographies, lyrics or audio. Generate questions from verified facts with one unambiguous answer. Never upload files, paths, listening history or the entire library; opt-in lookup sends only necessary artist/title metadata. Cache per entity; respect MusicBrainz rate limits (one request/sec), identify client, back off on errors. No network required during gameplay. Use compact indexed SQLite shards on SD, not a full in-RAM database.

References: https://github.com/DiamondBond/q2-mixtape ; https://musicbrainz.org/doc/About/Data_License ; https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting ; https://www.wikidata.org/wiki/Wikidata:Licensing

## Music History (offline, opt-in desktop sync)
Copy the Q2 music library database to your computer. Run:
```sh
python3 tools/musicbrainz_sync.py database.db musicbrainz.db --consent --limit 25
```
Copy the resulting cache to the SD card at `.quiiz/musicbrainz.db`. Open Music Trivia in QUIIZ. At least four distinct cached begin areas are required. Only individual artist names are sent, not song paths, audio or listening history. Ambiguous matches are skipped; name-only matches are provisional. Existing entries are refreshed after 30 days. No network is used during gameplay. Native sync is also available from Sync Music Trivia: connect Wi-Fi before opening the game, confirm sharing individual artist names, and use Back to cancel. Like Q2 Wordle, the normal build attempts HTTPS directly, with a 10-second connection timeout, without checking wireless association first. Cached facts remain playable offline. Keep the user Wi-Fi switch enabled; if Smart Wi-Fi has put the radio to sleep, manually reconnect and retry. The experimental `gamewifi` firmware interface is retained but disabled by default pending hardware validation. No automatic synchronization.

## Offline-first gameplay
Every question is generated exclusively from local library metadata, local audio/artwork, or already cached trivia. No quiz mode invokes HTTPS, even when Wi-Fi is available. Sync is a separate opt-in action; the worker attempts HTTPS directly even if the kernel reports no active wireless link. A missing or insufficient trivia cache does not disable local music quizzes. Existing rounds finish early when their local question pool is exhausted. Network errors do not erase committed facts or prevent offline gameplay.

## Wikidata enrichment (desktop preview)
After MusicBrainz sync, run `python3 tools/wikidata_sync.py musicbrainz.db --consent --limit 25` before copying the cache to the card. This sends MusicBrainz IDs only, rejects conflicting facts, records Wikidata entity provenance, and adds birth and formation year questions to Music History when four distinct values of the same predicate are cached. On-device Wikidata download is also available in Sync Music Trivia. Gameplay remains entirely offline.

Native Sync Music Trivia now enriches up to 25 cached MusicBrainz IDs using Wikidata after the MusicBrainz stage; progress reserves 25 slots per stage (not an exact count of downloaded facts). Both stages run only after consent and never during gameplay. A service failure retains earlier committed facts.

## Entertainment packs (M5.1)
Movies, TV Shows and Entertainment Mix read a version-1 SQLite pack at `.quiiz/entertainment.db`. They do not require a music library or Wi-Fi. Build a local pack from reviewed CC0 question JSON with `python3 tools/build_entertainment.py questions.json entertainment.db`. Each item has category (`movie` or `tv`), prompt, answer, wrong (three unique alternatives), source (Wikidata entity URL), and license (`CC0`). The builder validates structure and provenance format, not factual accuracy. The device reads a manually installed pack with a 32 MiB size limit. Signed distribution, actual sourced content ingestion and on-device verification are later phases; do not treat third-party packs as authenticated.

## Entertainment data importer (M5.2)
On a computer with internet access run `python3 tools/import_entertainment.py build/entertainment.json --limit 200 --pack build/entertainment.db`. The importer queries Wikidata structured CC0 release dates, filters conflicting years, skips duplicate titles in the returned dataset, and generates same-type distractors from observed years. Review the JSON before distributing the pack. Copy the database to `.quiiz/entertainment.db`. Live endpoint availability, query performance and global title ambiguity are not guaranteed. No device network requests are needed for playback. The importer also generates single-director movie questions and movie/TV cast questions. Cast distractors exclude every returned credited person; director questions with multiple credited directors are skipped. Only ASCII person names fitting the current device font are used. Missing Wikidata credits and global title ambiguity still require review.

## Mixed answer formats (M6 preview)
Every fifth question attempts a randomly selected alternate format: spell the answer, missing letters, scrambled letters, or true/false. Unsupported answers fall back to multiple choice; audio and cover questions stay multiple choice. Letter entry supports ASCII letters, digits and selected punctuation, case-insensitive grading, wheel selection, Centre to append, Back to erase (Back with nothing entered exits), and a Submit slot after the last character. Missing-letter entry jumps between blanks. Letter rounds allow 60 seconds; practice stays untimed. The keyboard is a standalone native implementation, not yet the firmware keyboard. No network is used.

## Quiz settings (M6.2)
Settings offers Easy/Normal/Hard timers (30/20/12 seconds for choice questions, 90/60/45 for typing), 5/10/20-question rounds, and Multiple Choice/Mixed/More Variety (alternate formats attempted never/every fifth/every second question). Practice remains untimed. Difficulty currently changes time pressure only, not content difficulty. Settings are session-local until persistence is added. The keyboard shows nearby characters, the insertion cursor and a submit slot; Play submits immediately on typing questions. True/false now balances true and false statements equally.

## Persistent settings and records (M6.3)
Settings and personal records are stored in `.quiiz/state.db`, separate from firmware and trivia databases. High Scores shows best points, best correct count and completed rounds by quiz category, current difficulty, round length and answer variety. Practice and incomplete rounds do not count. Settings are saved when changed. No account, network or cloud leaderboard is involved. SQLite storage errors are nonfatal; settings-save errors are not yet surfaced in UI.

## Daily Challenge (M6.4)
Daily Challenge uses the device's local calendar date, ten Normal-timer questions and Mixed formats, independent of normal settings. It uses artist questions when a music catalog is available, otherwise the entertainment pack. Practice today's quiz is untimed and does not record a score. Only the first completed ten-question result per date is stored in state.db; incomplete runs can be retried. The seed is not displayed. Repeatability requires the same local data and app version: changes to the library or pack can change questions, and the local device clock is trusted. This is a local personal challenge, not a global leaderboard or tamper-proof contest.

## Game feedback (M6.5)
Original synthesized stereo PCM cues for correct/wrong answers, countdown, streaks and round completion use the same audio2 ownership handshake and firmware sink as song clips. Cues are short, low-amplitude and best-effort: they never require ffmpeg or network and are skipped if audio is busy. Countdown is suppressed for audio/cover and practice questions. Game sounds can be disabled in Settings and persist in a separate preferences table compatible with existing state.db. Visual feedback includes a short accent animation, animated score count and streak text. Audio routing, ownership latency and restoration need hardware verification; there is no confirmed firmware clickwheel-setting integration.

## Achievements and statistics (M6.6)
The Achievements menu shows seven unlockable milestones and a lifetime statistics page (wheel switches pages). Counters are updated atomically with completed competitive round records; practice, aborted and duplicate daily results are excluded. Lifetime totals begin with this version; existing daily records still count toward the seven-day achievement, but historical high-score summaries cannot reconstruct exact past answers or streaks. All data is local in state.db. No online leaderboard.

## Quiz Pack Manager (M5.4a)
Copy a reviewed entertainment SQLite pack to `.quiiz/incoming.db` on the SD card, open Quiz Packs, select Install / update from SD and confirm. The app copies to a temporary file, checks size (32 MiB), schema version, SQLite integrity, row count (50,000 maximum), categories, unique answer choices and CC0 source format, then atomically replaces entertainment.db. Invalid input leaves the old pack intact. Remove requires confirmation and affects only entertainment.db. The incoming file is retained. These checks are structural, not cryptographic authentication or factual verification. Installation runs synchronously with a bounded SQLite instruction budget; device speed and power-loss behavior need testing. HTTPS downloads and signed manifests remain separate next steps.

## Online pack downloads (M5.4b)
Quiz Packs > Download official pack requires explicit confirmation and attempts HTTPS directly. It streams a fixed first-party HTTPS URL (raw.githubusercontent.com/lampsonlnguyen/q2-quiiz/main/packs/entertainment.db) to a temporary file with a 32 MiB cap, certificate verification, no redirects, byte progress and cancellation. After SQLite validation the temporary file atomically replaces the installed pack. Cancel/failure before rename preserves the old pack. No library metadata is sent. The official pack is published at this endpoint. No automatic download or signature verification yet. TLS CA compatibility requires hardware testing.

## Online pack integrity (M5.4c, part 1)
The online installer first retrieves `packs/entertainment.sha256` over verified HTTPS (exactly 64 hex characters, optional LF), compares the installed database hash to skip redundant downloads, and checks the downloaded temporary file against that hash before SQLite validation and atomic replacement. SHA-256 is streaming and tested against Python hashlib. The pack build workflow now emits the checksum beside the database. Publish both files together after reviewing content. A mismatch fails closed. This is integrity checking and same-origin HTTPS trust, NOT independently signed authenticity; a compromised repository could replace both files. Public-key signatures and reviewed pack publication remain outstanding. No automatic network calls during gameplay.

## Native performance pass (M7.1)
Framebuffer fills clip once per rectangle and write contiguous physical scanline spans. Title rendering follows the rotated panel's memory order. Static screens avoid timeout-driven redraws when only background audio is being serviced; timed questions and feedback animations still refresh. The entertainment reader targets a 512 KiB SQLite page cache. Offline regression tests cover absent/corrupt entertainment packs, unaffected local music questions, and valid pack playback without a music catalog. Actual CPU, RAM and battery gains require physical measurement. Pack downloads remain optional; public-key signing is not required for the planned first release.

## Automated native builds (M7.2)
The Native Q2 build workflow runs host checks, prepares a firmware V1.36 sysroot using the same pinned stock archive and Debian headers as q2-utilities-app, builds the MIPS executable, verifies the install ZIP and uploads `quiiz-card-app` containing `quiiz.zip` and `SHA256SUMS`. No tag or release is automatically published yet. The native build must pass before a first alpha can be released. Physical testing remains necessary.

## Performance pass 2
Audio and artwork selection now samples up to 32 candidate paths before filesystem checks, avoiding a stat and repeated cover probes for every track on the SD card. The temporary reservoir is approximately 49 KiB and freed immediately. If every sampled path is missing or excluded, the mode can end early even if another eligible path exists; ordinary metadata quizzes remain unaffected. Music facts use a grouped predicate eligibility query instead of a correlated count, and the stock-library SQLite page cache targets 1 MiB. Timed redraws are suppressed when the visible timer has not changed; untimed audio questions no longer poll after playback stops. These are code-level optimizations, not measured device benchmarks.

## M8.1 — practice and media readiness
Practice now opens an untimed category picker, including offline Movies, TV and Entertainment Mix without a music catalog. Practice rounds do not update competitive records. The question clock and answer confirmation wait for a cover or audio sink readiness; this is a software readiness signal, not measured audible onset. Hardware validation remains deferred to M7.


## M7.4 device profiling

Create an empty `.quiiz/profile.enable` file on the SD card, launch Quiiz, play a representative session, then exit normally. Read `.quiiz/profile.log`. Remove the marker to disable profiling. Each exit replaces the previous report. CPU utilization (one core = 100%) is `(self_cpu_us + child_cpu_us) / (elapsed_ms * 10)`. Child RSS is the maximum of reaped children, not combined concurrent memory; audio launch timing does not measure audible playback. No battery percentage or power estimate is inferred from CPU time.

Device acceptance: compare idle menu, timed and practice trivia, album covers, 100 rounds, audio snippets and cues with wired/Bluetooth/USB output. Repeat with a 50,000-track library. Record firmware version, brightness, output, Wi-Fi state and battery start/end over matched-duration runs. Compare with profiling disabled. Check the 24 MiB working-memory and 100 ms response targets using device measurements; report audible startup separately against the 2 s target. Preserve the report before another run. A forced kill may prevent report creation.


## Expanded trivia categories
Community JSON packs accept `general`, `geography`, `history`, `science` and `sports` in addition to `movie` and `tv`. The new modes read only matching questions; All Trivia samples across every supported category in the active pack. Entertainment Mix remains movie/TV only. Existing v1 packs still work, but new categories require author-supplied reviewed CC0 Wikidata facts; the official importer defaults to film and TV content. Old firmware app builds will reject packs containing the new categories. Existing score category IDs are unchanged.


To generate an expanded preview, run `python3 tools/import_entertainment.py build/entertainment.json --limit 200 --expanded --pack build/entertainment.db`. Review generated questions and verify the checksum before publishing. Templates cover capitals, birthplaces, discoverers/inventors, sports-team countries and book authors. Live Wikidata requests and factual coverage remain to be verified.


## Community pack slots (M8)
Quiz Packs now offers the official slot (`entertainment.db`) and four community slots (`community-1.db` through `community-4.db`). Copy a reviewed pack to `.quiiz/incoming.db`, choose Next pack slot, Install / update from SD, and Use selected pack. Only one pack supplies trivia at a time. Selection is stored in `.quiiz/active-pack`; missing or invalid saved community packs fall back to the official slot on launch. Online updates only target the official slot. Removing the active community slot returns selection to the official slot. Existing databases need no migration. All packs retain the v1 schema and the existing validation limits. Device testing and per-pack score isolation remain outstanding.


## Pack-specific high scores
Competitive trivia records are isolated by installed slot (official and community 1–4), category, difficulty, round length and question variety. Existing official and local-library scores retain their keys. Library scores and lifetime achievements remain shared. Daily challenge records remain one per calendar day. Scores belong to slots, not database fingerprints: replacing or removing a pack retains the slot's historical records. No database migration is required.


## M9 gameplay
Survival starts with three lives and ends after three wrong answers/timeouts or at most 20 unique questions. High Scores: Centre toggles normal and Survival records, wheel chooses category. Survival records are independent per category, pack slot, difficulty and variety. Multiplayer is offline two-player pass-and-play on one device, alternating individual questions for up to ten questions with a handoff screen; points are separate and ordinary score records are not affected. Results offer missed-answer review and replay of answered questions as untimed multiple-choice practice. History is held only in memory for the current round; replay preserves original prompts, choices and media references but not typed/boolean format, and does not award competitive scores. Device validation remains required.

## v0.3.0-beta.2

Multiplayer, About and Exit are on the main menu. Multiplayer category selection works with the clickwheel. Unplayable audio questions are replaced without losing points, lives, streaks, turns or round slots; failed question IDs are excluded for the round, with a bounded retry limit.

## v0.3.0-beta.3

On-demand Smart Wi-Fi for MusicBrainz/Wikidata synchronization and official pack downloads, on firmware advertising `gamewifi`. Older firmware continues to support manually connected Wi-Fi. The official 137-question starter pack is now published separately, with all seven categories and SHA-256 verification. Physical device validation remains pending.

## Current networking compatibility

Normal releases use direct HTTPS requests with a 10-second connection timeout (Q2 Wordle approach). Existing trivia caches are retained on connection failure or cancellation. To test experimental Smart Wi-Fi on patched firmware advertising `gamewifi`, use a clean device build with `make clean && make q2 Q2_GAMEWIFI=1` and the usual sysroot/library settings. This feature is not enabled in release CI until device validation confirms it. No Wi-Fi wake is promised on current firmware.

## v0.3.0-beta.4

- Built-in offline music trivia (262 questions) for new devices without songs or downloaded packs.
- Quick Play gives generic music trivia a one-in-twenty selection opportunity, with a full offline fallback when other sources are unavailable.
- Original synthesized jingles, feedback cues and optional looping background music; music identification clips retain priority.
- Settings moved to Home, with About and credits nested inside Settings.
- Wordle-style direct HTTPS requests by default; experimental firmware Smart Wi-Fi wake remains disabled until device validation.
- Physical Q2 audio and networking validation remains pending.

## v0.3.0-beta.5

- Name That Song, Name That Artist and Name That Album hide the answer options while the clip plays: each option shows only the first letter of each word (e.g. `B_______ R_______`), so you have to listen instead of reading the tiles. Full names return on the answer screen and in Review. Applies in Quick Play too.
- Physical Q2 audio and networking validation remains pending.

## v1.0.0

- Sound effects you can actually hear: a round now takes the sound once and keeps one stream open, so the right/wrong jingles, streak, countdown ticks and end-of-round fanfares play instantly instead of being lost while the output opens. New wheel clicks and key-press sounds, louder cues. Your music pauses for the round and resumes from its place when you leave the results (turn off Game sounds and Background music to keep it playing in trivia rounds).

## v1.0.1-beta.2

- Hidden answers in Name That Song, Artist and Album show at most two letters: the first letter of the first two words, with later words fully blank, so long titles no longer spell themselves out.

## v1.0.2

- Official release of v1.0.1-beta.2: hidden answers show at most two letters, plus the relocatable app folder from v1.0.1-beta.1.

## Alpha and beta releases (M10.1)
Setting `VERSION` on main to `X.Y.Z-alpha.N` or `X.Y.Z-beta.N` publishes that version once its Native Q2 build passes; CI creates the `vX.Y.Z-…` tag. Alternatively, pushing a tag of the form `vMAJOR.MINOR.PATCH-alpha.N` or `vMAJOR.MINOR.PATCH-beta.N` on a commit already on main runs the Native Q2 build, re-checks the exact artifact's SHA-256 and card layout, and publishes `quiiz.zip` and `SHA256SUMS`. Alpha tags become GitHub prereleases; beta tags become full releases, marked latest and labelled Beta. Existing releases are never overwritten. The maintainer explicitly requested v1.0.0 as an official release before physical-device validation; CI permits that version and the likewise requested v1.0.2 only, after the same automated checks. Future stable versions still require the device gate in docs/RELEASE-CHECKLIST.md.

## Credits

- **Created by** Lampson Nguyen ([lampsonlnguyen](https://github.com/lampsonlnguyen))
- **Platform:** [Q2 Pod](https://github.com/diamondbond/q2-pod) by DiamondBond
- **Inspiration:** Apple's iQuiz game for iPod
- **Library format reference:** [DiamondBond/q2-mixtape](https://github.com/DiamondBond/q2-mixtape)
- **Display handling reference:** Carbon-66's Q2-PSXEmu and SlayTheEarth's Pocket Boy (opaque alpha byte, page flipping)
- **Firmware font fallback:** inspired by Carbon-66/Q2-Hero `src/sysfont.c`
- **Fonts:** DejaVu Sans (Bitstream Vera / DejaVu license), rendered at build time by `tools/uifont.py`
- **Font engine:** [stb_truetype](https://github.com/nothings/stb) by Sean Barrett (public domain / MIT)
- **Database:** SQLite (public domain)
- **Music facts:** MusicBrainz and Wikidata (CC0)

QUIIZ is free software under the GNU GPL v3. The in-game **Settings > About** screen shows the version and these credits.

## Official trivia pack

The first-party starter pack is generated by `tools/official_trivia.py` from curated subjects and expected answers verified against current Wikidata CC0 claims. Publication requires at least ten questions in each of the seven categories, unique choices, valid SQLite and a matching SHA-256 checksum. The `official-pack.yml` workflow publishes the verified database, checksum and reviewable question JSON together. Larger automatically generated previews remain subject to separate review. Open Game Modes > Quiz Packs > Download official pack, then Use selected pack (Official slot). No network is required after installation.

## Original jingles and background music

Game sounds include opening, correct, wrong, timeout, countdown, streak, multiplayer handoff, results, perfect round and survival game-over cues. Settings > Background music independently enables a quiet original eight-second synthesized loop during non-audio questions (off by default, to preserve normal music playback). It pauses for countdowns and feedback, and never plays over identification clips. Both options persist locally. PCM is generated in native C without audio assets; firmware audio2 ownership and real-device latency still require validation.

Settings is on the home screen above Exit, not in Game Modes. About remains in Settings above Done. Back from About returns to Settings; Back or Done from Settings returns home.

## Built-in music trivia (works without a music library)

QUIIZ includes 262 original multiple-choice music trivia questions compiled into the native C binary (232 verified Wikidata structured facts plus 30 individually sourced cultural/history questions). No download, account, library, database setup or network is needed. Music Trivia mixes built-in questions and synced artist facts; Quick Play gives built-in music trivia a one-in-twenty (5%) selection opportunity when the preceding question was not Music Trivia. The ordinary Music History slot draws synced artist facts only, so built-in questions are not accidentally overrepresented. If other question sources are exhausted or unavailable, Quick Play falls back to the built-in bank to finish the round. Dedicated Music Trivia is unchanged. Practice, Survival and Multiplayer can select Music Trivia independently. New Daily Challenges use the built-in bank; older saved daily records retain their original category.

The initial bank spans ancient instruments and medieval music through the 2020s: composers, songs and albums, groups, artists, instruments, genres, music technology, awards and international music. Data provenance is retained in `data/music_bank.json` and `data/music_extra.json`. The repeatable online import `tools/build_music_bank.py` fetches Wikidata CC0 facts from curated entities, checks answer claims, excludes other known correct answers and publishes the C include and JSON. Normal builds never fetch music trivia. No lyrics, audio recordings or copied quiz wording are included.
