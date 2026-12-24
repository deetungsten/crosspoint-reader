# Kobo Sync implementation result

Status: implemented, host-tested, and compiled for the `default` (X4/X3,
ESP32-C3), `picco`, and flag-off `slim` targets. Physical-device checks remain
the human owner's responsibility.

## What is built

### `lib/KoboSync/`

- `KoboCredentialStore` — persisted endpoint, per-user auth token (obfuscated
  with the device MAC, same scheme as the KOReader store), generated device id,
  login cookie jar, last sync token, last sync time, sync behavior, sync-on-open,
  auto-download, and the deferred close-time upload slot. Pasting calibre-web's
  full `api_endpoint` (`.../kobo/<token>`) splits the token out automatically.
  Clearing the catalog's sync token/cookie does not discard a queued position;
  credential identity changes clear the queue explicitly.
- `KoboSyncClient` — incremental catalog sync with `x-kobo-synctoken` replay
  and `x-kobo-sync: continue` paging, metadata/download-link fetch, reading-state
  get/put (`/v1/library/<uuid>/state`), and Kobo device-identification headers.
  `Set-Cookie` is captured and replayed on later requests (including downloads).
  A close-time position queued by the reader is flushed by pre-sleep sync and
  after a successful catalog sync. Requests accept a short per-request timeout
  and total sync budget for the shelf's best-effort background refresh.
- `KoboFeedParser` — streaming SAX parser over the bounded
  `StreamingJsonParser`; it keeps one fixed `FeedEntry` and emits entries as
  objects close, so a first sync of thousands of books never buffers the feed.
  It handles calibre-web's `NewEntitlement` / `ChangedEntitlement` /
  `ChangedReadingState` / `NewTag` / `ChangedTag` wrappers and emits every tag
  item without a fixed item cap.
- `KoboCatalog` — SD-backed fixed-record catalog (`catalog.bin`), a sorted
  offset map (`catalog.map`) for O(log n) lookup up to 256 books, and
  `links/<hash>` files that map a local EPUB path to its Kobo `ContentKey.Id`.
  The map rebuild uses a bounded 256-entry scratch array; larger catalogs are
  marked "linear lookup" in the map header and keep working without a
  library-sized allocation. An unsorted-tail marker in the map header makes a
  crash before `finishSync()` rebuild instead of binary-searching stale order.
  Tags for books delivered on later feed pages are held in hidden fixed-size
  stub rows and reconciled when the entitlement arrives.
- `KoboSyncToken` — base64 JSON token round-trip with the six calibre-web
  timestamps, plus verbatim replay of official-store dotted tokens.
- `KoboSyncTime` — ISO-8601 UTC parsing for feed timestamps.
- `KoboPreSleepSync.h` — pure pre-sleep trigger, endpoint parsing, and wrap-safe
  probe budget/attempt policy.

### UI and integration

- Home uses the fixed Kobo layout when the feature is built and credentials are
  configured: Kobo Library, Kobo Sync, Browse Files, Library, Settings.
- `Settings → Connectivity → Kobo Sync`:
  `src/activities/settings/KoboSyncSettingsActivity.*` — server URL, auth
  token, Sync Now, Ask/Smart behavior, Sync on Open, auto-download, Browse Kobo
  Shelf, and Clear Credentials. There is no Test Connection row.
- `src/activities/settings/KoboSyncActionActivity.*` — owns the Wi-Fi
  connect/teardown and runs the blocking sync behind a painted status screen.
  With auto-download enabled it hands off to the shelf when new rows arrived or
  catalog rows are still missing.
- `src/activities/library/KoboShelfActivity.*` — lists the synced books with
  title/author, `*` new marker, downloaded marker, and shelf name. The list is
  paged in 48-row pages with a **Next Page** row. Opening the shelf paints the
  SD catalog first, never prompts for Wi-Fi, and runs a bounded best-effort
  refresh when a connection already exists. Downloads use `HttpDownloader` with
  the captured cookie and record the book-id ↔ local-path mapping; collisions
  get unique content-id suffixes instead of overwriting. Selecting a downloaded
  row opens it.
- `src/activities/reader/KoboStatusSyncActivity.*` — fetches the reading state,
  compares whole-book percentages, applies the further position in Smart mode,
  uploads the local one when it is ahead, and shows the Ask Every Time choice
  through the themed option popup. Back/tap-outside dismissal returns to the
  reader instead of leaving a dead screen.
- Reader hooks in `src/activities/reader/EpubReaderActivity.cpp`:
  - `Sync Progress` uses the Kobo position when the book has a content-id link.
  - `Sync on Open` can run the fetch when a mapped book opens.
  - Closing a mapped book queues its position; the next Kobo network action
    uploads it without blocking the reader exit path on TLS.
  - A book on its last laid-out page reports 100% / Finished.
  - Moving a finished book to `/Read` moves bookmarks and updates the Kobo path
    link and catalog local path.
- `src/main.cpp` loads the Kobo store at boot and runs the timeout-only
  pre-sleep sync before WiFi teardown. Manual sleep is never delayed, and the
  probe bounds each DNS/TCP operation below the task watchdog period.
- Web API: `/api/kobo` GET/POST is flag-gated and never returns the auth token.
  `/.crosspoint/kobo.json` is a protected path.

### Feature gating

`CROSSPOINT_KOBO_SYNC` defaults to `0` in `lib/KoboSync/KoboSyncConfig.h`.
`platformio.ini` enables it for `default`, `gh_release`, `gh_release_rc`,
`x4c*`, `x4pro*`, and `picco*`. All new UI sources and headers are wrapped in
the flag, so other targets compile empty translation units. A `slim` build with
the flag off links successfully and its ELF contains no Kobo symbols.

## What works

- Endpoint + token setup, including pasting the full calibre-web
  `api_endpoint`.
- Incremental catalog sync with sync-token persistence and `x-kobo-sync:
  continue` paging, parsed as a stream.
- Offline/instant shelf browsing from the SD catalog, bounded best-effort
  refresh, and auto-download of missing books with progress, cancel, and resume.
- Shelf membership for tags that reference books delivered on later pages.
- Reading-state fetch/apply/upload with SMART and ASK flows, manual
  **Sync Progress**, optional **Sync on Open**, and deferred close-time upload.
- Timeout-only pre-sleep sync with a bounded reachability probe and button
  cancellation; manual sleep is unchanged.
- Build gating: the feature is compiled out of flag-off targets.

## Limitations

- No physical-device test is included in automated checks. Wi-Fi/TLS behavior,
  calibre-web cookie handling, X4 ADC-ladder cancellation, and the reader
  progress mapping still need a real X4/Picco check against a live calibre-web
  instance.
- Only the calibre-web feed shape is parsed; the official Kobo store proxy
  entries are not a target.
- Shelves are read-only and best-effort: membership is additive and deleting a
  shelf (`DeletedTag`) is not reflected until the catalog is cleared and synced
  again. Tag stubs for books that never appear in the feed stay hidden in the
  catalog.
- Covers are not displayed.
- The catalog map is sorted in a bounded 256-entry buffer. Larger libraries
  keep working through linear SD lookups, which makes incremental sync slower
  but does not lose data.
- Only the most recently closed book's position is queued in
  `/.crosspoint/kobo.json`; closing several books before the next network
  action keeps only the last one.
- There is no background/periodic sync. Each sync run follows at most 20 feed
  pages (about 2,000 entries); a larger first sync needs another **Sync Now**.
- HTTPS uses the firmware's insecure client path; a LAN calibre-web over plain
  HTTP is the intended setup.
- Host coverage includes token/feed parsing, catalog merge/link behavior,
  download planning/classification, pre-sleep policy, chapter progress helpers,
  and URL redaction. Activities, TLS/HTTP paging, and SD writes in the reader
  are verified by firmware builds and source-path checks rather than host tests.

## Scope note

`SCOPE.md` lists new external network connectors as temporarily closed. This
connector is delivered opt-in behind `CROSSPOINT_KOBO_SYNC` to keep non-enabled
builds unchanged. The human owner should decide whether it belongs in the
shared firmware or a downstream fork before merging.
