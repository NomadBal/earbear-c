# EarBear (C) build. Linux with MinGW-w64 (cross compiler for the exe) and gcc (unit tests).
#   make test [PY=<python> EBPY=<folder of earbear.py>] - unit tests of the pure modules (native gcc, ASan + UBSan)
#   make exe    - cross-compile build/earbearc-<version>.exe (one file, statically linked, no runtime)
#   make check-gfx PY=<python with numpy> EBPY=<folder of earbear.py> - compare gfx.c byte for byte with the Python helpers
#   make check-engine PY=<python with numpy> EBPY=<folder of earbear.py> - compare the sound of engine.c with the Python Engine
#   make clean  - remove build/

VERSION  := 0.2.2.0-b10
CC_WIN   := x86_64-w64-mingw32-gcc
WINDRES  := x86_64-w64-mingw32-windres
OUT      := build

WARN     := -Wall -Wextra -Wshadow
SRC_CORE := src/cycle.c src/pomo.c src/pomo_sound.c src/duck.c src/bear.c src/panel.c src/gfx.c src/rng.c src/fft.c src/engine.c src/app.c src/theme.c src/canvas.c src/view.c src/settings.c src/wavfile.c
SRC_WIN  := src/pomo_win.c src/duck_win.c src/smtc.c src/paths.c src/log.c src/win_text.c src/audio.c src/hotkeys.c src/tray.c src/export.c src/main.c
TESTS    := $(wildcard tests/test_*.c)

.PHONY: FORCE test exe clean check-gfx check-engine fuzz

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

# The sound code runs 20 times a second on every block, so it is built for speed (-O2); everything else for size (-Os, about 8% smaller exe).
FAST     := engine fft rng gfx canvas
WINOBJ   := $(patsubst src/%.c,$(OUT)/win/%.o,$(SRC_CORE) $(SRC_WIN))
CFLAGS_W := -std=gnu11 $(WARN) -municode -mwindows -DEB_VERSION=\"$(VERSION)\"

# The version is compiled into the exe: a changed VERSION must rebuild everything that shows it (it did not, and exes carried an old number).
$(OUT)/version.stamp: FORCE
	@mkdir -p $(OUT)
	@echo '$(VERSION)' | cmp -s - $@ || echo '$(VERSION)' > $@
FORCE:

$(OUT)/win/%.o: src/%.c $(wildcard src/*.h) $(OUT)/version.stamp
	@mkdir -p $(OUT)/win
	$(CC_WIN) $(CFLAGS_W) $(if $(filter $*,$(FAST)),-O2,-Os) -c -o $@ $<

exe: $(WINOBJ) $(OUT)/earbear.res.o
	$(CC_WIN) -s -municode -mwindows -static -o $(OUT)/earbearc-$(VERSION).exe $(WINOBJ) $(OUT)/earbear.res.o \
		-lole32 -loleaut32 -luuid -lwinmm -lgdi32 -luser32 -lshell32 -ladvapi32 -ldwmapi -lcomdlg32 -lm

$(OUT)/earbear.res.o: res/earbear.rc res/earbear.manifest assets/earbear.ico CHANGELOG.txt $(OUT)/version.stamp
	@mkdir -p $(OUT)
	printf '#define EB_VERSION_STR "%s"\n#define EB_ORIG_NAME "earbearc-%s.exe"\n' '$(VERSION)' '$(VERSION)' > $(OUT)/version.inc
	$(WINDRES) -I $(OUT) -I res -O coff -o $@ res/earbear.rc

# Monkey test: random and hostile input on settings, app actions, engine and drawing (ASan + UBSan). make fuzz SEEDS="1 2 3" (each seed about 5 minutes)
SEEDS ?= 1
fuzz:
	@mkdir -p $(OUT)
	gcc -std=gnu11 $(WARN) -g -O1 -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined,float-cast-overflow -o $(OUT)/fuzz_monkey tests/fuzz_monkey.c $(SRC_CORE) -lm
	@for s in $(SEEDS); do $(OUT)/fuzz_monkey $$s 1 || exit 1; done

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
