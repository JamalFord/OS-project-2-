CC = cc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
all: smoke race queue tracecheck

smoke: src/smoke.c src/thread_check.h
	$(CC) $(CFLAGS) -pthread src/smoke.c -o $@
race: src/race.c src/thread_check.h
	$(CC) $(CFLAGS) -pthread src/race.c -o $@
queue: src/queue.c src/config.c src/config.h src/thread_check.h
	$(CC) $(CFLAGS) -pthread src/queue.c src/config.c -o $@
tracecheck: checker/check.c src/config.c src/config.h
	$(CC) $(CFLAGS) checker/check.c src/config.c -o $@

.PHONY: all
