# Structure

> Moved verbatim from `CLAUDE.md` on 2026-11-04. The index that says when to read this file is `CLAUDE.md`.

## Structure

```
client/                   the app: one web codebase (TypeScript + Vite, no framework)
  src/main.ts             boot: auth gate, hash router (#/ library, #/book/<id> reader), sync triggers
  src/strings.ts          ALL UI copy (Spanish)
  src/config.ts           Supabase URL + publishable key, GitHub repo for updates
  src/settings.ts         per-device prefs (theme, font, size...), not synced
  src/styles/tokens.css   design tokens (written by `estilo sync`, ~/projects/estilo) — see "Design"
  src/styles/app.css      components
  src/ui/                 dom.ts (h() builder), icons.ts (own SVG set), dialog.ts (sheets, toast, segmented)
  src/data/
    types.ts              row shapes: contract with supabase/schema.sql and tts-worker
    db.ts                 IndexedDB (offline-first local database + blob store)
    sync.ts               pull/push with Supabase + Realtime (see "Sync")
    store.ts              app operations (status, positions, highlights, narration requests)
    sessions.ts           reading sessions (time + words read/listened per device) for stats
    stats.ts              numbers for the Resumen screen, computed from the synced sessions
    places.ts             reading places compared (who is ahead, who was left behind) — see "Who moves the shared place"
    files.ts              remote file provider (Supabase Storage; Google Drive later) + local blobs
    kepubs.ts             builds missing KEPUBs in the background after a sync
  src/book/
    sentences.ts          sentence segmentation — shared by import (manifest) and reader (highlight/tap)
    manifest.ts           builds the per-book sentence manifest (CFI + text per sentence)
    importer.ts           EPUB import: hash, metadata, cover, manifest, local save → sync uploads
    search.ts             search inside a book over its manifest (no case or accents), with the CFI to jump to
    remap.ts              a replaced book: place and highlights moved to the same text in the new version
    kepub.ts              the book as a Kobo reads it: manifest sentences wrapped in koboSpans (see "Kobo")
    pages.ts              book pages estimated from text length ("45 de 353") + the chapter heading
    bookStyles.ts         CSS injected into the book (light/sepia/dark reading themes, fonts, spacing)
  src/audio/
    controller.ts         narration of the open book: chapters, downloads, playlist, time→sentence
    engine.ts             playback backend interface
    webEngine.ts          <audio> + Media Session (desktop/browser)
    nativeEngine.ts       bridge to the Android plugin (NarrationPlayer)
    cache.ts              this device's audio copy (files on Android, IndexedDB elsewhere)
    voices.ts             fallback voice list
  src/screens/            auth, library, reader, player, toc, search, highlights, narration, readingSettings, settings,
                          audios (#/audios), stats (#/stats, "Resumen")
  src/platform/           platform detection, UI theme + system bars, self-updater, keepAwake
  android/                Capacitor Android project (committed). Own native code in
                          app/src/main/java/com/atril/reader/: PlaybackService (Media3),
                          NarrationPlayerPlugin, AppUpdatePlugin, ScreenPlugin, MainActivity
  src-tauri/              Tauri desktop shell (updater + process plugins only)
  tests/                  vitest (jsdom): segmentation, CFI round trip, manifest of the sample EPUB, sessions, places
  tests/fixtures/muestra.epub   small Spanish EPUB (regenerate: tests/make_sample_epub.py)
  tests/fixtures/muestra-corregida.epub   the same with a paragraph added to chapter 1 (remap tests)
  tools/analyze.tool.ts   headless import half of publish_book.py (run by it, in the tests' jsdom)
tts-worker/               narration worker for the PC (Python 3.12, uv)
  worker/main.py          the loop (heartbeat, sweep finished books, pick chapter, generate, upload)
  worker/narrate.py       chapter → audio + sentence timings (chunk cache, QC retries)
  worker/text.py          cleanup, long-sentence splitting, chunk grouping (stdlib only, tested in CI)
  worker/asr.py           faster-whisper round trip: QC + sentence starts inside a chunk
  worker/qc.py            what counts as a clean chunk: words, sound that is no word, extras, repeats
  worker/align.py         manifest sentences ↔ Whisper words of an external narration (stdlib, tested in CI)
  human_voices.py         build the default Spanish reference clips from OpenSLR 61 (human speakers)
  import_audio.py         attach audio made elsewhere (resumidor's XTTS mp3s) to a book: transcribe, align, upload
  publish_book.py         add an EPUB without the app, or replace a book's EPUB keeping place and highlights
  worker/audio.py         trimming, pauses, Ogg Opus 32 kbps mono (PyAV)
  worker/engines/         kokoro_engine.py, chatterbox_engine.py (+ registry in __init__.py)
  worker/supa.py          Supabase Auth/PostgREST/Storage client (signs in as the user)
  compare_voices.py       renders the same passages with every candidate voice
  run.sh / run.bat        one-step install + run (Linux / Windows), optional autostart
kobo/                     Atril's own interface inside the Kobo: an add-on for its program (C++11, Qt 5.2) — see docs/kobo-interface.md
  src/main.cc             the door into Nickel: which of its calls are changed, the guard against bad starts
  src/nickel/             Nickel's functions by name, its signals, letters, networks, crash notes: the only part that depends on the firmware
  src/ui/                 the screens over a Canvas, texts (strings.h, all the copy), icons (tools/icons.py, from estilo); knows no Nickel
  src/app/                what the screens do: shelf, book, bar, words, marks, search, settings, summary, sleep and cable (alone.cc)
  src/atril/              the exchange with Atril (talk), the page's timing (pace), the summary's sums (count): plain, tested without a Kobo
  gallery/                draws every screen with samples, to compare with the approved drawings
  test/                   test.cc and talk.json, the sample of the exchange that the function's tests read too
  lab/                    the simulated Kobo: the real program on a PC, a pretend Atril, and a window to try it with the mouse
  VERSION                 number and what is new, as the Kobo shows it; NickelHook/ = pgaskin's hook library
supabase/schema.sql       full schema, idempotent (tables, RLS, triggers, buckets, Realtime)
supabase/functions/kobo/  Edge Function: Atril as a Kobo's store (index.ts I/O, logic.ts pure + logic_test.ts); addon.ts = our
                          interface's half; fake.ts = a database in memory for index_test.ts and the simulated Kobo
supabase/kobo.sql         pg_cron job that keeps the Kobo function warm (one call a minute)
supabase/functions/bitacora/  Edge Function: sessions to Bitácora and paper ones back, every minute (index.ts I/O, logic.ts pure + logic_test.ts); cron in supabase/bitacora.sql
tools/screenshots.py      renders the real app in headless Chromium (design proposals)
tools/kobo_e2e.py         Kobo sync end to end against the real backend (temporary account, cleaned up)
tools/sync_e2e.py         device-to-device sync timing and rules (two headless devices + a simulated Kobo), real backend
tools/e2e_common.py       shared by both: temporary account, HTTP/SQL helpers, signing the app in
.github/workflows/        build.yml (tests always; APK + AppImage + NSIS → release v<N>, the Kobo's package → release `kobo`: only what changed), keepalive.yml
```
