/* tests/diag: regression tests for the JSON parsing the addon flows depend on
   (manifests, catalogs, metadata, streams). Links only cJSON: no curl, no platform. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../third_party/cjson/cJSON.c"
#include "../../third_party/cjson/cJSON.h"

static int fails;

static void check(const char *name, int cond) {
  if (!cond) { fails++; printf("FAIL %s\n", name); }
  else printf("ok %s\n", name);
}

/* an addon manifest: resources, types, idPrefixes, catalogs with extra (old and new form) */
static void test_manifest(void) {
  const char *j = "{"
    "\"id\":\"org.test.addon\","
    "\"name\":\"Test Addon\","
    "\"version\":\"1.0\","
    "\"resources\":[\"catalog\",\"meta\",\"stream\",\"subtitles\"],"
    "\"types\":[\"movie\",\"series\"],"
    "\"idPrefixes\":[\"tt\"],"
    "\"catalogs\":[{"
      "\"id\":\"top\",\"type\":\"movie\",\"name\":\"Top\",\"extra\":[{"
        "\"name\":\"genre\",\"isRequired\":true,\"options\":[\"Action\",\"Comedy\"],\"optionsLimit\":1"
      }]},{"
      "\"id\":\"search\",\"type\":\"movie\",\"name\":\"Search\",\"extraSupported\":[\"search\"],\"extraRequired\":[]"
    }]";
  cJSON *m = cJSON_Parse(j); check("manifest parses", m != NULL);
  if (m) {
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(m, "resources");
    check("manifest has resources array", cJSON_IsArray(res) && cJSON_GetArraySize(res) == 4);
    const cJSON *types = cJSON_GetObjectItemCaseSensitive(m, "types");
    check("manifest has types array", cJSON_IsArray(types) && cJSON_GetArraySize(types) == 2);
    const cJSON *cats = cJSON_GetObjectItemCaseSensitive(m, "catalogs");
    check("manifest has catalogs array", cJSON_IsArray(cats) && cJSON_GetArraySize(cats) == 2);
    const cJSON *c0 = cJSON_GetArrayItem(cats, 0);
    const cJSON *extra0 = cJSON_GetObjectItemCaseSensitive(c0, "extra");
    check("new extra form present", cJSON_IsArray(extra0) && cJSON_GetArraySize(extra0) == 1);
    const cJSON *e0 = cJSON_GetArrayItem(extra0, 0);
    check("extra is required genre", cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(e0, "isRequired")));
    const cJSON *c1 = cJSON_GetArrayItem(cats, 1);
    const cJSON *sup = cJSON_GetObjectItemCaseSensitive(c1, "extraSupported");
    check("legacy extraSupported present", cJSON_IsArray(sup) && cJSON_GetArraySize(sup) == 1);
    check("extraSupported contains search", cJSON_IsString(cJSON_GetArrayItem(sup, 0)) && !strcmp(cJSON_GetArrayItem(sup, 0)->valuestring, "search"));
    cJSON_Delete(m);
  }
}

/* a catalog answer: metas array with id/type/name/poster/background/logo/posterShape */
static void test_catalog(void) {
  const char *j = "{\"metas\":[{"
    "\"id\":\"tt123\",\"type\":\"movie\",\"name\":\"Film\",\"poster\":\"http://x/poster.jpg\","
    "\"background\":\"http://x/bg.jpg\",\"logo\":\"http://x/logo.png\",\"posterShape\":\"landscape\","
    "\"releaseInfo\":\"2024\",\"runtime\":\"110 min\",\"imdbRating\":8.1"
  }],\"hasMore\":true}";
  cJSON *m = cJSON_Parse(j); check("catalog parses", m != NULL);
  if (m) {
    const cJSON *metas = cJSON_GetObjectItemCaseSensitive(m, "metas");
    check("catalog has metas", cJSON_IsArray(metas) && cJSON_GetArraySize(metas) == 1);
    const cJSON *me = cJSON_GetArrayItem(metas, 0);
    check("meta id", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(me, "id")) && !strcmp(cJSON_GetObjectItemCaseSensitive(me, "id")->valuestring, "tt123"));
    check("meta type", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(me, "type")) && !strcmp(cJSON_GetObjectItemCaseSensitive(me, "type")->valuestring, "movie"));
    check("meta posterShape landscape", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(me, "posterShape")) && !strcmp(cJSON_GetObjectItemCaseSensitive(me, "posterShape")->valuestring, "landscape"));
    const cJSON *ir = cJSON_GetObjectItemCaseSensitive(me, "imdbRating");
    check("meta imdbRating number", cJSON_IsNumber(ir) && ir->valuedouble == 8.1);
    const cJSON *hm = cJSON_GetObjectItemCaseSensitive(m, "hasMore");
    check("hasMore true", cJSON_IsBool(hm) && cJSON_IsTrue(hm));
    cJSON_Delete(m);
  }
}

/* an empty catalog answer (addon no longer serves this list) */
static void test_catalog_empty(void) {
  const char *j = "{\"metas\":[]}";
  cJSON *m = cJSON_Parse(j); check("empty catalog parses", m != NULL);
  if (m) {
    const cJSON *metas = cJSON_GetObjectItemCaseSensitive(m, "metas");
    check("empty metas array size 0", cJSON_IsArray(metas) && cJSON_GetArraySize(metas) == 0);
    cJSON_Delete(m);
  }
}

/* a metadata answer: {"meta": {..., videos:[...]}} */
static void test_meta(void) {
  const char *j = "{\"meta\":{"
    "\"id\":\"tt123\",\"type\":\"series\",\"name\":\"Show\",\"poster\":\"http://x/p.jpg\","
    "\"videos\":[{\"id\":\"tt123:1:1\",\"season\":1,\"episode\":1,\"name\":\"Pilot\",\"released\":\"2024-01-01\"}],"
    "\"streams\":[{\"url\":\"http://x/stream.m3u8\",\"name\":\"1080p\",\"behaviorHints\":{\"videoSize\":1234567890,\"videoHash\":\"abcd\"}}]"
  "}}";
  cJSON *m = cJSON_Parse(j); check("meta parses", m != NULL);
  if (m) {
    const cJSON *meta = cJSON_GetObjectItemCaseSensitive(m, "meta");
    check("meta object present", cJSON_IsObject(meta));
    check("meta id", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(meta, "id")) && !strcmp(cJSON_GetObjectItemCaseSensitive(meta, "id")->valuestring, "tt123"));
    const cJSON *videos = cJSON_GetObjectItemCaseSensitive(meta, "videos");
    check("meta videos array size 1", cJSON_IsArray(videos) && cJSON_GetArraySize(videos) == 1);
    const cJSON *v0 = cJSON_GetArrayItem(videos, 0);
    check("video id", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(v0, "id")) && !strcmp(cJSON_GetObjectItemCaseSensitive(v0, "id")->valuestring, "tt123:1:1"));
    const cJSON *streams = cJSON_GetObjectItemCaseSensitive(meta, "streams");
    check("meta streams array size 1", cJSON_IsArray(streams) && cJSON_GetArraySize(streams) == 1);
    const cJSON *s0 = cJSON_GetArrayItem(streams, 0);
    check("stream url", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(s0, "url")) && !strcmp(cJSON_GetObjectItemCaseSensitive(s0, "url")->valuestring, "http://x/stream.m3u8"));
    const cJSON *bh = cJSON_GetObjectItemCaseSensitive(s0, "behaviorHints");
    check("videoSize as string number", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(bh, "videoSize")) && !strcmp(cJSON_GetObjectItemCaseSensitive(bh, "videoSize")->valuestring, "1234567890"));
    cJSON_Delete(m);
  }
}

/* a streams answer: {"streams":[...]} with subtitles and proxyHeaders */
static void test_streams(void) {
  const char *j = "{\"streams\":[{"
    "\"url\":\"magnet:?xt=urn:btih:aaaabbbbccccddddeeeeffff0000111122223333&tr=http://tracker/announce\","
    "\"name\":\"Torrent 1080p\",\"description\":\"title\",\"infoHash\":\"aaaabbbbccccddddeeeeffff0000111122223333\",\"fileIdx\":0,"
    "\"subtitles\":[{\"lang\":\"eng\",\"url\":\"http://x/sub.srt\",\"label\":\"English\"}],"
    "\"behaviorHints\":{\"notWebReady\":true,\"bingeGroup\":\"show-s1\",\"proxyHeaders\":{\"request\":{\"User-Agent\":\"x\"}}}"
  }]}";
  cJSON *m = cJSON_Parse(j); check("streams parses", m != NULL);
  if (m) {
    const cJSON *streams = cJSON_GetObjectItemCaseSensitive(m, "streams");
    check("streams array size 1", cJSON_IsArray(streams) && cJSON_GetArraySize(streams) == 1);
    const cJSON *s0 = cJSON_GetArrayItem(streams, 0);
    check("stream url magnet", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(s0, "url")) && !strncmp(cJSON_GetObjectItemCaseSensitive(s0, "url")->valuestring, "magnet:", 7));
    const cJSON *subs = cJSON_GetObjectItemCaseSensitive(s0, "subtitles");
    check("subtitles array size 1", cJSON_IsArray(subs) && cJSON_GetArraySize(subs) == 1);
    const cJSON *sub0 = cJSON_GetArrayItem(subs, 0);
    check("subtitle lang", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(sub0, "lang")) && !strcmp(cJSON_GetObjectItemCaseSensitive(sub0, "lang")->valuestring, "eng"));
    const cJSON *bh = cJSON_GetObjectItemCaseSensitive(s0, "behaviorHints");
    check("notWebReady true", cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(bh, "notWebReady")));
    const cJSON *ph = cJSON_GetObjectItemCaseSensitive(bh, "proxyHeaders");
    check("proxyHeaders.request present", cJSON_IsObject(ph) && cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(ph, "request")));
    cJSON_Delete(m);
  }
}

/* a stream with externalUrl (played on another device, never here) */
static void test_stream_external(void) {
  const char *j = "{\"streams\":[{\"externalUrl\":\"stremio:///play/tt123\",\"name\":\"Open elsewhere\"}]}";
  cJSON *m = cJSON_Parse(j); check("external stream parses", m != NULL);
  if (m) {
    const cJSON *streams = cJSON_GetObjectItemCaseSensitive(m, "streams");
    const cJSON *s0 = cJSON_GetArrayItem(streams, 0);
    check("externalUrl present", cJSON_IsString(cJSON_GetObjectItemCaseSensitive(s0, "externalUrl")) && !strncmp(cJSON_GetObjectItemCaseSensitive(s0, "externalUrl")->valuestring, "stremio://", 10));
    cJSON_Delete(m);
  }
}

/* malformed / non-JSON answers must not crash the parser */
static void test_malformed(void) {
  check("empty string parses NULL", cJSON_Parse("") == NULL);
  check("garbage parses NULL", cJSON_Parse("not json at all") == NULL);
  check("bare number parses", cJSON_Parse("42") != NULL);
  const cJSON *n = cJSON_Parse("42"); if (n) { check("bare number value 42", cJSON_IsNumber(n) && n->valueint == 42); cJSON_Delete(n); }
}

/* a very deep nesting must be rejected (cJSON nesting limit) rather than overflow */
static void test_depth(void) {
  char *deep = malloc(20000); int o = 0;
  for (int i = 0; i < 4000; i++) o += sprintf(deep + o, "[");
  for (int i = 0; i < 4000; i++) o += sprintf(deep + o, "]");
  deep[o] = 0;
  check("deep nesting rejected", cJSON_Parse(deep) == NULL);
  free(deep);
}

int main(void) {
  test_manifest();
  test_catalog();
  test_catalog_empty();
  test_meta();
  test_streams();
  test_stream_external();
  test_malformed();
  test_depth();
  printf(fails ? "%d failed\n" : "all ok\n", fails);
  return fails ? 1 : 0;
}
