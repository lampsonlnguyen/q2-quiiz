# Optional device build; uses firmware-compatible sysroot and SQLite library.
SYSROOT ?= $(HOME)/.cache/q2/sysroot
ROOTFS ?=
Q2_CC ?= clang
Q2_LD ?= ld.lld
Q2_FLAGS = --target=mipsel-linux-gnu --sysroot=$(SYSROOT) -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -D_GNU_SOURCE -std=gnu11 -O2 -Wall -Wextra -Iinclude -Ibuild -DQZ_VERSION=\"$(shell tr -d ' \n' < VERSION)\"
Q2_GAMEWIFI ?= 0
ifeq ($(Q2_GAMEWIFI),1)
Q2_FLAGS += -DQZ_EXPERIMENTAL_GAMEWIFI
endif
Q2_SRC = src/library/digest.c src/platform/pack_job.c src/library/pack.c src/library/state.c src/platform/sync_job.c src/platform/net.c src/library/sync.c src/library/mb_parse.c src/platform/cover.c src/platform/audio.c src/platform/q2.c src/platform/crt-q2.c src/ui/ui.c src/engine/engine.c src/library/library.c
Q2_OBJ = $(patsubst %.c,build/q2/%.o,$(Q2_SRC))
Q2_SQLITE ?= build/rootfs/usr/lib/libsqlite3.so.0
Q2_CURL ?= build/rootfs/usr/lib/libcurl.so.4
CARD = dist/.quiiz
build/glyphs.h: tools/glyphs.py
	python3 tools/glyphs.py
build/title.h: tools/title.py assets/emblem.png
	python3 tools/title.py
build/uifont.h: tools/uifont.py
	python3 tools/uifont.py
build/q2/src/platform/q2.o: build/title.h build/uifont.h VERSION
build/q2/src/library/library.o: src/library/music_bank.inc src/library/music_extra.inc
build/q2/%.o: %.c build/glyphs.h
	mkdir -p $(@D)
	$(Q2_CC) $(Q2_FLAGS) -c $< -o $@
$(Q2_SQLITE):
	test -f "$(ROOTFS)"
	unsquashfs -f -d build/rootfs "$(ROOTFS)" usr/lib/libsqlite3.so.0 usr/lib/libsqlite3.so.0.8.6
$(Q2_CURL):
	test -f "$(ROOTFS)"
	unsquashfs -f -d build/rootfs "$(ROOTFS)" usr/lib/libcurl.so.4 usr/lib/libcurl.so.4.7.0
$(CARD)/q2-quiiz: $(Q2_OBJ) $(Q2_SQLITE) $(Q2_CURL)
	mkdir -p $(@D)
	$(Q2_LD) -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 -z noexecstack --hash-style=sysv -o $@ $(Q2_OBJ) $(Q2_SQLITE) $(Q2_CURL) $(SYSROOT)/lib/libc.so.6 $(SYSROOT)/lib/libm.so.6 $(SYSROOT)/lib/libpthread.so.0 $(SYSROOT)/lib/libgcc_s.so.1 $(SYSROOT)/lib/ld-linux-mipsn8.so.1
# App ID must match directory and executable; use .quiiz and q2-quiiz.
q2: $(CARD)/q2-quiiz
	cp q2app $(CARD)/q2app
	cp LICENSE $(CARD)/LICENSE.txt
	python3 tools/icons.py $(CARD)
	cd dist && rm -f quiiz.zip && zip -q quiiz.zip .quiiz/q2-quiiz .quiiz/q2app .quiiz/LICENSE.txt .quiiz/icon.png .quiiz/icon-40.png .quiiz/pane.png
.PHONY: q2
