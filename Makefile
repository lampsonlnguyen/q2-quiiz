CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Werror
quiz: src/quiz.c
	$(CC) $(CFLAGS) -o $@ $< -lsqlite3
check: quiz
	python3 tests/check.py
clean:
	rm -f quiz
.PHONY: check clean
