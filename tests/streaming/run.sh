#!/bin/bash
# tests/streaming: the 22 provider registry, exact order, independent Movies + Series catalogs
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -O1 -g \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" \
  "$ROOT/tests/streaming/test_streaming.c" "$ROOT/src/core/streaming.c" "$ROOT/third_party/cjson/cJSON.c" -lpthread -o "$ROOT/build/streaming_test"
"$ROOT/build/streaming_test"

cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -O1 -g \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" \
  "$ROOT/tests/streaming/test_homeslots_streaming.c" "$ROOT/src/core/homeslots.c" "$ROOT/third_party/cjson/cJSON.c" -lpthread -o "$ROOT/build/streaming_homeslots_test"
"$ROOT/build/streaming_homeslots_test"
