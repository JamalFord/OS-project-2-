#!/bin/sh
set -eu
out=${1:?usage: sh tests/investigate.sh NEW_DIRECTORY}
mkdir "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for bug in permit result; do
  d="$out/$bug"
  mkdir "$d"
  if [ "$bug" = permit ]; then
    mode=sem
    cp config/tiny.cfg "$d/config.cfg"
    sed '/if (q->sem_mode && sem_post(q->empty))/d' src/queue.c > "$tmp/mutant.c"
  else
    mode=cv
    cp config/public.cfg "$d/config.cfg"
    sed 's/) \* units + j;/) * units + j + 1;/' src/queue.c > "$tmp/mutant.c"
  fi
  # The patch direction is broken copy -> working source.
  diff -u -L intentional-mutant.c -L src/queue.c "$tmp/mutant.c" src/queue.c > "$d/repair.patch" || [ "$?" = 1 ]
  test -s "$d/repair.patch"
  cc -std=c11 -Wall -Wextra -Wpedantic -pthread -Isrc "$tmp/mutant.c" src/config.c -o "$tmp/mutant"
  status=0
  perl -e 'alarm 3; exec @ARGV or die $!' "$tmp/mutant" "$mode" "$d/config.cfg" "$d/mutant.csv" > "$d/mutant-output.txt" 2>&1 || status=$?
  echo "$status" > "$d/mutant.status"
  if [ "$bug" = result ]; then
    [ "$status" = 0 ]
    ./tracecheck "$d/config.cfg" "$d/mutant.csv" > "$d/mutant-check.txt" && exit 1
  else
    [ "$status" = 142 ]
    echo "SIGALRM after 3 seconds; no completed summary or trace." > "$d/observation.txt"
  fi
  ./queue "$mode" "$d/config.cfg" "$d/events.csv" > "$d/repaired-summary.txt"
  ./tracecheck "$d/config.cfg" "$d/events.csv" > "$d/repaired-check.txt"
done
