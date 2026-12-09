#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "core/net.h"
#include "src/core/streaming.c"

void sb_fill_item(Item *it, const cJSON *m, const char *type) { (void)type; memset(it, 0, sizeof *it); snprintf(it->id, sizeof it->id, "%s", js_str(m, "id", "")); snprintf(it->name, sizeof it->name, "%s", js_str(m, "name", js_str(m, "title", ""))); snprintf(it->type, sizeof it->type, "%s", type ? type : ""); }
void itemlist_free(ItemList *l) { if (l) { free(l->items); free(l); } }
int tmdb_has_key(void) { return 1; }
int tmdb_call_any(const char *path, char *url, size_t ucap, char *hdr, size_t hcap) { snprintf(url, ucap, "%s", path); if (hcap) hdr[0] = 0; return 1; }
unsigned net_file(const char *path, NetCb cb, void *ud) { (void)path; (void)cb; (void)ud; return 0; }
unsigned char *cache_read(const char *key, long maxAgeSec, size_t *len) { (void)key; (void)maxAgeSec; if (len) *len = 0; return NULL; }
void cache_write(const char *key, const unsigned char *data, size_t len) { (void)key; (void)data; (void)len; }

static unsigned char *reply(const char *s, size_t *len) { unsigned char *b = (unsigned char *)malloc(strlen(s) + 1); strcpy((char *)b, s); *len = strlen(s); return b; }
static void delay_ms(int ms) { struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L }; nanosleep(&ts, NULL); }

unsigned char *net_fetch_sync_hdr(const char *url, const char *extraHeader, size_t *len, int *status, int timeoutMs) {
  (void)extraHeader; (void)timeoutMs; if (status) *status = 200;
  if (strstr(url, "/watch/providers/movie")) {
    char buf[8192]; strcpy(buf, "{\"results\":[");
    for (int i = 0; i < 24; i++) { char one[128]; snprintf(one, sizeof one, "%s{\"provider_id\":8,\"provider_name\":\"Netflix\",\"display_priorities\":{}}", i ? "," : ""); strcat(buf, one); }
    /* regions are added per-provider below via a second provider entry trick: use priorities object built dynamically */
    buf[0] = 0;
    strcpy(buf, "{\"results\":[{\"provider_id\":8,\"provider_name\":\"Netflix\",\"display_priorities\":{");
    for (int i = 0; i < 24; i++) { char one[16]; snprintf(one, sizeof one, "%s\"R%02d\":1", i ? "," : "", i); strcat(buf, one); }
    strcat(buf, "}}]}");
    return reply(buf, len);
  }
  if (strstr(url, "/watch/providers/tv")) return reply("{\"results\":[]}", len);
  if (strstr(url, "/discover/movie")) { delay_ms(60); return reply("{\"results\":[{\"id\":1,\"title\":\"Film One\",\"release_date\":\"2024-01-01\",\"popularity\":10,\"vote_average\":8,\"vote_count\":20},{\"id\":2,\"title\":\"Film Two\",\"release_date\":\"2023-01-01\",\"popularity\":9,\"vote_average\":7,\"vote_count\":10}]}", len); }
  if (strstr(url, "/movie/1/external_ids")) return reply("{\"imdb_id\":\"tt0001\"}", len);
  if (strstr(url, "/movie/2/external_ids")) return reply("{\"imdb_id\":\"tt0002\"}", len);
  return reply("{}", len);
}

static int interim_calls, interim_n;
static void on_progress(ItemList *l, void *ud) { (void)ud; interim_calls++; interim_n = l ? l->n : -1; if (l) itemlist_free(l); }

int main(void) {
  StreamReq r; memset(&r, 0, sizeof r); r.svc = &SERVICES[0]; r.progress = on_progress;
  snprintf(r.type, sizeof r.type, "movie"); snprintf(r.kind, sizeof r.kind, "popular");
  snprintf(r.cacheKey, sizeof r.cacheKey, "mock-parallel");
  struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
  int cached = 0, total = 0; ItemList *l = streaming_work(&r, &cached, &total);
  clock_gettime(CLOCK_MONOTONIC, &b);
  double elapsed = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
  int fails = 0;
  if (!l || l->n != 2) { printf("FAIL parallel results n=%d\n", l ? l->n : -1); fails++; }
  if (elapsed >= 1.0) { printf("FAIL parallel too slow %.3fs (sequential would be ~1.44s)\n", elapsed); fails++; }
  if (interim_calls < 1 || interim_n != 2) { printf("FAIL interim progressive delivery calls=%d n=%d\n", interim_calls, interim_n); fails++; }
  printf("parallel discover: 24 regions x 60ms in %.3fs, %d deduped titles, %d interim delivery\n", elapsed, l ? l->n : -1, interim_calls);
  /* duplicate in-flight / cache-key guard: second identical work call must not hang and must return same titles */
  { int c2 = 0, t2 = 0; ItemList *l2 = streaming_work(&r, &c2, &t2); if (!l2 || l2->n != 2) { printf("FAIL second load\n"); fails++; } if (l2) itemlist_free(l2); }
  if (l) itemlist_free(l);
  if (fails) return 1;
  printf("parallel ok\n"); return 0;
}
