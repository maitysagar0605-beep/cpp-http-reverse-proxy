#!/usr/bin/env bash
set -euo pipefail

URL="${1:-http://127.0.0.1:8080/}"
REQUESTS="${2:-500}"
CONCURRENCY="${3:-20}"

echo "=== Reverse Proxy Benchmark ==="
echo "Target      : $URL"
echo "Requests    : $REQUESTS"
echo "Concurrency : $CONCURRENCY"
echo "-------------------------------"

if command -v wrk >/dev/null 2>&1; then
    wrk -t4 -c"$CONCURRENCY" -d10s "$URL"
elif command -v ab >/dev/null 2>&1; then
    ab -n "$REQUESTS" -c "$CONCURRENCY" -k "$URL"
else
    echo "Neither 'wrk' nor 'ab' found; running sequential curl sample (10 requests)..."
    for i in $(seq 1 10); do
        curl -s "$URL"
    done
fi