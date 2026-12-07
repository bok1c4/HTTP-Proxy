#!/usr/bin/env bash
# End-to-end test: starts bin/main with two hops, sends requests to the
# first hop with curl and checks what comes back through the chain.
# Run from the repository root after `make`.
set -euo pipefail

BIN=./bin/main
LOG=$(mktemp)
trap 'kill "$PID" 2>/dev/null || true; rm -f "$LOG"' EXIT

# The program asks for the number of hops on stdin.
echo 2 | "$BIN" >"$LOG" 2>&1 &
PID=$!

# The third line of output lists the generated ports, first hop first.
FIRST=""
for _ in $(seq 1 50); do
  FIRST=$(sed -n '3s/^\([0-9][0-9]*\) .*/\1/p' "$LOG")
  if [ -n "$FIRST" ] && grep -q "Proxy: $FIRST->" "$LOG"; then break; fi
  sleep 0.1
done
if [ -z "$FIRST" ]; then
  echo "could not read the first hop's port" >&2
  cat "$LOG" >&2
  exit 1
fi

fail=0
check() { # path expected-status expected-text
  local body status
  body=$(curl -sS -m 5 -o - -w '\n%{http_code}' "http://127.0.0.1:$FIRST$1")
  status=${body##*$'\n'}
  if [ "$status" != "$2" ] || ! grep -q "$3" <<<"$body"; then
    echo "FAIL $1: status $status, expected $2 with '$3'" >&2
    fail=1
  else
    echo "ok   $1 -> $status"
  fi
}

check /         200 "Welcome to My Custom Page"
check /about    200 "<html"
check /contact  200 "<html"
check /missing  404 "<html"

if [ "$fail" -ne 0 ]; then
  cat "$LOG" >&2
  exit 1
fi
# Both hops carried the requests.
grep -c "PROXY Server: Client connected!" "$LOG" | grep -qx 8 || {
  echo "expected 8 hop connections (4 requests x 2 hops)" >&2
  cat "$LOG" >&2
  exit 1
}
echo "e2e passed"
