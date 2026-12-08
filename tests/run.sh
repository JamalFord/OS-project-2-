#!/bin/sh
set -eu
# Run from the project root. A new directory preserves all earlier evidence.
out=${1:?usage: sh tests/run.sh NEW_DIRECTORY}
mkdir "$out"
for mode in cv sem; do
  for name in public personal tiny none few stress; do
    repeats=1
    [ "$name" != stress ] || repeats=5
    for run in $(seq 1 "$repeats"); do
      d="$out/$mode/$name/run$run"
      mkdir -p "$d"
      cp "config/$name.cfg" "$d/config.cfg"
      ./queue "$mode" "$d/config.cfg" "$d/events.csv" > "$d/summary.txt"
      status=0
      ./tracecheck "$d/config.cfg" "$d/events.csv" > "$d/checker.txt" || status=$?
      echo "$status" > "$d/checker.status"
      [ "$status" = 0 ]
      awk -F= 'NR==FNR {if ($1=="jobs") jobs=$2; if ($1=="seed") seed=$2; next}
        {values[$1]=$2}
        END {for(j=1;j<=jobs;j++) sum+=((37*j+11*seed)%1000)*(1+(j+seed)%5)+j;
        exit !(values["jobs"]==jobs && values["produced"]==jobs && values["dequeued"]==jobs &&
        values["completed"]==jobs && values["result_sum"]==sum+0)}' "$d/config.cfg" "$d/summary.txt"
    done
  done
  for cfg in config/invalid-*.cfg; do
    d="$out/invalid/$mode/$(basename "$cfg" .cfg)"
    mkdir -p "$d"
    cp "$cfg" "$d/config.cfg"
    status=0
    ./queue "$mode" "$cfg" "$d/events.csv" > "$d/rejection.txt" 2>&1 || status=$?
    echo "$status" > "$d/exit.status"
    [ "$status" != 0 ] && [ ! -e "$d/events.csv" ] || exit 1
  done
done
source="$out/cv/public/run1"
for defect in duplicate wrong-result; do
  d="$out/corrupted/$defect"
  mkdir -p "$d"
  cp "$source/config.cfg" "$d/config.cfg"
  awk -F, -v defect="$defect" 'BEGIN {OFS=","} NR==1 {print;next}
    { $1=++seq; if (!changed && defect=="wrong-result" && $3=="DONE") {$6++;changed=1}
      print; if (!changed && defect=="duplicate" && $3=="ENQ") {$1=++seq;print;changed=1} }' \
    "$source/events.csv" > "$d/events.csv"
  status=0
  ./tracecheck "$d/config.cfg" "$d/events.csv" > "$d/checker.txt" || status=$?
  echo "$status" > "$d/checker.status"
  [ "$status" != 0 ]
done
echo "Passed 20 valid runs, 8 invalid-config runs and 2 corrupted-trace tests."
