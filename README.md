# EarBear (C)

A rewrite of [EarBear](https://github.com/NomadBal/earbear-noise) in plain C with the Win32 API. Goal: one single
`earbearc.exe`, statically linked, no bundled runtime, no side folders. The only thing it writes to disk is its
settings (and log) in `%LOCALAPPDATA%\earbearc`.

Status: 0.2.0.0 beta. The player, the side panels (extended options, settings, about), the compact view and the Pomodoro timer
(merged from TimerBear, panel on the left) are done. Windows is the only target; audio, tray and media keys have been tried by
hand on Windows 11 only. See `docs/FEATURE_PARITY.md` for what is built and what is proven, and `CHANGELOG.txt` for the versions.

Code written with the help of an AI assistant (Hermes Agent); every change is reviewed and tested by the maintainer.

## Rules carried over from EarBear
- Never touch other processes (reading other apps' audio level for ducking is read-only).
- Single instance.
- Volume is never sudden: slow fade-in, slower rises above a threshold, volume capped at launch.
- Settings written to disk at most once a minute, via a temporary file swapped in.
- Worst case first: every input is checked, parsers are tested and fuzzed.

## Build (Linux, MinGW-w64)
    make test   # unit tests of the pure modules, native gcc with sanitizers (PY= EBPY= adds the Python minute-parser comparison)
    make exe    # build/earbearc-<version>.exe

## Layout
| Path | What it is |
| --- | --- |
| `src/` | Source. Pure modules (engine, fft, rng, app, settings, wavfile, gfx, canvas, theme, view) have no Windows code; the rest is the Win32 shell |
| `tests/` | Unit tests of the pure modules, `tests/fuzz/` fuzz entries |
| `res/` | Version resource and manifest (DPI aware) |
| `assets/` | The icon |
| `tools/` | Helper tools (icon drawing, wav dump) |
| `docs/` | Architecture, open decisions, feature parity checklist |
| `third_party/` | Vendored third-party source (none yet) |
| `mockups/` | Interface drawings made before the UI code (kept out of git: see .gitignore) |

## License
GNU General Public License, version 3 or (at your option) any later version. See [LICENSE](LICENSE).
