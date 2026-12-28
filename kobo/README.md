# Atril's interface for the Kobo

An add-on that draws Atril's own screens inside Kobo's program, for a Kobo Clara BW (N365) with firmware 4.46.23852. What it
does, its rules and what was learnt about the firmware: [docs/kobo-interface.md](../docs/kobo-interface.md).

## Build and test

It needs [NickelTC](https://github.com/pgaskin/NickelTC), the toolchain with the Kobo's own Qt (5.2.1, GCC 4.9):

```bash
docker run --rm -v "$PWD:$PWD" -w "$PWD" ghcr.io/pgaskin/nickeltc:1 make -j8            # KoboRoot.tgz
docker run --rm -v "$PWD:$PWD" -w "$PWD" ghcr.io/pgaskin/nickeltc:1 make -j8 gallery    # every screen, drawn with samples
make test                                                                               # what needs no Kobo; g++ and Qt 5
```

CI does the three when something here changed (`.github/workflows/build.yml`, job `kobo`) and leaves the package and the drawings as artifacts.
[lab/](lab/README.md) is a simulated Kobo that runs the real program on a PC: use it before any change reaches the device.

## Versions

`VERSION` has the number and, on its second line, what is new: he reads it on the Kobo. A change of the interface
needs a new number: without it CI fails. `main` publishes `KoboRoot.tgz` and `kobo.json` in the release `kobo`; an installed add-on
offers the new version by itself ("Versión nueva", "Actualizar") and restarts.

## Install the first time

By cable: copy `KoboRoot.tgz` into the Kobo's hidden folder `.kobo`, eject, unplug. It restarts and installs it. Later versions come
by Wi-Fi. First make a copy of `.kobo/KoboReader.sqlite` and `.kobo/Kobo/Kobo eReader.conf`. What words mean comes from Kobo's
dictionary of the book's language, which it only brings when the Kobo itself is in that language.

## Go back

| To | Do |
|---|---|
| see Kobo's interface for a while | Ajustes → "Interfaz de Kobo". To return: Kobo's "Más" → "Atril" |
| take it out | by cable, make an empty file `.adds/atril/uninstall`; it leaves on the next start |
| if it does not start well | nothing: it takes itself out (killed in its first seconds, or three starts that last under a minute) |

Books, places, highlights and settings are Kobo's own: they stay in all three cases.

## What is not ours

`NickelHook/` is [pgaskin's](https://github.com/pgaskin/NickelHook) (MIT, its license is there). `res/fonts` are cuts of Inter (OFL).
Kobo's program, its libraries, fonts and dictionaries are Kobo's and never go in this repo.
