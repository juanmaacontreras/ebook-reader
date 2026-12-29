# A simulated Kobo

Kobo's own program (Nickel, firmware 4.46.23852 of the Clara BW), running on this PC with our interface inside, a pretend Wi-Fi
and a pretend Atril: the real function, over a database in memory. No root, no network, no account. A change of `kobo/` or of
`supabase/functions/kobo` is tried here before it reaches the device.

```bash
kobo/lab/setup.sh                       # once: 2 GB into ~/.cache/atril-kobo ($ATRIL_LAB), nothing in the system. Delete the folder when done
python kobo/lab/kobo.py build           # the add-on, after a change
python kobo/lab/kobo.py new a           # a Kobo with two books, on its shelf in some 10 s
python kobo/lab/kobo.py do a out.png = "tap 408 280" +6 = "tap 1000 800" +1 =       # three pictures side by side
python kobo/lab/kobo.py log a           # what the add-on said, and what it asked Atril for
python kobo/lab/kobo.py stop a
python kobo/lab/kobo.py eink a out.png "open: tap 150 285; +3" "page: tap 1000 800; +1"       # how many times each act makes the e-ink blink
python kobo/lab/kobo.py tests           # the C++ tests, on the Kobo's own Qt
python kobo/lab/nickel.py find WORDS    # inside Kobo's program: its functions, what each calls (`calls`), who calls it (`who`)
python kobo/lab/window.py               # the same in a window, for the user to try it with the mouse (PySide6)
```

Several at a time, each by its letter, share nothing. It needs bubblewrap, dbus, iproute2, sqlite, python-dbus, python-gobject,
and unprivileged user namespaces with `binfmt_misc` (Linux 6.7 or newer).

## Steps

| Step | What it does |
|---|---|
| `=` | a picture, beside the others |
| `+N` | wait N seconds |
| `tap X Y`, `hold X Y`, `swipe X Y X2 Y2`, `drag …`, `pinch X Y FROM TO` | the finger, in the panel's pixels (1072 × 1448); `drag` waits at the end |
| `power` | the button: sleeps, wakes |
| `type WORDS`, `key WORDS` | on our keyboard: the search one, the one of the networks |
| `wifi off`, `wifi on`, `wifi drop` | out of range, back, gone for a moment. Kobo also turns its antenna off by itself, as the real one |
| `cable plug add`, `cable ac add`, `cable plug remove` | a PC, a charger, nothing |
| `place {"book":"luz","section":2,"sentence":9}` | read on the phone (`"ago"`: seconds) |
| `mark {"book":"luz","section":1,"sentence":3}`, `unmark {"id":…}` | highlighted on the phone (`"words"`: only those of the sentence), and taken away |
| `book {"book":NAME}`, `status {"book":…,"status":"to_read"}`, `name {"book":…,"title":…,"author":…}`, `word {"book":…,"text":…}` | a book added, its state or its name changed, a word kept |
| `touch {"book":"luz"}` | Kobo's own cloud says that the marks of that book changed. What it is sent is in the log (`cloud.ts`) |
| `slow {"ms":3000}`, `down {"down":true}` | Atril answers late, or not at all |
| `probe WHAT` | looks inside Nickel, or calls one of its functions: the list is at the top of `probe.cc` |

`kobo.py new ID KEY=VALUE…` takes what `atril.ts` reads: `WORDS`, `HISTORY=1` (weeks of reading, for the summary), `PACKAGE=FOLDER` (a
new version: its `kobo.json` and `KoboRoot.tgz`), `OLD=1` (a function that doesn't know the interface); and `STOCK=1`, Kobo's own.

To rehearse an update: raise `../VERSION`, build, put its `KoboRoot.tgz` and `kobo.json` in a folder; build the version before; `new a
PACKAGE=folder`, touch "Actualizar", and when it has asked to restart, `start a PACKAGE=folder`.

## Other books

`books/` has two of our own (`mkbook.py` makes `luz`). Any other EPUB goes through the app's own converter into `$ATRIL_LAB/books/NAME`,
never into this repo, and then `BOOKS=luz,NAME`:

```bash
echo '{"epub":"/path/book.epub","out":"/home/…/.cache/atril-kobo/books/NAME"}' > job.json
cd client && ATRIL_JOB=$PWD/../job.json node node_modules/vitest/vitest.mjs run --config tools/vitest.config.ts
```

## What it can't tell

E-ink (its ghosts, and its time: each update waits for the one before, so count them with `eink`), the battery, the real speed (it is a faster processor), the light and the cable's storage.

## Whose is what

The firmware, its dictionary and the toolchain come from their owners each time and stay out of the repo. `inside/shim.c` and
`inside/init.sh` come from [NickelInkSync](https://github.com/dkuester/NickelInkSync) (MIT: `inside/LICENSE`).
