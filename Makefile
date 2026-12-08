# EarBear (C) build. Linux with MinGW-w64 (cross compiler for the exe) and gcc (unit tests).
#   make test [PY=<python> EBPY=<folder of earbear.py>] - unit tests of the pure modules (native gcc, ASan + UBSan)
#   make exe    - cross-compile build/earbearc-<version>.exe (one file, statically linked, no runtime)
#   make check-gfx PY=<python with numpy> EBPY=<folder of earbear.py> - compare gfx.c byte for byte with the Python helpers
#   make check-engine PY=<python with numpy> EBPY=<folder of earbear.py> - compare the sound of engine.c with the Python Engine
#   make clean  - remove build/

VERSION  := 0.1.0.0-b12
CC_WIN   := x86_64-w64-mingw32-gcc
WINDRES  := x86_64-w64-mingw32-windres
OUT      := build

WARN     := -Wall -Wextra -Wshadow
WINFLAGS := -O2 -s $(WARN) -municode -mwindows -static -DEB_VERSION=\"$(VERSION)\"
SRC_CORE := src/duck.c src/bear.c src/panel.c src/gfx.c src/rng.c src/fft.c src/engine.c src/app.c src/theme.c src/canvas.c src/view.c src/settings.c src/wavfile.c
SRC_WIN  := src/duck_win.c src/smtc.c src/paths.c src/log.c src/win_text.c src/audio.c src/hotkeys.c src/tray.c src/export.c src/main.c
TESTS    := $(wildcard tests/test_*.c)

.PHONY: test exe clean check-gfx check-engine

# every test file has its own main(); parse_cases.py feeds test_app with the answers of the Python parse_minutes
test:
	@mkdir -p $(OUT)
	@set -e; for t in $(TESTS); do \
		if [ "$$(basename $$t .c)" = test_switch ]; then SAN="-O2"; else SAN="-fsanitize=address,undefined -g"; fi; \
		gcc -std=c99 $(WARN) $$SAN -o $(OUT)/$$(basename $$t .c) $$t $(SRC_CORE) -lm; \
		if [ "$$(basename $$t .c)" = test_app ] && [ -n "$(PY)" ] && [ -n "$(EBPY)" ]; then \
			$(PY) -I tests/parse_cases.py $(EBPY) > $(OUT)/parse_cases.tsv; $(OUT)/test_app $(OUT)/parse_cases.tsv; \
		else $(OUT)/$$(basename $$t .c); fi; \
	done

exe: $(OUT)/earbear.res.o
	$(CC_WIN) -std=gnu11 $(WINFLAGS) -o $(OUT)/earbearc-$(VERSION).exe $(SRC_CORE) $(SRC_WIN) $(OUT)/earbear.res.o \
		-lole32 -loleaut32 -luuid -lwinmm -lgdi32 -luser32 -lshell32 -ladvapi32 -ldwmapi -lcomdlg32 -lm

$(OUT)/earbear.res.o: res/earbear.rc res/earbear.manifest assets/earbear.ico CHANGELOG.txt
	@mkdir -p $(OUT)
	printf '#define EB_VERSION_STR "%s"\n#define EB_ORIG_NAME "earbearc-%s.exe"\n' '$(VERSION)' '$(VERSION)' > $(OUT)/version.inc
	$(WINDRES) -I $(OUT) -I res -O coff -o $@ res/earbear.rc

check-gfx:
	@mkdir -p $(OUT)/gfxdump
	gcc -std=c99 $(WARN) -O2 -o $(OUT)/gfx_dump tools/gfx_dump.c src/gfx.c -lm
	$(OUT)/gfx_dump $(OUT)/gfxdump
	$(PY) -I tools/check_gfx.py $(OUT)/gfxdump $(EBPY)

clean:
	rm -rf $(OUT)

check-engine:
	@mkdir -p $(OUT)/engdump
	gcc -std=c99 $(WARN) -O2 -o $(OUT)/engine_dump tools/engine_dump.c src/engine.c src/rng.c src/fft.c -lm
	$(OUT)/engine_dump $(OUT)/engdump
	$(PY) -I tools/check_engine.py $(OUT)/engdump $(EBPY)
