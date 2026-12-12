# Roadmap (production, after the mockup OK of 2026-12-04)

Order: pure code first, each piece tested on Linux, then the Win32 shell. Nothing here has run on Windows yet.

1. gfx: anti-aliased shapes, byte-identical to the Python helpers. Done: pill, squircle, disc, trash (check-gfx).
   To do: frame, chip, icons, LCD digits, squash.
2. text and layout: fonts from the system, the layout functions of the mockups ported to C (chips, cards, sliders).
3. Win32 window: static 862x799 / 1302x799 window, drawing, hit testing, tooltips, toasts, tray, hotkeys.
4. engine: FFT and ten-band synthesis, layers, limiter, presets; WASAPI output; sleep timer, chimes, WAV export.
5. settings file, single instance, log.
6. Render the C window under Wine here and compare it with the mockups; then NomadBal tests on Windows (pre-release suffix).

## Feedback queue after b6 (NomadBal, 2026-12-04; not started, waiting for his go)
1. Panel growing animation: 0.4 s instead of 0.6 s.
2. Easter egg: much smoother (more frames, a few more frames for the wink); bear icon 20% bigger (64 -> 77 px); the hand cursor must not
   appear over the bear (it gives the egg away): keep the normal arrow there.
3. Binaural still a little low (raise the gain again).
4. Headphones removed: playback does not pause (pause on headset removal / device change to speakers is not built). Hotkeys work.
5. Confirmed working: export, hotkeys.
6. Still open from before: compact view (362x119), section open/close animation, spring scroll.

## 0.3 idea (NomadBal, 2026-12-12): compact player as a second, independent window
Detachable and movable on its own, alive while the full window opens and closes. Needs one shared state and two windows (hotkeys, tray and media session talk to the app, not to a window). b6 covers the daily need with two remembered positions.
