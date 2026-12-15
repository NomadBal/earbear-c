# Roadmap

The first production plan (gfx, layout, Win32 shell, engine, settings, Wine comparison) is finished and tried on Windows by NomadBal.
The history of what was decided and why is in `docs/DECISIONS.md`; what each version changed is in `CHANGELOG.txt`.

## Open, in this order
1. Keep trying 0.2.x on Windows and fix what NomadBal reports. Not yet seen on Windows 11 by hand: tray bubble and taskbar bar of the
   timer, typing a number in the timer panel, tooltips of the left panel, theme Auto, "pause when the output changes".
2. Lag: the main redraw costs about 11 ms and a panel about 30 to 130 ms when it has to be drawn again; the panels are cached and the
   animations use a mask. If it is still not smooth, the next step is drawing only the changed part of the window.
3. Clean-up: `res/earbear-small.ico` is no longer used by the build (kept for now, ask before removing).

## Decided against (NomadBal, 2026-12-12)
- Compact player as a second, independent window: the remembered positions and the "close returns to compact" rule are enough.
- A separate TimerBear icon: TimerBear keeps the EarBear icon.
