#!/usr/bin/env bash
# Runs `hx-mitemite --bench-open` N times per path offscreen, each from a cold thumbnail cache, and prints the median
# of every line's milliseconds. Usage: scripts/load-bench.sh <hx-mitemite> <runs> <path>...
set -euo pipefail
bin="$1"; runs="$2"; shift 2
for path in "$@"; do
    echo "== ${path} (${runs} runs, median ms)"
    for ((i = 0; i < runs; i++)); do
        QT_QPA_PLATFORM=offscreen timeout 60 "${bin}" --bench-open "${path}" 2>/dev/null || true
    done | python3 -c '
import re, statistics, sys
rows = {}
for line in sys.stdin:
    m = re.search(r"(\d+) ms", line)
    if m:
        rows.setdefault(re.sub(r"\d+ ms.*", "", line.strip()), []).append(int(m.group(1)))
for k, v in rows.items():
    print(f"  {k:<45} {statistics.median(v):.0f}   runs: {v}")'
done
