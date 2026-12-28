# Our own interface inside the Kobo

An add-on (`kobo/`) that Kobo's own program, Nickel, loads through NickelHook and that draws Atril's screens over it.
Page layout, battery, light and Wi-Fi hardware stay Kobo's. Approved on 2026-12-28 as drawn, with sleep screen 22C.
**Never installed on the real Kobo yet: everything below was only checked in a simulated one.** The numbers are the
design sheets' numbers, which the code comments use.

## State (2026-12-28)

| Part | State |
|---|---|
| 1-3 shelf, state of a book, 29 "¿Volver a empezar?" | works, Kobo's database checked after each tap |
| 4-8 page, bar, jumps and the way back, index, letters | works |
| 9 "¿Lo terminaste?" | asks; "Sí, terminado" not tested; it must ask once per book, now once per opening |
| 10-12 word, phrase, highlight | works on the Kobo; not sent to Atril |
| 13-15 notes, links, pictures | works; a long note's arrows not tested |
| 16-18 search | works; the arrows and the cross (18) not tested since jumps changed |
| 19-20 place from another device, 21 new books | drawn only |
| 22 asleep, 32 off, 33 no battery | drawn only; kept words aren't stored yet |
| 23-25 settings, networks, password | drawn only; the gear does nothing |
| 26-28 notices (version, battery, cable) | drawn only |
| 30 back to Kobo's interface, and "Atril" in its "Más" | drawn only |
| Dark theme inside Nickel | drawn only (`Panel::look` is always light) |
| Crash guard, tests, CI, `kobo/README.md` | not written |

Small things left: `chosen…` log lines in `marks.cc`; the dictionary's "convenir", sense 3, shows its example glued;
`say::noDictionary()` unused; the reading pace is a constant (`App::minutes`) until Atril's arrives.

Checked on 2026-12-28 in the simulated Kobo: killed in its first seconds, the next start leaves the add-on out (NickelHook
keeps the file as `libatril.so.failsafe`). That start also asks for the language, with and without the add-on: find out why
before the first install.

## Rules

- Juanma, 2026-12-28: he wants to use this one and forget Kobo's. No screen or dialog of Kobo's shows by itself: each has
  ours, or is settled in silence. Hidden, not removed (the same program lays out the page). The way back stays: a line at
  the end of the settings, and a full removal over the cable when he asks for it.
- Kobo's database is only read (`library::ask`). States and highlights change through Nickel's own functions.
- The add-on never turns Wi-Fi on by itself: only his tap does.
- It must keep working with a server function that doesn't know its paths.
- Never cover Nickel's first-time setup (`N3PostFTEWorkflowManager::isWorkflowCompleted`).
- Before the first install on the real Kobo: explain it and how to take it out, back it up, get his OK.

## Nickel, for the parts still to write

Read in firmware 4.46.23852; signatures as `c++filt` gives them.

- **Wi-Fi switch**: `WirelessWorkflowManager::isAirplaneMode()` / `setAirplaneMode(bool)`, as Kobo's quick settings do.
- **Networks**: `WirelessWorkflowManager::performScan(bool)`, then `WirelessManager::scanningFinished()`;
  `knownNetworksInRange()` / `unknownNetworksInRange()` return references to `QVector<WirelessNetwork>` (80 bytes each);
  `currentNetwork()` returns by value and asks over D-Bus.
- **Joining**: `WirelessNetwork(net, psk, wepKey, identity, password)`, forget the known one with that name first,
  `WirelessWorkflowManager::joinNetwork(net, false)`. Ends in `internetIsAccessible()`, or `joinFailed()` /
  `connectingFailed()`. Networks with a user name (`isEAP()`) need `identity` and `password`.
- **Sync now**: `N3SyncManager::silentSync()` (no dialogs of Kobo's); `syncStarted(SyncState::SyncType)`, `finished()`,
  `isSyncing()`; it went well if `ApplicationSettings::getLastSyncTime()` moved. With Wi-Fi off, open 24 instead.
- **"Más"**: `MoreController::loadView()` builds `MoreView`; an entry of ours goes in after it.
- **Asleep**: `PowerViewController::loadView()` calls `updateCover()` through the PLT; ours goes over
  `FullScreenDragonPowerView`. Cable: `PlugWorkflowManager` and `HardwareInterface`'s `usb_*` signals.
