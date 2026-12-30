# Run, verify, the PC install and schema changes

> Moved verbatim from `CLAUDE.md` on 2026-11-04. The index that says when to read this file is `CLAUDE.md`.

## How to run / verify

- Session tools go in the scratchpad: Node (nodejs.org tarball), Playwright +
  Chromium (`uv venv`, `PLAYWRIGHT_BROWSERS_PATH`). Nothing global.
- `cd client && npm ci && npm test && npm run typecheck && npm run build`.
- `npm run dev`, then `http://localhost:5173/?demo` runs the app locally with
  no account and no sync (local only) — used for screenshots.
- **Screenshots**: `python tools/screenshots.py OUT_DIR` with Playwright, while
  `npm run dev` runs. Phone 400×860 and tablet 1280×800, light and dark.
  `--variant NAME` passes `?variant=NAME` for design proposals.
- Worker: `cd tts-worker && uv sync && uv run compare_voices.py` (GPU PC only;
  cloud sessions have no GPU and may not reach Hugging Face).
  `python -m unittest discover -s tests` runs anywhere (stdlib only).
- Android/desktop builds: CI. Locally only if needed, with SDK/Rust in the
  scratchpad.
- The Kobo's interface: `kobo/README.md` (build, tests, versions, install, remove) and `kobo/lab/README.md` (a simulated Kobo
  on the PC, also as a window for the user to try a change with the mouse before it is published).

## The user's Arch PC (installed 2026-10-21)

- Desktop app: `~/.local/opt/atril/Atril.AppImage` (writable, so Tauri's updater
  can replace it), launcher `~/.local/share/applications/atril.desktop`
  (`./run.sh --service` writes it, with the repo's icon). Renders fine on the
  NVIDIA GTX 1650 under Hyprland (checked with a screenshot).
- Worker: systemd user service `atril-tts` (`./run.sh --service`), linked to the
  user's account (`tts-worker/.session.json`). Logs: `journalctl --user -u atril-tts`.
  It never starts at login (User decisions, 2026-12-24): the launcher above, which
  `run.sh --service` writes, starts it with the app, and it leaves two minutes after
  the app is closed with nothing left to narrate. Off by hand:
  `systemctl --user stop atril-tts`.
- Signing-key backup: `~/.config/atril/signing/`.

## The functions

GitHub deploys them (`build.yml`, job `functions`): on `main`, those that changed since the tag `functions`, after the tests and before the
Kobo's interface. The token is the secret `SUPABASE_ACCESS_TOKEN` of the environment `supabase`, which only `main` can use; Juanma asked for it
on 2026-12-30, so as not to give one each time. **It expires on 2027-01-05** (it is in his agenda; the Management API doesn't tell the date, the page
does). Then the job fails and says so. To renew it: Account → Access Tokens → "Generate new token", limited to the project `atril`, for a year;
`gh secret set SUPABASE_ACCESS_TOKEN --env supabase` (it reads the value from its input: never in a command), run the workflow again, and change the
date here and in the agenda. What permissions such a token needs isn't known yet: the first one reaches the whole account.

A change of `schema.sql` is still applied by hand, before merging what needs it.

## Applying schema changes

`supabase/schema.sql` is idempotent: run the whole file again. It needs either
the SQL Editor of the Supabase dashboard (the user would have to paste it) or
a Management API personal access token
(`POST https://api.supabase.com/v1/projects/<ref>/database/query`). Ask the user
for a short-lived token ("Create legacy token" in Account → Access Tokens) and
tell them to revoke it afterwards; never store it in the repo. To test against
the real backend, temporarily add a test email to `allowed_emails`, then delete
that user (`delete from auth.users where email=...`), its Storage files and the
allow-list entry.
