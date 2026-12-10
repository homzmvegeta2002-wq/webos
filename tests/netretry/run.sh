#!/bin/bash
# tests/netretry/run.sh : Retry-After parser regression (retry_after_note extracted from src/core/net.c,
# the same extraction style as tests/addonstreams; the function is one line by design)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
grep -o 'static void retry_after_note.*' "$ROOT/src/core/net.c" > "$ROOT/build/retry_extract.h"
cc -std=c11 -Wall -Wextra -Werror -g -I"$ROOT/build" \
  "$ROOT/tests/netretry/test_retry.c" \
  -o "$ROOT/build/netretry_test"
"$ROOT/build/netretry_test"
