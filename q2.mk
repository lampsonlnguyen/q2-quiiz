# Optional device build; uses firmware-compatible sysroot and SQLite library.
SYSROOT ?= $(HOME)/.cache/q2/sysroot
ROOTFS ?=
Q2_CC ?= clang
Q2_LD ?= ld.lld
Q2_FLAGS = --target=mipsel-linux-gnu --sysroot=$(SYSROOT) -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -D_GNU_SOURCE -std=gnu11 -O2 -Wall -Wextra -Iinclude -Ibuild
Q2_SRC = src/platform/q2.c src/platform/crt-q2.c src/ui/ui.c src/engine/engine.c src/library/library.c
Q2_OBJ = $(patsubst %.c,build/q2/%.o,$(Q2_SRC))
Q2_SQLITE ?= build/rootfs/usr/lib/libsqlite3.so.0
CARD = dist/.quiz2
build/glyphs.h: tools/glyphs.py
	python3 tools/glyphs.py
build/q2/%.o: %.c build/glyphs.h
	mkdir -p $(@D)
	$(Q2_CC) $(Q2_FLAGS) -c $< -o $@
$(Q2_SQLITE):
	test -f "$(ROOTFS)"
	unsquashfs -f -d build/rootfs "$(ROOTFS)" usr/lib/libsqlite3.so.0 usr/lib/libsqlite3.so.0.8.6
$(CARD)/q2-quiz2: $(Q2_OBJ) $(Q2_SQLITE)
	mkdir -p $(@D)
	$(Q2_LD) -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 -z noexecstack --hash-style=sysv -o $@ $(Q2_OBJ) $(Q2_SQLITE) $(SYSROOT)/lib/libc.so.6 $(SYSROOT)/lib/libm.so.6 $(SYSROOT)/lib/libpthread.so.0 $(SYSROOT)/lib/libgcc_s.so.1 $(SYSROOT)/lib/ld-linux-mipsn8.so.1
# App ID must match directory and executable; use .quiz2 and q2-quiz2.
q2: $(CARD)/q2-quiz2
	cp q2app $(CARD)/q2app
	cp LICENSE $(CARD)/LICENSE.txt
	cd dist && rm -f q2-quiz2.zip && zip -q q2-quiz2.zip .quiz2/q2-quiz2 .quiz2/q2app .quiz2/LICENSE.txt
.PHONY: q2
