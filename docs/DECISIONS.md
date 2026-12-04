# Decisions

Taken by Andrea on 2026-12-04, except where marked open.

1. MP3 export: dropped. The C version writes WAV only. If someone ever asks for MP3, it is reconsidered then.
   third_party/ stays empty. The Python version keeps MP3 for now (separate question).
2. Headset play/pause: start with the media keys as hotkeys, revisit when it is tested with the Sony WH-1000XM6
   (AVRCP over Bluetooth; double tap on the touch panel = play/pause; no controls while the headset is off the head).
3. Settings: folder %LOCALAPPDATA%\earbearc, file settings.ini inside it (file name is mine, not yet confirmed).
   The Python config.json is never touched. No import of old presets for now.
4. Audio API: WASAPI shared mode, event-driven. Open: whether to follow the default device (see the chat).
5. Interface: pixel-for-pixel identical to the Python EarBear. Order: render both, compare, mockups, Andrea checks them,
   Andrea gives the OK, only then production code. Fluid layout everywhere.
6. Names: see point 10 (replaces the earlier rule "earbearc for everything"). When version 15 of EarBear ships in C and
   replaces the Python one completely, the exe and folders go back to EarBear.
7. Side panel behaviour (deliberate difference from the Python version, Andrea 2026-12-04): pressing the button of the
   panel that is open closes the side panel completely. It never falls back to another panel that was open before.
   Cause in Python: toggle_sett and toggle_about do not clear the ext flag, so closing them shows the extended panel again.
   Opening a panel must close the others.
8. Window size (Andrea 2026-12-04): for now the window is static, the same size as the Python EarBear (862x799 without
   the side panel, 1302x799 with it), not resizable, maximize button disabled like in Python. A resizable window
   (drag from the corner) is wanted later: build the layout in logical px with the DPI scale on top so it can be added.
9. Interface content changes agreed with Andrea (2026-12-04): the Export card of the settings panel has no format row
   (WAV only, MP3 dropped); the About System block lists the C stack ("C, Win32, GDI+, WASAPI") instead of Python and
   NumPy; the version shown is the C one; the data path shows the earbearc folder. Everything else stays identical to Python.
10. Display name (Andrea, 2026-12-04): the window title and every interface text say EarBear. Only the exe and the folders
    (earbearc.exe, %LOCALAPPDATA%\earbearc, mutex) use earbearc, until the first release. The mockups already follow this.
11. Window size in b1 (follows point 8): the window is static and not resizable. At a display scale above 100% the whole picture
    is scaled up (HALFTONE stretch) so the window is not tiny; at 100% (Andrea's setup) it is drawn 1:1 with no scaling.
    The code to scale on a hand resize is in main.c (WM_SIZING keeps the proportions) but the thick frame is off, so it is dormant.
12. Stopgaps in b1 (the side panels and the compact view are not drawn yet, so these are temporary and NOT the final look):
    the gear button opens a native popup menu with the settings (theme, always on top, tray, media keys, hotkey, keep awake, fade,
    wind-down, chime, export length, Export WAV, Open log, Open settings folder, Quit); the help button shows a message box;
    the compact view and extended options buttons show a toast saying they are not built yet. All of it goes away when the
    panels are drawn like the Python ones.
13. Time entry: click on the sleep timer clock opens an edit box over it (Enter confirms, Esc or click elsewhere cancels), like
    the Python entry; the accepted formats and the error text are the Python ones. Name entry for a user preset is drawn by the
    view itself (typed text, cursor), no child control.
14. Closing the window: with the tray icon on, the close button hides the window and the sound keeps playing (Quit is in the tray
    menu); with the tray icon off it quits. Same rule as the Python version. No balloon message yet.
15. Device handling: the stream follows the default output device (polled twice a second); on a change the stream moves, the
    noise fades in slowly again for 4 s and the toast "Audio device changed" appears. Reason: headphones that connect or
    disconnect must not leave EarBear silent on the old device or suddenly loud on the speakers.
16. Ducking of other media (the "duck to half while another sound plays" feature) is not built; the engine supports it
    (duck_media) but nothing sets it yet. Listed in FEATURE_PARITY as open.
17. Preset chips (Andrea, 2026-12-04, after the first Windows test): the chips of the PRESETS card are a little bigger than in Python (32 px
    high instead of 28, 6 px more padding). Deliberate difference; the sleep timer chips stay 28 px. The mockups are not redrawn for this.
18. Deleting a user preset asks for confirmation (native Yes/No box, default No). Python deletes at once.
19. Transitions (Andrea, 2026-12-04): a change of the bands as a whole (preset, reset, lower/raise all, random) glides to the new levels in
    2.5 s (smoothstep) instead of jumping; the sliders move visibly. While stopped it arrives at once. Dragging one band by hand wins over
    a glide. The Python engine only smoothed inside the audio engine, the sliders jumped.
20. Loudness trim (found while doing 19): the engine now computes the trim from the bands that are sounding, block by block, and applies it
    separately from the volume smoothing. In Python the trim jumps to the new preset's value while the level catches up slowly, which
    can overshoot (measured in C with the same logic: up to x3.6 louder than the settled level on Heartbeat -> Ultra when combined with a
    glide). Test: tests/test_switch.c (worst case now x1.26 of the settled level). Steady state is unchanged.
