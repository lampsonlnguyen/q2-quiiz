# Release readiness (M7.6)

A green native build is necessary, not sufficient for a stable release. Do not mark device tests passed without evidence.

## Automated gate

- [ ] Host checks and Native Q2 build pass on the exact release commit.
- [ ] Download the `quiiz-card-app` artifact, verify `sha256sum -c SHA256SUMS` and `unzip -t quiiz.zip`.
- [ ] Confirm the archive contains `.quiiz/` with the executable, manifest, license and icons. The CI verifier checks architecture, interpreter and package layout.
- [ ] Review changes and known limitations; preserve the corresponding GPL source at the release tag.

## Device gate

Record Q2 Pod version, build commit, card capacity/free space, output, date and tester. Mark each case pass/fail/not tested and attach logs where relevant.

| Case | Expected | Result |
| --- | --- | --- |
| Install / cold launch / exit | Appears in Games; returns to firmware | Not tested |
| No music database / no Wi-Fi | Offline trivia works with valid pack; helpful error otherwise | Not tested |
| Music library (including 50k tracks) | Correct questions; source DB unchanged | Not tested |
| Wheel, centre, back, timers, practice | Responsive controls and correct scoring | Not tested |
| Wired / Bluetooth / USB audio | Correct routing and volume; no lingering helper | Not tested |
| Cancel, error, exit during playback | Prior firmware playback state restored | Not tested |
| Album cover and multilingual titles | Readable text; no crashes on missing media | Not tested |
| Pack replacement / invalid pack / cancelled download | Prior valid pack retained on failure | Not tested |
| 100 consecutive rounds | No crash or progressive resource leak | Not tested |
| Profiling enabled and disabled | Record RAM, CPU, response, audible onset and matched battery runs | Not tested |
| Update / reinstall | Settings and scores preserved on update | Not tested |

Targets: <=24 MiB working app RAM, <100 ms UI response and <2 s audible clip onset (typical local file). `profile.log` reports separate peak RSS and launch latency, not simultaneous memory or audible onset. Measure these separately. Battery tests require matched device runs.

## Publication

After automated checks, a clearly labelled alpha may be prepared only with its unverified capabilities stated and no known broken audio restoration or library writes. Stable publication requires device gate completion. Upload `quiiz.zip` and `SHA256SUMS` from the exact tagged native build; include supported firmware, changes, installation steps and known limitations. No automatic stable publishing.

Current limitations: one entertainment pack at a time, movie/TV categories, no independent signature verification, incomplete multilingual coverage and unverified hardware audio restoration/performance. No device test results are asserted by this document.
