# Native synchronization transport (M4.2a)

The native HTTPS transport is implemented in src/platform/net.c, using the stock libcurl ABI confirmed in DiamondBond/q2-mixtape src/net.c. It accepts only an individual artist name, escapes the Lucene phrase and URL, limits responses to 512 KiB, verifies TLS certificates and hostnames using /etc/scrobble-ca.pem, checks HTTP status, and provides a cancellation callback. It does not bypass certificate date checks. It is compiled by host checks but is not yet linked into the device app or invoked by the menu.

Next: integrate an opt-in worker, strict JSON response parser and SQLite writes compatible with the desktop cache. Enforce at least 1.1 seconds between requests, stop on HTTP 429/503 (or honor Retry-After), expose progress and Back cancellation. Link firmware libcurl.so.4 from rootfs, and confirm smart Wi-Fi behavior for fullscreen games before changing q2app wifi=0. No automatic networking is enabled in this commit.

## M4.2b: parser and cache worker
Native parser and cache worker now exist. The worker handles batches of 25 artists, checks the 30-day cache, waits 1.1 seconds before each request, stops on transport or HTTP errors, commits each completed lookup atomically, and supports cancellation/progress callbacks. The parser rejects incomplete searches and ambiguous exact names. It is conservative and uses bytewise/ASCII case-insensitive matching rather than Unicode case folding. Host tests cover parser cases; native menu, Wi-Fi and linking still remain. No automatic networking enabled.

## M4.2c: native UI and linking
The menu now has explicit consent, an asynchronous pthread worker, checked-artist count, cancellation and completion/error screens. The device build links the stock libcurl. Wi-Fi must already be connected; firmware addon_running does not explicitly hold Wi-Fi for fullscreen games. No automatic Wi-Fi switching or background networking is attempted. Device linker and Wi-Fi behavior remain to be tested. Cancellation waits for the curl callback or timeout, so shutdown may not be instantaneous.
