#!/bin/bash
# tests/streaming: the 22 provider registry, exact order, independent Movies + Series catalogs
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"; cd "$ROOT" # asset checks use repo-relative paths

# source guards: unique generation per provider opening, RGB picture program for logos/posters
if grep -q 'F\.gen = 1' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL generation reset to 1"; exit 1; fi
if grep -q 'gfx_alpha_tex' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL alpha-only logo/poster draw"; exit 1; fi
if ! grep -q 'page_poster_act' "$ROOT/src/screens/streamfolders.c" || ! grep -q 'full_poster_act' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL poster pointer targets missing"; exit 1; fi
for f in "$ROOT"/assets/streaming/*.png; do [ -s "$f" ] || { echo "FAIL missing bundled logo $f"; exit 1; }; done
echo "streaming source guards ok"
cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -O1 -g \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" \
  "$ROOT/tests/streaming/test_streaming.c" "$ROOT/src/core/streaming.c" "$ROOT/third_party/cjson/cJSON.c" -lpthread -o "$ROOT/build/streaming_test"
"$ROOT/build/streaming_test"

cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -O1 -g \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" \
  "$ROOT/tests/streaming/test_homeslots_streaming.c" "$ROOT/src/core/homeslots.c" "$ROOT/third_party/cjson/cJSON.c" -lpthread -o "$ROOT/build/streaming_homeslots_test"
"$ROOT/build/streaming_homeslots_test"

cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -Wno-macro-redefined -O1 -g \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" -I"$ROOT" \
  "$ROOT/tests/streaming/test_parallel.c" "$ROOT/third_party/cjson/cJSON.c" -lpthread -o "$ROOT/build/streaming_parallel_test"
"$ROOT/build/streaming_parallel_test"
