CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Werror
CPPFLAGS += -Iinclude
SRC = src/quiz.c src/engine/engine.c src/library/library.c
HEADERS = include/q2quiz/engine.h include/q2quiz/library.h
quiz: $(SRC) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(SRC) -lsqlite3
check: quiz
	python3 tests/check.py
	$(CC) $(CPPFLAGS) $(CFLAGS) -o /tmp/q2quiz-engine-test tests/engine/check.c src/engine/engine.c
	/tmp/q2quiz-engine-test
	rm -f /tmp/q2quiz-engine-test
clean:
	rm -f quiz
.PHONY: check clean
