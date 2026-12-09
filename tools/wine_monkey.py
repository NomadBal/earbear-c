#!/usr/bin/env python3
"""Monkey for the real exe under Wine/Xvfb: random clicks, drags, wheel, keys, right clicks, hotkeys, window resizes and bad settings.ini files.
Usage (inside xvfb-run): python3 -I tools/wine_monkey.py <exe> <seed> <events> [none|garbage|hostile]
It expects a Wine prefix in a folder called prefix next to the script (WINEPREFIX); Hermes keeps one in /srv/hermes-work/tmp/earbear-c/wine/.
Prints ALIVE or DEAD with the last events. Only the standard library; commands go through xdotool."""
import os, random, subprocess, sys, time, shutil, glob

exe, seed, events = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
ini_mode = sys.argv[4] if len(sys.argv) > 4 else "none"
rnd = random.Random(seed)
here = os.path.dirname(os.path.abspath(__file__))
prefix = os.path.join(here, "prefix")
env = dict(os.environ, WINEPREFIX=prefix, WINEDEBUG="-all", WINEARCH="win64")

users = [d for d in glob.glob(prefix + "/drive_c/users/*") if not d.endswith("Public")]
appdir = os.path.join(users[0], "AppData/Local/earbearc")
shutil.rmtree(appdir, ignore_errors=True)
os.makedirs(appdir, exist_ok=True)
if ini_mode == "garbage":
    junk = bytes(rnd.randrange(256) for _ in range(rnd.randrange(1, 5000)))
    open(os.path.join(appdir, "settings.ini"), "wb").write(junk)
elif ini_mode == "hostile":
    lines = []
    keys = ["theme", "sections", "advanced", "topmost", "tray", "media_keys", "awake", "hotkey", "export_min", "sleep_minutes", "volume", "win_x", "win_y",
            "bands", "preset", "rhythm", "binaural", "swell", "anim", "duck", "glide", "loudness"]
    vals = ["nan", "inf", "-1", "99999999999", "1e999", "", "oled", "light", "auto", "0", "1", "2", "3", "-0", "x,y,z", "1,2,3,4,5,6,7,8,9,10", "\xff\xfe"]
    for _ in range(rnd.randrange(5, 60)):
        lines.append("%s=%s" % (rnd.choice(keys), rnd.choice(vals)))
    open(os.path.join(appdir, "settings.ini"), "w", encoding="latin-1").write("\n".join(lines))

p = subprocess.Popen(["/usr/lib/wine/wine64", exe], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(7)


def xd(*a):
    subprocess.run(["xdotool"] + [str(x) for x in a], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20)


def alive():
    return subprocess.run(["pgrep", "-f", os.path.basename(exe)], stdout=subprocess.DEVNULL).returncode == 0


win = subprocess.run(["xdotool", "search", "--name", "EarBear"], env=env, capture_output=True, text=True).stdout.split()
if not win:
    print("DEAD at start (no window), ini_mode=%s" % ini_mode)
    sys.exit(1)
wid = win[0]
KEYS = ["space", "Escape", "Return", "BackSpace", "Tab", "Delete", "Left", "Right", "Up", "Down", "ctrl+alt+n", "ctrl+alt+p", "ctrl+alt+space", "ctrl+a", "ctrl+v",
        "ctrl+z", "F1", "F5", "Home", "End", "Prior", "Next", "a", "b", "7", "colon", "slash", "percent", "ctrl+shift+Escape"] + [str(i) for i in range(10)]
log = []
for i in range(events):
    g = subprocess.run(["xdotool", "getwindowgeometry", "--shell", wid], env=env, capture_output=True, text=True).stdout
    d = dict(l.split("=") for l in g.split() if "=" in l)
    X, Y, W, H = int(d.get("X", 0)), int(d.get("Y", 0)), int(d.get("WIDTH", 900)), int(d.get("HEIGHT", 800))
    k = rnd.random()
    x, y = X + rnd.randrange(-20, W + 20), Y + rnd.randrange(-20, H + 20)
    if k < 0.45:
        ev = "click %d,%d" % (x, y); xd("mousemove", x, y, "click", rnd.choice([1, 1, 1, 3, 2]))
    elif k < 0.6:
        x2, y2 = X + rnd.randrange(0, W), Y + rnd.randrange(0, H)
        ev = "drag %d,%d -> %d,%d" % (x, y, x2, y2); xd("mousemove", x, y, "mousedown", 1, "mousemove", x2, y2, "mouseup", 1)
    elif k < 0.7:
        ev = "wheel %d,%d" % (x, y); xd("mousemove", x, y, "click", rnd.choice([4, 5]))
    elif k < 0.85:
        ev = "key"; kk = rnd.choice(KEYS); ev += " " + kk; xd("key", kk)
    elif k < 0.9:
        ev = "type"; xd("type", "".join(rnd.choice("abc 12#%&*()=+/\\") for _ in range(rnd.randrange(1, 40))))
    elif k < 0.93:
        nw, nh = rnd.randrange(100, 1500), rnd.randrange(60, 1000)
        ev = "resize %dx%d" % (nw, nh); xd("windowsize", wid, nw, nh)
    elif k < 0.95:
        ev = "double-click"; xd("mousemove", x, y, "click", "--repeat", 2, "--delay", 40, 1)
    else:
        ev = "rapid x10 at %d,%d" % (x, y); xd("mousemove", x, y, "click", "--repeat", 10, "--delay", 30, 1)
    log.append(ev)
    if i % 25 == 0 and not alive():
        print("DEAD after event %d: %s" % (i, " | ".join(log[-8:])))
        sys.exit(1)
time.sleep(1)
if alive():
    print("ALIVE after %d events (seed %d, ini %s)" % (events, seed, ini_mode))
    xd("key", "ctrl+q")
    time.sleep(1)
    p.kill()
else:
    print("DEAD at the end: %s" % " | ".join(log[-8:]))
    sys.exit(1)
