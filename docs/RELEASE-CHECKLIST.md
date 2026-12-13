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

Current limitations: one active pack at a time (five slots), expanded trivia content not yet published, no independent signature verification, incomplete multilingual input and unverified hardware audio restoration/performance. No device test results are asserted by this document.

## Automated alpha publication (M10.1)

Once the release candidate is reviewed and both CI workflows pass on main, create an explicit version tag on the reviewed commit. Example for the initial alpha (choose a version that is not already used):

```sh
git checkout main
git pull --ff-only
git tag -a v0.1.0-alpha.1 -m "Quiiz initial alpha"
git push origin v0.1.0-alpha.1
```

The tag triggers Native Q2 build, which runs host tests and validates the MIPS card archive. The separate publication job runs only for alpha tags matching vMAJOR.MINOR.PATCH-alpha.N, requires the tagged commit to be an ancestor of main, downloads the exact workflow artifact, checks its SHA-256 and package layout, and creates a prerelease with quiiz.zip and SHA256SUMS. Existing releases are never overwritten. Publication has repository write permission only in the tag-gated job. Ordinary pushes and PRs do not publish, and stable tags do not automatically publish. If publication fails, inspect the run and any existing release before retrying; do not replace a released asset silently.

Instead of pushing a tag, set `VERSION` on main to the new version (for example `0.2.0-beta.1`). When the Native Q2 build on main passes and no release exists for that version, CI creates the tag on that commit and publishes it with the same checks. A VERSION that is already released does nothing.

Beta tags (vMAJOR.MINOR.PATCH-beta.N) go through the same checks and publish as a full release marked latest, titled with (Beta), so Q2 Pod's App Store offers them as normal updates.

This is an explicit opt-in publication operation, not a hardware certification. Review the device checklist and known limitations before tagging. Official trivia packs are published separately.

## Official v1.0.0 publication exception

The maintainer explicitly requested official v1.0.0 publication. The native workflow permits this specific version after its automated checks; all device checklist results remain Not tested unless evidence is recorded. This is not hardware certification and does not waive the device gate for future stable versions. The release notes disclose the incomplete device validation.
