Build from the repository root using a C11 compiler and POSIX threads.

cc -std=c11 -Wall -Wextra -Wpedantic -pthread src/smoke.c -o smoke
./smoke

Each worker prints its ID once. Both joins must finish before main prints.
evidence/design.md includes the queue design and illustrative hand trace.
evidence/environment.txt records the host used for the saved outputs.

Controlled race and repair

cc -std=c11 -Wall -Wextra -Wpedantic -pthread src/race.c -o race
./race forced
./race repaired

Saved example runs are in evidence/forced.txt and evidence/repaired.txt.
In increment(), readers counts the workers that have copied the counter.
The first worker waits on both_read and temporarily releases mutex. The second
worker can now copy zero. Once readers reaches two, both workers can store
their private value of one. Atomic loads and stores protect individual accesses.
Another worker can still read between the first worker's load and store.

In repaired mode the same mutex stays locked from the load through the store.
The second worker therefore reads one and stores two. Keeping a two-worker
barrier inside an uninterrupted critical section would deadlock: the first
worker would wait for a partner that cannot acquire the lock to reach it.
Both programs treat a pthread error as fatal and report the operation.

These initial outputs were captured on macOS. Linux is the assignment target.

Full project build and execution
From the extracted project root, run make -B. Requirements are a C11 compiler,
POSIX threads, POSIX named semaphores and make. Test scripts also use a POSIX
shell, seq, awk, diff, sed, mktemp and Perl (for the external timeout).

make -B
./smoke
./race forced
./race repaired
mkdir -p review/cv review/sem
./queue cv config/public.cfg review/cv/events.csv
./tracecheck config/public.cfg review/cv/events.csv
./queue sem config/public.cfg review/sem/events.csv
./tracecheck config/public.cfg review/sem/events.csv
sh tests/run.sh review/matrix
sh tests/investigate.sh review/investigations

Use new output paths for each execution. queue creates its trace exclusively;
the test scripts require a new output directory. The queue writes the seven
summary fields to standard output. The checker prints PASS or FAIL and returns
zero or nonzero respectively. The assessed programs are all written in C.
They share only configuration parsing. Named POSIX semaphores are unlinked
immediately after opening and closed after all joins. EINTR retries blocked
semaphore waits and resumes the remaining processing delay. Other thread or
synchronization errors terminate the process with diagnostics.

Source layout
src/ holds the workers, queue, config parser and shared pthread error handling.
checker/ holds the offline replay program. The Makefile builds all executables.
config/ contains six valid inputs and four intentionally invalid inputs.
traces/{cv,sem}/CASE/runN/ contains config.cfg, events.csv, summary.txt,
checker.txt and checker.status. The stress case has five runs in each mode.
traces/invalid/ records rejection output and status for each invalid input.
traces/corrupted/ holds two deliberately edited copies of cv/public/run1:
duplicate inserts and renumbers an ENQ; wrong-result increments a DONE value.
evidence/investigations/ records the two mutation trials and repaired reruns.
The external timeout command is perl -e 'alarm 3; exec @ARGV or die $!'
followed by the executable and arguments. Status 142 is termination by SIGALRM.
evidence/progress.txt contains the existing local commit record.
report.pdf discusses the saved run data. See AI_USE.txt for assistance details.
The captured runs used Darwin and Apple Clang (see evidence/environment.txt).
The Linux target still needs verification on a Linux host.
