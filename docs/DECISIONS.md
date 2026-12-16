# Decisions

Taken by NomadBal on 2026-12-04, except where marked open.

1. MP3 export: dropped. The C version writes WAV only. If someone ever asks for MP3, it is reconsidered then.
   third_party/ stays empty. The Python version keeps MP3 for now (separate question).
2. Headset play/pause: start with the media keys as hotkeys, revisit when it is tested with the Sony WH-1000XM6
   (AVRCP over Bluetooth; double tap on the touch panel = play/pause; no controls while the headset is off the head).
3. Settings: folder %LOCALAPPDATA%\earbearc, file settings.ini inside it (file name is mine, not yet confirmed).
   The Python config.json is never touched. No import of old presets for now.
4. Audio API: WASAPI shared mode, event-driven. Open: whether to follow the default device (see the chat).
5. Interface: pixel-for-pixel identical to the Python EarBear. Order: render both, compare, mockups, NomadBal checks them,
   NomadBal gives the OK, only then production code. Fluid layout everywhere.
6. Names: see point 10 (replaces the earlier rule "earbearc for everything"). When version 15 of EarBear ships in C and
   replaces the Python one completely, the exe and folders go back to EarBear.
7. Side panel behaviour (deliberate difference from the Python version, NomadBal 2026-12-04): pressing the button of the
   panel that is open closes the side panel completely. It never falls back to another panel that was open before.
   Cause in Python: toggle_sett and toggle_about do not clear the ext flag, so closing them shows the extended panel again.
   Opening a panel must close the others.
8. Window size (NomadBal 2026-12-04): for now the window is static, the same size as the Python EarBear (862x799 without
   the side panel, 1302x799 with it), not resizable, maximize button disabled like in Python. A resizable window
   (drag from the corner) is wanted later: build the layout in logical px with the DPI scale on top so it can be added.
9. Interface content changes agreed with NomadBal (2026-12-04): the Export card of the settings panel has no format row
   (WAV only, MP3 dropped); the About System block lists the C stack ("C, Win32, GDI+, WASAPI") instead of Python and
   NumPy; the version shown is the C one; the data path shows the earbearc folder. Everything else stays identical to Python.
10. Display name (NomadBal, 2026-12-04): the window title and every interface text say EarBear. Only the exe and the folders
    (earbearc.exe, %LOCALAPPDATA%\earbearc, mutex) use earbearc, until the first release. The mockups already follow this.
11. Window size in b1 (follows point 8): the window is static and not resizable. At a display scale above 100% the whole picture
    is scaled up (HALFTONE stretch) so the window is not tiny; at 100% (NomadBal's setup) it is drawn 1:1 with no scaling.
    The code to scale on a hand resize is in main.c (WM_SIZING keeps the proportions) but the thick frame is off, so it is dormant.
12. [Replaced in b5 by the real panels, see 24] Stopgaps in b1 (the side panels and the compact view are not drawn yet, so these are temporary and NOT the final look):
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
17. Preset chips (NomadBal, 2026-12-04, after the first Windows test): the chips of the PRESETS card are a little bigger than in Python (32 px
    high instead of 28, 6 px more padding). Deliberate difference; the sleep timer chips stay 28 px. The mockups are not redrawn for this.
18. Deleting a user preset (NomadBal, 2026-12-04, replaces the first version): right-click on the preset chip, always asks first. The question
    is a box drawn inside the window in the style of the cards (dimmed player behind, centred in the window, Cancel / Delete; Esc cancels, Y
    confirms), not a native dialog. The trash icon stays on the chip as a hint; a left click on the chip just selects the preset. Python
    deletes with a left click on the icon, without asking.
    The trash icon was removed from the chips in 0.1.0.0-b4 (NomadBal's request); the chip's hint says Right-click to delete.
19. Transitions (NomadBal, 2026-12-04): a change of the bands as a whole (preset, reset, lower/raise all, random) glides to the new levels
    (smoothstep) instead of jumping; the sliders move visibly. Duration = max(2 s, biggest band change / 15 dB per s): never faster than
    15 dB/s per band (the speed of going from 25% to 75% of the slider, 30 dB, in 2 s), never shorter than 2 s; a full 60 dB swing takes
    4 s. While stopped it arrives at once. Dragging one band by hand wins over a glide. Option in the gear menu: Smooth transitions
    between presets (default on; off = instant). The Python engine only smoothed inside the audio engine, the sliders jumped.
20. Loudness trim (found while doing 19): the engine now computes the trim from the bands that are sounding, block by block, and applies it
    separately from the volume smoothing. In Python the trim jumps to the new preset's value while the level catches up slowly, which
    can overshoot (measured in C with the same logic: up to x3.6 louder than the settled level on Heartbeat -> Ultra when combined with a
    glide). Test: tests/test_switch.c (worst case now x1.26 of the settled level). Steady state is unchanged.
21. Loudness between presets (NomadBal, 2026-12-04: Fireplace -> Rain was still a shock). Measured: all presets have the same rms, but the ear
    (A-weighted level) hears Rain 9.4 dB louder than Fireplace. So the trouble was the sound, not the transition. New rule on top of the
    flat-power trim: the trim is moved by the difference between the A-weighted level of the preset and that of pink noise. Louder-sounding
    presets come down by that difference (up to 9 dB: Rain -3.0, Voice mask -2.6); quieter-sounding ones come up by 80% of it, at most
    +2 dB (Fireplace +2.0). The small boost limit is a safety choice (bass is what drives speakers hardest). Result: Rain minus Fireplace
    4.4 dB instead of 9.4 dB. Option in the gear menu: Even out loudness between presets (default on; off = Python behaviour). The WAV
    export follows the same option. (b4, NomadBal liked the effect, Fireplace sounds better: no menu entries any more, both rules stay ON by
    default; they remain in the code and can be switched off by editing settings.ini with Notepad: glide=0, loudness=0.) A residual 4 dB step up from Fireplace to Rain remains by design; the limits can be moved if it is
    still too much (tests: tests/test_loudness.c, tests/test_switch.c, which checks that no moment of a switch is louder than the louder end).
22. Export file name (NomadBal, 2026-12-04): the save dialog suggests <preset>-<minutes>min.wav, for example Fireplace-10min.wav, or
    custom-<minutes>min.wav when the bands were edited by hand after choosing a preset (no preset highlighted). Illegal characters become _.
23. Exe name: earbearc-<version>.exe (for example earbearc-0.1.0.0-b4.exe); the same string is in the version resource. Files in the
    builds folder carry the same name. The single-instance check and the settings folder do not depend on the file name.
24. Side panels (b5): Extended options, Settings and About are drawn like the Python ones (440 px, cards, badges, rows, sliders, scroll with the
    mouse wheel); layout checked against the mockups (closed panels differ by 0.4-0.6 in mean pixel value, only text differs). The window grows
    to 1300 px logical width while a panel is open. Decision 7 holds: the button of the open panel closes it; opening one replaces another.
    Esc closes Settings and About. Sections open/closed are saved. Not drawn: the slide-in animation, the knob squash and ripple on panel
    controls, tooltips on panel controls (they appear only on the player). Controls added to the app for the panels: focus band (a band
    shape named Focus), pitch drift (slower / faster / drift at 0.02 per s, sine of 1 min), preset rotation (every 1-10 min, glides),
    time cue clock (+5m ... right click subtracts, click to type). Settings panel: theme Auto follows the Windows app mode (read-only
    registry read); "start with Windows" writes HKCU\...\Run (the only registry write, only when turned on, removed when turned off);
    "always on top: Compact" only matters in the compact view, which is not built (acts as Off). "Volume down for videos and music"
    is stored but nothing detects other programs yet. Debug log is stored, no debug lines exist yet. The gear menu of b1-b4 is gone.
25. About (b5): the changelog is embedded in the exe (CHANGELOG.txt as resource 2) and scrolls with the wheel inside its box. Copy info puts
    version, engine, output, stack and data folder on the clipboard. Open log / Data folder / Program folder open Explorer.
26. Animations (b6, NomadBal 2026-12-04): the panel frame grows out of its button (gear, ? at y 30, tune at y 346) with an under-damped spring
    (damping 0.5, 16 rad/s: quick, one small bounce, settled in 0.6 s); the content appears when it is done. Python used a plain 0.21 s ease-out.
    Press ripple on buttons, chips and the sleep/cue controls (a ring growing 1.5 px per step and fading, 0.3 s, 6 steps, as in Python). Knobs of
    the bands and the volume flatten in 0.12 s and round out in 0.18 s (8 steps). Not done: the panel sections' 0.1 s open/close animation, the
    spring scroll of the panel wheel.
27. Easter egg: seven clicks on the logo of the About page, at most 0.5 s apart, play the 2.6 s animation (headphones move onto the real ears,
    the bear winks), drawn live by src/bear.c (a port of bear_frame; mean pixel difference to the Python frames 1.2 of 255 at 256 px).
28. Binaural level (NomadBal: slightly too low): gain 2.83 instead of 2.0 (+3 dB). Deliberate difference to Python; check-engine allows it.
29. Bug fixed in b6: Export from the settings panel crashed (the Export button has no option table and eb_opt_value read a null pointer).
    tests/test_panel.c now draws every panel state and checks every option, slider and hit it records.
30. Storm preset (b7, NomadBal 2026-12-04): low spectrum like Fireplace, a very soft rain of drops (38/s, 1.9 kHz, 14 ms, -29 dB), a slow wind swell, and
    a distant thunder every 25-70 s (the first after 10-25 s). The thunder is a rumble of low-passed noise (75 and 140 Hz), no sharp start: it
    swells for 2.6 s, then dies away in about 5 s, random pan within 0.3. Its peak is about 9 dB under the noise of the same low band (measured:
    -8.8 dB), so it is felt more than heard, and it never rises with the volume setting more than the rest. It is a new rhythm pattern, Storm,
    selectable in the extended panel too (the density slider is the drops' density); the thunder level is fixed in the code (THUNDER_DB).
    Test: tests/test_storm.c. The Python version has no Storm.
31. Headset pause (b8, NomadBal's priority): three channels, all needing Windows to prove: (a) the Windows media session (smtc.c, WinRT
    SystemMediaTransportControls loaded at run time, registered on the window, playback status kept in step with the play state) receives the
    play/pause/stop that Bluetooth headsets send, including the pause some send when lifted off the head; (b) the media keys as hotkeys (b1);
    (c) WM_APPCOMMAND on the window. A press that arrives on two channels is acted on once (0.4 s). Every button received is written to
    earbear.log ("media session: button N"), so if the headphones still do not pause, the log says which channel (if any) they use.
32. Device change (b8): audio.c listens to the Windows device notifications (IMMNotificationClient) instead of only polling, keeps the 0.5 s poll as a
    safety net, tells the interface at once and reopens on the new default output. New option "pause when the output changes" (Settings > Audio,
    settings.ini pause_on_device_change, OFF by default): when on, playback is paused on a change and the noise never reaches the new device.
    Opening failures are logged with their HRESULT; if 44100 Hz float stereo is refused the device's own format is used (the engine is re-rated);
    retries are quick (0.3 s) for the first 12 attempts, then 1 s; the on-screen error appears only after 3 failures and goes away when the audio starts.
33. Ducking (b8): duck_win.c, a thread every 0.5 s: a session of a program in the browser/player list that is active with peak > 0.01 for 0.9 s
    halves the noise; 4 s of silence releases it (Python timings). EarBear itself and system sounds never count.
34. Compact view (b8): decision from the Python draw_mini: canvas 360x92, play/pause (36,46), way back (324,46), volume slider (180,46) half-width 76 without the
    label and without toasts. Entering it closes the panel; "always on top: Compact" floats the window only in it and starts the program in it.
35. Bear logo 77 px (+20%), no hand cursor over it (NomadBal). Panel growth 0.4 s. Easter egg: the wink lasts 0.5 s, live frames pasted at the timer rate
    without redrawing the window. Binaural gain 4.0 (+6 dB over Python, NomadBal: still low after +3 dB).
36. Not done (small, Python-only polish): the 0.1 s open/close animation of the panel sections, the spring scroll of the panel wheel.
37. b9 (NomadBal's feedback): panel growth 0.25 s, content visible at once through a growing window; OLED theme (theme=oled, chip order Dark Light OLED Auto, accent b48cff);
    Storm louder (drops -22 dB, thunder 6-14 s first then every 18-40 s, 95/220 Hz, peak -2 dB re the low band); ducking on after 0.25 s, off after 1 s, poll 120 ms
    (Python: 0.9 s / 4 s / 0.5 s). Easter egg bug: the logo hole was not redrawn when the animation ended. The logo is already the Python icon (assets/earbear.ico), only the
    animation frames are computed.
38. b10: theme ids Dark 0, Light 1, OLED 2, Auto 3 (the chip index must equal the stored value). Ducking: on after 0.12 s above peak 0.01, held while the peak stays above 0.003,
    off after 1.5 s below it (stops the pumping on quiet passages that Python also had); gain ramps per 46 ms block: down 0.08 (about 0.55 s), up 0.03 (about 1.6 s).
    Storm thunder: three overlapping voices, one every 3-5 s (first after 2-4 s), swell 0.9 s, decay 1.5 s, +6 dB set point (peak about +3.7 dB over the low band noise).
    The easter egg frame is pasted at the end of every panel render, so a hover redraw cannot leave the bear out.
39. b11: Storm thunder redone as booms (12 ms attack, up to 10 rolling sub-booms in the first 7 s, each weaker, a low tail, 9 s, four voices, +2 dB set point, peak about +4.7 dB over
    the low band noise); the swell/decay shape of b8-b10 sounded like waves. Tray menu: Export WAV removed (NomadBal).
40. b12: Storm thunder: 5 pre-rendered variants picked at random, strength per thunder 40% soft (-3..+1 dB, as b11), 35% medium (+2..+6), 25% loud (+7..+11), pan +-0.5,
    gap 2-7 s (squared random, short ones more often). Loudest peak about +13 dB over the low band noise; whole output stays under 0.13 at the default volume (no clipping).
41. b13 size (NomadBal: lighten what you can): sound code (engine, fft, rng, gfx, canvas) stays -O2, everything else -Os (-26 KB; -Os alone made the engine 39% slower). The exe icon
    is res/earbear-small.ico (16-64 px, generated by tools/make_small_ico.py), -42 KB; assets/earbear.ico stays full-size for GitHub and the About logo. No code was dead (the linker
    removes nothing). Not touched on purpose: the easter egg (about 29 KB, wanted), ducking, media session. UPX is not used (antivirus false positives).
42. b13 robustness (NomadBal: break it in thousands of ways): tests/fuzz_monkey.c (make fuzz) throws NaN, infinities, huge, negative and out-of-range values and hostile text at settings.ini,
    every app action, the engine and the drawing, under ASan + UBSan + float-cast-overflow; tools/wine_monkey.py sends random clicks, drags, wheel, keys and resizes to the real exe under Wine.
    Found and fixed: NaN band level kept as NaN (now off); sleep/cue minutes and seconds overflowed int; a clock stepping back overshot the glide below -60 dB; a negative time step
    sent the tape drift to infinity; engine parameters were trusted (now clean_params() clamps all of them, NaN to the quiet side, so no NaN or sample above full scale reaches the
    speakers); a preset name cut at 16 bytes could end in a space that the next read stripped (settings did not round-trip). One clamp in eb.h (eb_clamp, NaN gives the low end).
    Internal ids that only the program itself produces (option and slider ids) are not bounds-checked on purpose: that would be code for a case that cannot happen.
43. b13 cleanup: the 370-line window procedure is now one small function per message; the media-button debounce (media session, hotkey, WM_APPCOMMAND) is one function; removed the
    unused fields trim_dirty, squash, export_pct and EB_VOL_X0/X1. audio.c is left as it is: it cannot be tested without a sound card and works on NomadBal's PC.
44. 0.2 merges TimerBear's functions (not its program). cycle.c and pomo_sound.c are the TimerBear code with eb_ names; pomo.c is the state inside EarBear (feature switch, tick box,
    presets, settings keys pomo_*); pomo_win.c has the Windows side (PlaySound from memory, taskbar progress). The timer panel is the mirror of the advanced panel: it opens on the
    left, the window grows to the left (and goes back to where it was; the screen edge can stop it). The panel is drawn on its own and joined to the canvas, so the right-hand code
    is untouched. The timer state lives in the settings struct and is saved with it, but a running timer does not survive a restart (it starts stopped on the saved durations).
    Choices made without asking: overwriting a timer preset asks inside the window; Shift on a stepper moves by 5; the compact view shows the timer only once it has been started.
45. b2: the toolbar is mirrored around Play (timer, reset, down | up, compact, extended options). The "slowly move the bands" button is removed; the Animation section of the extended panel
    already had its switch. Animation depth halved (Light 4, Deep 12). The Settings switch for the timer is removed (decision 44 had it): the tick box in the panel is the only off switch.
    The window scale is width/(canvas + left panel); before, it ignored the left panel, so closing the panel grew the window.
46. b3 speed: panel pictures are cached under a hash of everything they show (panel_key in main.c); the opening animation is a mask applied to the visible picture
    (eb_panel_grow_mask), not part of the panel draw; eb_gfx_frame and eb_gfx_lcd keep the last 24 pictures; mouse moves redraw only on a change of hovered control. Consequence:
    the tooltip appears where the pointer entered the control and no longer follows it. Timer sounds go through the audio stream (eb_audio_play_shot): they need the stream open,
    so with no output device there is no sound (the bubble still shows).
47. b4: the exe embeds assets/earbear.ico (official, 7 sizes up to 256) again: NomadBal does not like the reduced icon; res/earbear-small.ico is kept in the repo, unused.
48. b6: compact and full window keep separate positions (mini_window= in settings.ini); every resize keeps the window inside the work area of its monitor. Two real windows: ROADMAP 0.3.
49. b8: with always-on-top = Compact, closing the full window (tray icon on) or minimizing it returns to the compact view; from the compact view close/minimize behave as before. (A first b7 turned Compact into On when expanding; NomadBal chose this instead.)
50. b2 (0.2.1): wheel scroll of the side panels is a spring (damping 0.65, frequency 24 rad/s: 4% overshoot, settles in about 0.25 s); the changelog box keeps its line scroll. res/earbear-small.ico deleted (NomadBal). Makefile: objects and resource depend on a version stamp so the shown version is never stale.
51. 0.2.2 (b1): a panel's opening animation is armed and starts counting after its first drawing (the log showed one frame at e=0.28 then e=1.09). Wheel: band under the pointer, volume only near the volume
    row (the hit box widened by the label and the percent), nothing elsewhere. Device memory: hash of the Windows device id (audio.c), kept in memory only; main.c resumes when the STARTED event shows the same hash
    as the device the stream left while it was playing and the pause option is on. Cross-fade: a copy of the last shown picture is blended with the new one for 0.09 s (skipped while panels open, the egg plays or a panel scrolls).
    timeBeginPeriod(1) only while an animation runs. The custom window frame is a mockup only (frame-mockup, violet to orange); not built, waits for NomadBal's OK.
52. b2 (0.2.2): set_left renders the joined picture BEFORE fit_window (the paint that follows the resize showed the player at the left edge for a frame, then shifted it). Cross-fade skipped over the bars and the volume (continuous_at), weight of the old picture 0.45 at most, 0.07 s.
59. b10 (0.2.2; b9 had the window region, kept in builds/): back to a single window (decision 55-58 withdrawn: panels as separate windows do not follow minimise/restore and drift on drag). The timer is a right panel (EB_PANEL_TIMER, same path as Extended/Settings/About); buttons mini/timer swapped. Slide: the window is player+panel wide while the panel is open or sliding; render() moves the panel pixels left behind the player (memmove per row, shift = PANEL_W*(1-pvis)) and the window itself is resized each step (vis_cw / apply_size, tw() = visible width). SetWindowRgn was tried and dropped: it makes DWM draw the classic light blue frame (seen by NomadBal). Closing keeps drawing the panel (pk) until pvis reaches 0, then the window narrows. Left panel code removed. Not seen on real Windows: region flicker, restore animation.
