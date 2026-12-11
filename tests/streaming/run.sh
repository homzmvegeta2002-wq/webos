#!/bin/bash
# tests/streaming: the 22 provider registry, exact order, independent Movies + Series catalogs
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"; cd "$ROOT" # asset checks use repo-relative paths

# source guards: unique generation per provider opening, RGB picture program for logos/posters
if grep -q 'F\.gen = 1' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL generation reset to 1"; exit 1; fi
if grep -q 'gfx_alpha_tex' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL alpha-only logo/poster draw"; exit 1; fi
if ! grep -q 'page_poster_act' "$ROOT/src/screens/streamfolders.c" || ! grep -q 'full_poster_act' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL poster pointer targets missing"; exit 1; fi
if ! grep -q 'int dn = PTR.down; PTR.down = 0;' "$ROOT/src/core/app.c"; then echo "FAIL pointer release must clear the press state before the dedupe window eats it"; exit 1; fi
if ! grep -q 'Hit fired = PTR.act' "$ROOT/src/core/app.c"; then echo "FAIL pointer release must consume (null) the fired act hit"; exit 1; fi
if ! grep -q 'F.mode = 0; F.row = F.fullRow; F.col = -1;' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL full-category Back must reset the page focus"; exit 1; fi
if ! grep -q 'app_overlay != &screen) return;' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL detached provider page must not draw/tick over the title page"; exit 1; fi
if ! grep -q '!F.open || app_overlay != &screen' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL provider page draw must be gated on being the active overlay"; exit 1; fi
if grep -q 'hero_bg\|draw_hero\|F.heroUrl' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL provider page hero backdrop must be removed"; exit 1; fi
if ! grep -q 'F.logoUrl' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL provider page header must show its bundled logo"; exit 1; fi
if grep -q 'KAPT_COLLECTION\|streaming_kaptain\|/lists/' "$ROOT/src/core/streaming.c"; then echo "FAIL kaptain community-list integration must not remain"; exit 1; fi
if ! grep -q 'flixpatrol' "$ROOT/src/core/streaming.c" || ! grep -q 'sb_catalog(&F.cats' "$ROOT/src/screens/streamfolders.c"; then echo "FAIL aiometadata top10 integration missing"; exit 1; fi
if ! grep -q '0.92f' "$ROOT/src/screens/board.c"; then echo "FAIL provider logos must contain-fit into an inset box (corner clipping)"; exit 1; fi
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
