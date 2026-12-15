# Feature parity with the Python EarBear

Source of the list: earbear-noise README. Legend: [x] built and tested here (unit tests, comparison with the Python code, or the
exe run under Wine); [w] built, compiles, but only a Windows run can prove it (audio device, tray, hotkeys, file dialog);
[ ] not built.

- [x] Ten-band noise engine (random-phase spectral synthesis), one slider per band. Level, stereo and spectrum agree with the Python
      engine in 9 test sounds (make check-engine)
- [x] Stereo width control (engine and settings; no control in the UI until the extended panel is drawn)
- [x] Presets: classic colours (Brown, Pink, White, Grey, Infra, Ultra, Voice mask)
- [x] Presets: scenes (Sea, Rain, Train, Airplane, Fireplace, Heartbeat), Sweep, Random; extra in C: Storm
- [x] User presets (at most 10, save, recall, delete, name rules)
- [x] Binaural beats layer (engine; controls need the extended panel)
- [x] Wave swell layer (engine; controls need the extended panel)
- [x] Rhythm layer (single, double, train, heartbeat, drops, crackle) (engine; controls need the extended panel)
- [x] Band animation (wave and random pulse)
- [x] Sleep timer: start/stop, +5m/+30m/+1h/+2h (right click subtracts), Reset, typed time, wind-down in the last 20%
- [w] Chime every N minutes (Bell, Glass, Marimba, Bowl): engine tested, scheduling in app; chosen from the gear menu
- [x] Volume safety: soft fade-in, slower rises above 75%, output limiter
- [w] Noise ducks to half while a browser or media player plays (IAudioSessionManager2 watcher, same program list and timings as Python; needs Windows)
- [w] Export to WAV, length 5/10/30 min (no format row: MP3 dropped on purpose); file dialog and thread need Windows
- [w] Tray icon and menu
- [w] Media keys / headset play-pause: hotkeys, Windows media session (SMTC), WM_APPCOMMAND; the three channels share a 0.4 s debounce
- [w] Global Ctrl+Alt+N / P / Space play/pause
- [x] Single instance (mutex; brings the first window forward)
- [w] Always on top
- [x] Compact view (360x92 client, 362x119 with the frame), "always on top: Compact" starts in it
- [w] Compact view and full window remember their own positions; the window is kept on the screen; with "Compact" selected, closing (tray on) or minimizing the full window goes back to the compact view
- [w] Follows the default audio device (instant notifications + 0.5 s poll); option "pause when the output changes"
- [x] Keyboard: Space, Left/Right, Up/Down (Ctrl fine, Shift large), Ctrl+Q
- [w] Themes: dark, light, OLED (pure black) and Auto (follows Windows); light and OLED have no Python reference
- [x] Settings in %LOCALAPPDATA%\earbearc\settings.ini, written at most once a minute and on quit, through a temporary file swapped in
- [w] Log file earbear.log with Open log (gear menu)
- [w] Side panels: Settings, About (with the AI-use note), Extended options, wheel scroll, growing spring animation (no spring scroll, no section open/close animation)
- [x] Press feedback ripple, knob squash animation steps
- [x] Easter egg: 7 quick clicks on the bear
- [x] Preset cycling (rotation)
- [w] Pomodoro timer (from TimerBear, 0.2): panel on the left, ring or pie, cycle bar, durations, two presets, auto-start, sounds through the EarBear audio stream, tray bubble, taskbar progress, compact view shows it once started; the tick box in the panel turns every timer function off. Logic and settings are tested (make test, fuzz); sound, bubble and taskbar need Windows
