CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Werror
CPPFLAGS += -Iinclude
SRC = src/quiz.c src/engine/engine.c src/library/library.c
HEADERS = include/q2quiz/engine.h include/q2quiz/library.h src/library/music_bank.inc src/library/music_extra.inc
quiz: $(SRC) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(SRC) -lsqlite3
check: quiz
	python3 tests/check.py
	python3 tests/glyph_check.py
	python3 tests/musicbrainz_check.py
	python3 tests/wikidata_check.py
	python3 tests/pack_check.py
	python3 tests/import_check.py
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/engine-test tests/engine/check.c src/engine/engine.c
	./build/engine-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/ui-test tests/ui/check.c src/ui/ui.c src/engine/engine.c
	./build/ui-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/state-test tests/state_check.c src/library/state.c -lsqlite3
	python3 tests/run_state.py
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -o build/pack-test tests/pack_native.c src/library/pack.c -lsqlite3
	python3 tests/run_pack.py
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/digest-test tests/digest_check.c src/library/digest.c
	python3 tests/run_digest.py
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -pthread -c src/platform/pack_job.c -o build/pack-job-host.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_POSIX_C_SOURCE=200809L -o build/offline-test tests/offline_check.c src/library/library.c src/engine/engine.c -lsqlite3
	python3 tests/run_offline.py
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_POSIX_C_SOURCE=200809L -o build/music-bank-test tests/music_bank_check.c src/library/library.c src/ui/ui.c src/engine/engine.c -lsqlite3
	./build/music-bank-test
	python3 tests/music_bank_check.py
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -c src/platform/sync_job.c -o build/sync-job-host.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -DQZ_EXPERIMENTAL_GAMEWIFI -c src/platform/sync_job.c -o build/sync-job-experimental-host.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -pthread -o build/network-job-test tests/network_job_check.c src/platform/sync_job.c src/platform/pack_job.c
	./build/network-job-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/mb-test tests/mb_parse.c src/library/mb_parse.c
	./build/mb-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_POSIX_C_SOURCE=200809L -c src/library/sync.c -o build/sync-host.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -c src/platform/net.c -o build/net-host.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -pthread -c src/platform/audio.c -o build/audio-host.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -pthread -o build/cue-test tests/cue_check.c src/platform/audio.c
	./build/cue-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -pthread -DAUDIO_DIR='"$(CURDIR)/build/audio-tmp"' -DQZ_AUDIO_REQUEST='"$(CURDIR)/build/audio-tmp/q2-quiiz.audio"' -DQZ_AUDIO_CAPS='"$(CURDIR)/build/audio-tmp/caps"' -DQZ_Q2VIDEO='"$(CURDIR)/build/audio-tmp/q2video"' -DQZ_FFMPEG='"$(CURDIR)/build/audio-tmp/ffmpeg"' -DQZ_SINK_SOCK='"$(CURDIR)/build/audio-tmp/sink.sock"' -DQZ_CLIP_ROOT='"$(CURDIR)/build/audio-tmp/"' -o build/audio-test tests/audio_check.c src/platform/audio.c
	./build/audio-test
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -c src/platform/cover.c -o build/cover-host.o
clean:
	rm -rf quiz build dist
.PHONY: check clean
include q2.mk
