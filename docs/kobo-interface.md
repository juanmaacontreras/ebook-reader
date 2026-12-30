# Our own interface inside the Kobo

An add-on (`kobo/`) that Kobo's own program, Nickel, loads through NickelHook and that draws Atril's screens over it.
The page itself, the battery, the light and the Wi-Fi hardware stay Kobo's. Build, test, install and remove:
`kobo/README.md`. The link's other half and Kobo's own sync: `docs/kobo.md`.

**State (2026-12-28)**: version 1 was installed on his Kobo by cable that day and works: it starts, talks to Atril, and the 167
highlights that were on it are in Atril at the same letters. Version 2 (one place and the same highlights on every device) is
the first one that reaches it by itself. Every screen was tried in a simulated Kobo, also with a copy of his library; what
only the device can tell is listed at the end.

## The screens, and what each one promised

The numbers are the ones of the design sheets he approved; the code's comments use them.

| Screen | What it does |
|---|---|
| 1 shelf | the book being read, with what is left of it; a tap on a cover opens it where he left it, here or on the phone |
| 2 more books | a second page only when they don't fit |
| 3 hold a cover | changes its state, also in Atril |
| 4 page | clean: no icons |
| 5-7 bar | chapter, minutes left at his pace, light; after a jump, one touch returns; index with minutes per chapter |
| 8 letters | typeface, size, margins, spacing in one list; the page behind changes at once |
| 9 finished? | asked once per book, at its last page |
| 10-12 word, phrase | meaning, and "Guardar" (blue in Atril) or "Resaltar" (green); those of the phone and the PC are on the page too; taking one away works from any side |
| 13-15 note, link, picture | the note over the page; a way back after a link; the picture full screen, two fingers enlarge it |
| 16-18 search | without accents or case; past where he read, only the chapters; arrows between results |
| 19-20 place from another device | on opening the book or waking he is on the same sentence; "Volver" undoes it, and makes that page everyone's; if he is already reading, it is only offered |
| 21 new books | the ones added in Atril appear by themselves |
| 22 asleep (variant C) | a word he kept with its meaning, another one each time; the book's cover while there are none |
| 23-25 settings, networks, key | touching "Atril" syncs now; the key is readable while it is typed |
| 26-28 notices | new version; battery, once, at 10 %; cable: charges while he reads, and lends the files only if asked |
| 29 start over? | for a finished book |
| 30 Kobo's interface | the way back, at the end of the settings; "Atril" in Kobo's "Más" returns |
| 31-33 | empty library; off; no battery |
| 35 summary (option A, 2026-12-29) | today, how fast he reads now beside the usual (version 9), the last sitting, the week by days, the book being read (time so far, time left) and how many were finished this year; also without Wi-Fi |

Left out on purpose: Kobo's store, bookmarks, collections, Wikipedia, browser, PIN, rotation, pinching the letters.
For later: 34 (touching a name tells who that is, up to where he read).

## Rules

- He wants to use this one and forget Kobo's (2026-12-28). No screen or dialog of Kobo's shows by itself: each has ours,
  or is settled in silence. Hidden, not removed: the same program lays out the page. The way back always stays.
- **This design is its own.** It shares colours, icons and words with the app, but not code: a change in the app does not
  reach the Kobo by itself, nor the other way. When he asks for a visual change, ask or say in which of the two.
- Kobo's database is only read (`library::ask`); states and highlights change through Nickel's own functions.
- Nothing runs while he reads. The add-on asks for the Wi-Fi in one case only (version 2): he closed the book or put the Kobo
  to sleep, something isn't in Atril yet, and 2 s later Kobo hasn't turned it on itself (it does when the place changed). Only
  if he has the Wi-Fi on in the settings; asleep, it goes off again 4 s after the answer, without Kobo's two minutes.
- What Atril was told and couldn't take (`refused`) goes with the next request, but is never a reason for one.
- It must keep working with a server function that doesn't know its paths, and without any.
- Never cover Nickel's first-time setup (`N3PostFTEWorkflowManager::isWorkflowCompleted`).
- Never let Kobo's program go to 6.x (Qt 6): the add-on would not load. Its own updates are not looked for while ours is on.
- A visual or behaviour change raises `kobo/VERSION` (number, and what is new in a few words that he will read).

## How it is put together

- **One file**, `/usr/local/Kobo/imageformats/libatril.so`, which Nickel loads as a plugin for pictures. NickelHook changes
  the calls listed in `src/main.cc` (only calls that go through libnickel's jump table can be taken); each is optional, so
  one that is missing loses one feature. If `nickel::lookUp()` misses something needed, Kobo's interface stays.
- **When it goes wrong**: killed in its first 3 s, NickelHook leaves the file as `libatril.so.failsafe` and the next start is
  Kobo's. Three starts that don't last a minute (`starts`): Kobo's interface, until "Atril" in its "Más". A crash is
  written to `crash` (`src/nickel/crash.cc`).
- **Its folder**, `/mnt/onboard/.adds/atril/`: `atril.json` (what it remembers), `stock` (Kobo's interface was asked for),
  `uninstall` (take it out), `starts`, `crash`, `log` (only if the file exists: made by hand to look into something).
- **Drawing**: `ui/` knows nothing of Nickel. Screens are functions over a `Canvas` in design units (536 × 724, two pixels
  each); `Panel` shows one, compares it with what was there and gives e-ink only the parts that changed.
- **Under the finger** (version 7): a frame around what is touched, at once (`Panel::press`), in plain black or white because that is
  what e-ink draws quickly (`WA_KoboEpdWfModeDirect`, waveform 1, DU), in one update: before each one Kobo's screen waits for the
  one before to leave (`KoboScreenMTK::doBlit`), so version 7, which sent its four sides apart, was slow at every touch. Each `Canvas::tap` says the shape it
  goes around: for a book, its cover, also in the card. It goes with the next drawing, or when the finger leaves without doing anything.
- **A book opens at once** (version 7): on closing it, or sleeping in it, its page is kept as a picture (`lastpage.cc`, `.adds/atril/pages`,
  the last 6 books, some 100 KB each). Touched, the picture shows while Kobo loads the real page under it (`where == PAGE`); then one takes
  the other's place without a blink. Fingers meanwhile are kept and given to Kobo (`nickel::touch`). No picture, and the shelf waits as
  before, if Kobo's database or Atril says that it goes on elsewhere, if it is finished, or if the theme or the letters changed.
- **Signals** are heard without moc (`nickel::listen`). Some come from Nickel's other threads: they are heard a moment later
  in the one that draws, without arguments. Anything started in them directly (a timer) never fires.
- **Words**: positions are Atril's KEPUB `koboSpan` ids, `kobo.<sentence>.<piece>`; `words.cc` reads the chapter's text from the
  file for search, pace and marks.

## What it says to Atril

One request, `POST <api_endpoint>/atril`, answered by `supabase/functions/kobo/addon.ts` (what, without I/O) and `talk()` in
`index.ts`; the sample both sides are tested with is `kobo/test/talk.json`. With the Wi-Fi on: on starting, when it connects, on
waking, on entering a book, on leaving it or going to sleep with something to say, after a mark (3 s), on "Volver", on "Atril"
in the settings and on opening the summary. One at a time; without news, not twice in 5 s.

| Goes up | Comes back |
|---|---|
| `places`: where each book was left here (`book`, `file`, `n` = sentence, `when`), and `seen`: the newest place of another device it knew of then | `places`: where each book goes on, by which device (`by`) and when (`at`) |
| `marks`, `gone`: what he marked and took away, once | `marks`: those made elsewhere (`from`, `to` = paths of the chapter, and the words), or `gone` |
| `since`: up to where places and marks were told; `fresh`: books whose marks it never had | `since`, to send back as it is; `known`: the fresh ones that are complete; `more`: ask again now |
| `read`: words and seconds of the pages he timed | `pace`: his words per minute, by language |
| `words`: once a day | the words kept on every device, for 22 |
| `zone`: the clock, when the summary is wanted (on its screen, or once an hour) | `summary` |
| `states`: "Por leer", "Leyendo" or "Terminado" chosen by hand here, and when; `since.states` | `states`: the books whose state changed elsewhere |
| `version` | `library`: changes when Kobo's sync has something to bring; `update`: a newer version |
| | `done`: ids (for places, the book's) that need not be sent again, also of what isn't Atril's |

Version 1 sent `book`, `here`, `seen` and got one `place`; without `places` in the request the answer is still that one.

- **Place**: one for every device, the last one read, by the apps' own rule (`counts`; `docs/architecture.md`): reading on behind a
  newer place it hasn't heard of takes nobody back, and it is told that place instead. Knowing it (`seen`), any page counts:
  that is what "Volver" is. Kobo's own reports go on (`docs/kobo.md`) and often say the same a moment before.
  - It goes there by itself only while nothing was read since the book was opened or the Kobo woke; else one line offers it,
    once. The shelf stays over the book until its page is ready, or its picture ("A book opens at once"). An answer that comes later takes the page there then.
- **State**: a finished book stays finished wherever it is opened or left, and where it was left isn't kept: Kobo's program keeps no
  place of a book in that state, and `updateReadingStatus()`, which would take it for one being read, is stopped (`readStatus` in
  `main.cc`). Only by hand it changes: held on the shelf, at the end of the book, or in Atril. The last one chosen is every device's.
  Kobo's own reports can't do it alone: the server can't tell a choice from the echo of what Atril had said (`statusChange`), and
  Kobo doesn't take "being read" from a server for a book it has finished (`heardStates` does it).
  Kobo would ask "finished?" of any book closed past its 90 %, while its view is already gone: it is stopped (`askFinished`), and
  `App::ended` asks instead: once when there are no more pages, once if it is closed past the 97 % before that.
- **Marks up** carry both ends as paths of the chapter, plus where their sentences begin: if both sides count letters alike the
  highlight is exact, else it is the whole sentences. One word goes blue, a phrase green. Rows are only added: what was changed
  or deleted in Atril since stays so. The first time, every highlight already made on the Kobo in Atril's books goes up.
- **Marks down** are written by Nickel's own `BookmarkManager` (never in its database), 4 every 60 ms, the open book's first.
  `Words::stretch` finds the letters: by their place while it holds the same words, else the nearest place that does, else the
  mark is left out and the log counts it. Same letters marked on both sides: Atril's stays. `since` and `known` are kept at the
  end, so a Kobo switched off halfway asks again. Taken away in Kobo's list by anything but this interface: not told to Atril.
- **Pace**: pages timed one by one (`src/atril/pace.h`), as rows of `reading_sessions` with a pace and no time of their own; the time
  keeps coming from Kobo's reports. Where there are timed pages, the app no longer works out a speed from those reports.
- **Summary**: the function adds up the sessions through the view `reading_hours`; `client/tests/kobo-summary.test.ts` checks that every
  number is the app's. `src/atril/count.h` adds what this Kobo read since (`known` = the minutes it had already told), so it is
  right offline and on another day. The last sitting is timed here too (`Sitting`, page by page, by the app's rule: 5 minutes without a
  page aren't counted, 10 begin another), so it is there the moment the book is closed; the one Atril tells wins only if it began later.
- **How fast he reads now** (version 9, `speedOf` in `addon.ts`): the last two hours of timed reading on any device, in the language he
  read last; beside it, the app's own number (last 30 days), by the app's rule, which the same test checks. The pages told in that very request
  count. Offline it stays as it was last told. The pace for "Quedan…" is another one (`pace`, 90 days): it must not move with a good night.
- **Versions**: the release `kobo` always has the last `KoboRoot.tgz` and its `kobo.json` (number, words, size, sha256). The add-on asks through the
  function, checks the file whole, leaves it as `.kobo/KoboRoot.tgz` and restarts: Kobo installs it. CI fails if
  the interface changed without a new number. What is new, in 28 letters at most: that is what fits in its line (tested).

What it remembers, in `atril.json`: `places` (not told yet), `left` (the last page shown of each book), `elsewhere` (where it goes on),
`seen`, `since`, `known`; `states` (chosen here, not told yet); `sent` (marks, by 8 letters), `theirs` (those of the other devices, by book), `gone`, `read`; `pace`, `summary`, `sat` (the last sitting here), `words…`, `library`, `update…`, `theme…`.

## Nickel, as learnt (4.46.23852)

- **Wi-Fi**: `WirelessWorkflowManager::isInternetAccessible()` is true only after Kobo's own test, which runs only when something
  asked to connect. When the Wi-Fi comes back by itself only `WirelessManager::networkConnected()` is given: `connected()` is
  what `online()` looks at. The network service is `name.marples.roy.dhcpcd` on D-Bus. A wrong key ends by time (15-31 s).
- **The antenna**: Kobo turns it on when a book is opened, on closing it or sleeping if the place changed, and on waking; off by
  `WirelessWorkflowManager::turnWifiOff()`. Its switch is the file `/dev/wmtWifi` ("0"/"1"). `connectWirelessSilently()` asks for it
  without a dialog. `N3PowerWorkflowManager::attemptToKill()` turns it off only while the sleep view shows.
- **Joining**: `WirelessNetwork(net, psk, wepKey, identity, password)`, forget the known one with that name first, then
  `joinNetwork(net, false)`. Ends in `internetIsAccessible()`, `joinFailed()` or `connectingFailed()`.
- **Sync**: `N3SyncManager::silentSync()` shows nothing; it went well if `ApplicationSettings::getLastSyncTime()` moved.
  It sometimes sends the same reading report twice at once: `putState` names the session by its content, so it counts once.
- **Covers**: `.kobo-images/<h & 0xff>/<(h >> 8) & 0xff>/<ImageId> - N3_*.parsed`, with `h` = Qt 4's `qHash` over the id's UTF-16 letters
  (not its bytes: file names with accents).
- **Names**: a book keeps the title and the author that came with it. Renamed in Atril, the sync says so and Kobo doesn't take it, so
  `App::askNames` asks the function for each one (`v1/library/<id>/metadata`, what Kobo's shop would answer): all of them once, and
  those not finished again when something changed in his library. Only our interface shows them; Kobo's own keeps the old ones.
- **Minutes**: `content.TimeSpentReading` is in seconds; Kobo reports whole minutes. A book just synced and never opened has
  `DateLastRead` = `DateCreated`.
- **Highlights**: `Bookmark.Text` may begin with a blank, `DateCreated` has no zone. One that takes a whole paragraph may end
  at letter 0 of the next piece: `Words::settle` says both ends by a letter that is in the mark. To take a mark off the page:
  `SelectionController::refreshBookmark()` before `clearSelection()`. Ours are written with every column as Kobo's (colour 4, the
  grey of a screen without colours: `getBookmarkColor()` says 0 until something was chosen).
- **Kobo's cloud**: at each sync Nickel sends the highlights it hasn't sent to `readingservices.kobo.com`, under his Kobo account, asks
  which books changed there, and takes off the Kobo every one of those books that isn't in that cloud. So the ones we write stay
  out of both (`marksToSend`, `dropOtherMarks` in `main.cc`; `theirs` says which): never sent, never taken away. Those made on the
  Kobo go on as always. Without our interface Nickel would send them all. What that cloud changes is not told to Atril.
- **Letters**: a book whose letters were never touched has no row in `content_settings`; it takes the last ones used
  (`ReadingSettings::getLastReadingAlignment()`). An empty alignment is the book's own.
- **Qt 5.2.1**: a `QElapsedTimer` begins with whatever was in memory and may say that it is running: use `Stopwatch` (`panel.h`).
- **Blinks**: the e-ink goes black for a moment when an update of the whole screen is GC16 (GCK16 in dark). A page turned is GLR16,
  whole too but without it. `ReadingView` counts the pages since the last blink and blinks at 0: `forceFullUpdate()` puts it at 0,
  `fullUpdateIncrement()` adds one, a chosen word and a new chapter take it back. Nickel goes on drawing its own views under ours, with
  their blinks: `App::under(false)` stops it while a whole screen of ours covers them. So one on opening a book, one on coming back,
  one on sleeping and one a chapter (how his Kobo is set). `kobo.py eink` counts them.
- **Asleep, off**: `N3PowerWorkflowManager::showSleepView`, `showPowerOffView`, `showBatteryLowView`; waking removes the view, which arrives as
  a change of view. **Cable**: `PlugWorkflowManager::doPluggedConnection()` is taken; `onCancelAndConnect()` lends the storage;
  `aboutToConnect`, `aboutToUnplug`, `doneProcessing`; `HardwareInterface`'s `usb_*` and `battery_level(int)`.
- **Its dialogs** are `ConfirmationDialog` widgets, caught when they show (`App::asks`). Only the ones that inform are answered alone;
  any other is asked on our own sheet. "Critical Error": its only button erases the Kobo.
- **Light**: `FrontLight` (level), `setTemperature(int, bool, int ms)` (warmth), `BedtimeManager::adjustTemperature()` (warm at night).
- **Dictionary**: `DictionaryParser::defaultDictionary(Volume const &)`; the meaning arrives at `inlineDefinitionResults`. Kobo
  only brings the dictionary of its own language: with the Kobo in English there was no `dicthtml-es.zip`. It has headwords
  only and finds a word as written or without accents, so `Meaning::of` chooses the entry: the word it comes from, the
  adjective before a rare noun written like its feminine ("rala", "rauda"), the verb before a noun ("trocó"). Checked with
  the 136 single words he had kept: 133 have their meaning, the other 3 are not in it.
- **Calls**: functions that return a class by value are called as plain functions with room for the answer first; some getters return
  references. All signatures are in `src/nickel/nickel.h`.
- Kobo draws the first file of a book (its cover) without margins: the same in its own interface.

## Battery

Measured in the simulated Kobo, with an account and the link on, against Kobo's own interface (two rounds; processor time
of the program):

| | Ours | Kobo's |
|---|---|---|
| 30 s with a book open, untouched | 210 / 220 ms | 360 / 350 ms |
| 15 page turns | 500 / 490 ms | 550 / 550 ms |
| e-ink updates in those 15 pages | 15 | 15 |
| requests while reading | 0 | 0 |

It says that it does not spend more, not how long a charge lasts: compare both on the device.

## Only the device can tell

Seen on his (`kobo_log`, 2026-12-28): the update from 1 to 2 by Wi-Fi, 53 s from the download to its first request; a state
chosen on the shelf, in Atril at once; requests with nothing pending, 150-180 ms. Not seen yet:

- The e-ink's ghosts (fewer blinks leave more of them), the light, the cable. His Kobo has `.adds/atril/log` since the first install, so it is being
  written: take it out once all is well.
- How long closing the book or sleeping takes to reach the phone. In the simulator: 0.2-0.5 s with the Wi-Fi on; with the
  antenna off, 5 s, and 5 more until it is off again.
- That the jump on waking arrives once the Wi-Fi is up, and how many seconds after (simulator: under 1 s from the connection).
- That three bad starts bring Kobo's interface back, and the `uninstall` file.
- The battery, over some days.
- A Kobo just out of its box (its first steps are left to Kobo) was not tried in the simulator either.

Known and small: the dictionary's "convenir", sense 3, shows its example glued; a book copied by cable may have no cover until
it was opened once; a result in a sentence cut by a page break may show the page before.
