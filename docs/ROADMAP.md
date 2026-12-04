# Roadmap (production, after the mockup OK of 2026-12-04)

Order: pure code first, each piece tested on Linux, then the Win32 shell. Nothing here has run on Windows yet.

1. gfx: anti-aliased shapes, byte-identical to the Python helpers. Done: pill, squircle, disc, trash (check-gfx).
   To do: frame, chip, icons, LCD digits, squash.
2. text and layout: fonts from the system, the layout functions of the mockups ported to C (chips, cards, sliders).
3. Win32 window: static 862x799 / 1302x799 window, drawing, hit testing, tooltips, toasts, tray, hotkeys.
4. engine: FFT and ten-band synthesis, layers, limiter, presets; WASAPI output; sleep timer, chimes, WAV export.
5. settings file, single instance, log.
6. Render the C window under Wine here and compare it with the mockups; then Andrea tests on Windows (pre-release suffix).
