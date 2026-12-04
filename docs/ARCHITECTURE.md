# Architecture

## Single exe, no side folders
- Everything is linked statically into `earbearc.exe` (MinGW `-static`, about 250 KB). Only Windows system DLLs are imported.
- Icon, manifest and version live in the exe as resources. No sounds, fonts or data files: noise and chimes are synthesised,
  text uses the system font (Segoe UI Variable Text, else Segoe UI).
- Runtime writes only to `%LOCALAPPDATA%\earbearc`: `settings.ini` and `earbear.log`. The folder is created only when something
  is written. Nothing is extracted, nothing goes next to the exe, no registry entries.

## Two layers
Pure modules (no `windows.h`, no clock, no files; they build and run natively with sanitizers):
- `rng`, `fft`: xoshiro256** and an inverse real FFT.
- `engine`: the ten-band synthesiser with the layers (swell, binaural, rhythm), the chimes, the level rules and the output
  limiter. One call produces one block of 2048 stereo frames.
- `app`: the program state and its rules (presets, levels, sleep timer, animation, user presets, toasts, minute parser).
  Time is passed in.
- `settings`, `wavfile`: text format of settings.ini (tolerant parser) and the WAV pieces.
- `gfx`, `canvas`, `theme`, `view`: the pictures. `gfx` is a port of the numpy image functions (checked byte for byte),
  `canvas` is a BGRA buffer with Pillow's blend formula, `view` draws the player and records where the buttons are.

Win32 shell (needs Windows to run): `main` (window, messages, mouse, keys, timer), `win_text` (GDI text backend), `audio`
(WASAPI), `export` (WAV thread), `tray`, `hotkeys`, `paths`, `log`.

## Threads
- UI thread: window, tray, hotkeys, 60 ms tick (app rules), drawing.
- Producer thread: runs the engine and keeps six blocks (about 280 ms) ready in a small FIFO.
- WASAPI render thread: event driven, copies blocks to the device, polls the default device twice a second and moves the stream
  when it changes. It never waits for the UI: it takes a mutex only for the FIFO copy.
- Export thread: its own engine, so playback is not touched; progress by window messages.

## Data flow
app state -> engine params (copied under a lock) -> engine block -> FIFO -> WASAPI.
app state -> view state -> canvas (DIB section) -> BitBlt to the window.

## Tests
`make test` builds each `tests/test_*.c` with ASan and UBSan and runs it; `make check-gfx` and `make check-engine` compare the C
code with the Python functions (needs numpy and a copy of earbear.py); `tests/parse_cases.py` feeds `test_app` with the answers
of the Python minute parser.
