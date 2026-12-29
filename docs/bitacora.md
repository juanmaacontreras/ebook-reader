# Sessions to Bitácora, and back

Bitácora is the user's time tracker (repo `time-tracker`, its own Supabase). Since
2026-11-09 Atril's reading and listening sessions reach it on their own (phase 7 of the
ecosystem plan; the user chose "a book adds to its subject": the time of a resumidor book
counts as time of that subject's activity).

## Contract

Atril writes one row of Bitácora's `buckets` table, `<BITACORA_BUCKET>::atril`, and is its
only writer. Bitácora (app and web) only reads it and merges it with its own tested logic
(`AtrilImport` there, `docs/atril.md` in that repo). The two databases stay separate.

```json
{ "v": 1, "profile": "default",
  "books": [{ "id", "title", "author", "subject" }],
  "sessions": [{ "id", "bookId", "kind", "start" (ms), "seconds", "updatedAt" (ms) }] }
```

Sessions of the last 60 days with a book and some time; only the books they use; stable
order, so the same data gives the same JSON. Built by `supabase/functions/bitacora/logic.ts`
(tested in `logic_test.ts`, run by CI with Deno).

`books.subject` (schema.sql) is the subject a book belongs to, set by
`tts-worker/publish_book.py --subject`, which `resumidor/audiolibro/tools/a_atril.py` passes.

## The way back: books on paper

Since 2026-12-29 what he times by hand in Bitácora with a printed book is reading here too. The same function reads
Bitácora's own row (`<BITACORA_BUCKET>`; never writes it) and turns it into rows of `reading_sessions` with
`device_kind = 'paper'` (`onPaper` in `logic.ts`):

- Sessions of activities under the category "Libro", not deleted, of a minute or more, whose id doesn't begin with `atril-`
  (those went from here). Subjects are study, not a book: they stay there.
- The book is found by its name with Bitácora's own rule (`key`, as `AtrilImport.key` there). One that isn't in Atril keeps its name in
  `reading_sessions.title`.
- Time that Atril had already counted is taken off, and if it is half of the session or more, all of it is left out: he used
  to run the stopwatch while reading in the app.
- Deleted or changed there: here within the minute. It is left with 0 seconds, not deleted, or the devices wouldn't hear of it.
- They never go to Bitácora again: the inbox leaves `paper` out.

What is read of that row is written in `docs/atril.md` there ("El camino de vuelta"), and a test of theirs keeps those fields.

## Running

- Edge Function `bitacora`, deployed with `--no-verify-jwt`; it answers only a request
  carrying `x-cron-secret`. It works with the service role.
- pg_cron calls it every minute (`supabase/bitacora.sql`, job `atril-bitacora`); the
  secret it sends is in Vault (`bitacora_cron_secret`), never in the repo. A minute without news is four small reads: what it
  had seen of each side is in the table `bitacora_sync`. It writes only what changed.
- Bitácora's app and web listen to the inbox row while they are open: a session shows there within the minute, by itself. Until
  2026-12-29 it was up to 15 minutes, plus their next sync.
- Secrets (`supabase secrets set`): `BITACORA_URL`, `BITACORA_KEY` (its anon key),
  `BITACORA_BUCKET` (its USER_KEY), `BITACORA_PROFILE` (`default`), `ATRIL_USER` (the
  user's auth id), `BITACORA_CRON_SECRET`.
- Deploy: `SUPABASE_ACCESS_TOKEN=<short-lived PAT> npx supabase functions deploy bitacora
  --project-ref uxavtsscsgtcjxfmfwrp --use-api --no-verify-jwt`; the user revokes the
  token afterwards.
- Check: `select * from cron.job_run_details order by start_time desc limit 5;` and the
  function's logs; in Bitácora, the row `<USER_KEY>::atril`.
