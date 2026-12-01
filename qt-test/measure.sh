#!/usr/bin/env bash
# usage: measure.sh <label> <delay-sec> -- cmd args...
label=$1; delay=$2; shift 3
"$@" >/dev/null 2>&1 &
pid=$!
sleep "$delay"
if ! kill -0 $pid 2>/dev/null; then echo "$label: process exited early"; exit 1; fi
heap=$(awk '/\[heap\]/{h=1;next} h&&/^Rss:/{print $2; exit}' /proc/$pid/smaps)
awk -v label="$label" -v heap="${heap:-0}" '
  FILENAME ~ /rollup/ { v[$1]=$2 }
  FILENAME ~ /status/ { v[$1]=$2 }
  END { printf "%-30s RSS %6.1f | PSS %6.1f | PrivDirty %6.1f | Anon %6.1f | [heap] %6.1f | HWM %6.1f MB | thr %s\n",
        label, v["Rss:"]/1024, v["Pss:"]/1024, v["Private_Dirty:"]/1024, v["Anonymous:"]/1024, heap/1024, v["VmHWM:"]/1024, v["Threads:"] }
' /proc/$pid/smaps_rollup /proc/$pid/status
kill $pid 2>/dev/null; wait $pid 2>/dev/null
exit 0
