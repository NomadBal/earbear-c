<p align="center"><img src="docs/earbear.png" width="128" alt="EarBear icon"></p>

<h1 align="center">EarBear (C)</h1>

A small, fully offline ambient noise generator for Windows, rewritten in plain C with the Win32 API. It synthesises noise in
real time (nothing is streamed or downloaded), so it keeps working with no internet connection and uses very little CPU.

It is a single statically linked `earbearc-<version>.exe` of about 400 KB: no installer, no bundled runtime, no side folders,
no admin rights. The only thing it writes to disk is its settings and log in `%LOCALAPPDATA%\earbearc`.

Status: 0.2 beta, being tested by hand on Windows 11 only. The player, the side panels (timer, extended options, settings,
about), the compact view and the Pomodoro timer are done. When it matches the Python version it will replace it and take the
name EarBear. See [docs/FEATURE_PARITY.md](docs/FEATURE_PARITY.md) for what is built and what is proven, and
[CHANGELOG.txt](CHANGELOG.txt) for the versions.

Code written with the help of an AI assistant (Hermes Agent); every change is reviewed and tested by the maintainer.

## Features

- Ten-band noise engine (random-phase spectral synthesis) with one bar per band and a stereo width control
- Presets: classic colours (white, pink, brown...), scenes (sea, rain, train, fireplace, heartbeat, storm...) and your own saved presets
- Optional layers: binaural beats, wave swell and rhythm (drops, crackle, train, heartbeat)
- Pomodoro timer in a side panel (focus, short and long breaks, sessions, sounds), merged from TimerBear
- Sleep timer with an optional gentle fade-out, and an optional chime every N minutes
- Volume safety: soft fade-in, slower rises above 75%, volume capped at launch; the noise ducks while a chime or other sound plays
- Even loudness across presets and smooth transitions between them (both can be turned off in `settings.ini`)
- Export to WAV (5, 10 or 30 minutes)
- Themes: dark, light, OLED and automatic; compact view; always on top (also for the compact player)
- Tray icon, media keys and headset play/pause, pause when the output device changes and resume when it returns, global Ctrl+Alt+N play/pause, single instance
- Keyboard: Space play/pause, Left/Right volume, Up/Down all bands (Ctrl for fine steps, Shift for large steps), Ctrl+Q quit
- Mouse wheel over a bar moves that bar; near the volume row it moves the volume

## Run it

Download `earbearc-<version>.exe` from the Releases page and start it. To remove it, close it and delete the exe and the
`%LOCALAPPDATA%\earbearc` folder. Nothing else is installed.

## Rules carried over from EarBear

- Never touch other processes (reading other apps' audio level for ducking is read-only).
- Single instance.
- Volume is never sudden: slow fade-in, slower rises above a threshold, volume capped at launch.
- Settings written to disk at most once a minute, via a temporary file swapped in.
- Worst case first: every input is checked, parsers are tested and fuzzed.

## Build (Linux, MinGW-w64)

```sh
make test   # unit tests of the pure modules, native gcc with sanitizers
make exe    # build/earbearc-<version>.exe
```

`make test PY=... EBPY=...` also compares the minute parser with the Python original. Fuzz entries are in `tests/fuzz/` and
`tests/fuzz_monkey.c`.

## Layout

| Path | What it is |
| --- | --- |
| `src/` | Source. Pure modules (engine, fft, rng, app, settings, wavfile, gfx, canvas, theme, view, panel, cycle, pomo) have no Windows code; the rest is the Win32 shell (`main.c`, audio, tray, media session, hotkeys) |
| `tests/` | Unit tests of the pure modules, fuzz entries |
| `res/` | Version resource and manifest (DPI aware) |
| `assets/` | The icon |
| `tools/` | Helper tools (icon drawing, wav dump, checks) |
| `docs/` | Architecture, decisions, roadmap, feature parity checklist |
| `third_party/` | Vendored third-party source (none yet) |
| `CHANGELOG.txt` | Version history |

The original Python version is at [NomadBal/earbear-noise](https://github.com/NomadBal/earbear-noise).

## License

EarBear is free software, released under the GNU General Public License, version 3 or (at your option) any later version.
See [LICENSE](LICENSE). Third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
