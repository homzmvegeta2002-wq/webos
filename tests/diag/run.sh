#!/bin/bash
# tests/diag/run.sh : JSON parsing regression tests for the addon response shapes
# (manifests, catalogs, metadata, streams). Links only cJSON: no curl, no platform.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -g -fsanitize=address,undefined \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" \
  "$ROOT/tests/diag/test_parse.c" \
  -o "$ROOT/build/diag_parse_test"
"$ROOT/build/diag_parse_test"
