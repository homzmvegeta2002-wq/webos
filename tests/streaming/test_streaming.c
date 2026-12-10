#include "core/streaming.h"
#include "core/net.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const ORDER[SB_STREAMING_SERVICES] = {
  "Netflix", "Prime Video", "Disney+", "HBO Max", "Apple TV+", "Paramount+", "Hulu", "Peacock", "Crunchyroll", "Starz", "AMC+", "Crave", "Criterion", "Curiosity Stream", "Discovery+", "Hayu", "Magellan", "MGM+", "Mubi", "Pluto TV", "Shudder", "Tubi TV"
};
static int fails, checks;
#define CHECK(c,m) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", m); } } while (0)
#define CATS_MAX 64

void sb_fill_item(Item *it, const cJSON *m, const char *type) { (void)m; (void)type; memset(it, 0, sizeof *it); }
void itemlist_free(ItemList *l) { if (l) { free(l->items); free(l); } }
int tmdb_has_key(void) { return 0; }
int tmdb_call_any(const char *path, char *url, size_t ucap, char *hdr, size_t hcap) { (void)path; (void)url; (void)ucap; (void)hdr; (void)hcap; return 0; }
unsigned char *net_fetch_sync_hdr(const char *url, const char *extraHeader, size_t *len, int *status, int timeoutMs) { (void)url; (void)extraHeader; (void)timeoutMs; if (len) *len = 0; if (status) *status = 0; return NULL; }
unsigned net_file(const char *path, NetCb cb, void *ud) { (void)path; (void)cb; (void)ud; return 0; }
unsigned char *cache_read(const char *key, long maxAgeSec, size_t *len) { (void)key; (void)maxAgeSec; if (len) *len = 0; return NULL; }
void cache_write(const char *key, const unsigned char *data, size_t len) { (void)key; (void)data; (void)len; }

static int has_cat(const StreamingCategory *c, int n, const char *name) { for (int i = 0; i < n; i++) if (!strcmp(c[i].name, name)) return 1; return 0; }

int main(void) {
  StreamingCategory cats[CATS_MAX]; CatalogDef d; char fid[64], slug[32];
  CHECK(streaming_service_count() == 22, "22 services");
  for (int i = 0; i < SB_STREAMING_SERVICES; i++) {
    CHECK(!strcmp(streaming_service_name(i), ORDER[i]), ORDER[i]);
    CHECK(streaming_service_slug(i)[0] && streaming_service_logo(i)[0], "slug + logo");
    CHECK(streaming_folder_id(streaming_service_slug(i), fid, sizeof fid) && streaming_folder_slug(fid, slug, sizeof slug) && !strcmp(slug, streaming_service_slug(i)), "folder id round trip");
    int n = streaming_categories(streaming_service_slug(i), cats, CATS_MAX);
    CHECK(n > 0, "catalog categories");
    int movies = has_cat(cats, n, "Popular Movies"), series = has_cat(cats, n, "Popular Series");
    CHECK((movies && has_cat(cats, n, "New Movies") && has_cat(cats, n, "Top Rated Movies")) || !movies, "movie categories");
    CHECK((series && has_cat(cats, n, "New Series") && has_cat(cats, n, "Top Rated Series")) || !series, "series categories");
    for (int k = 0; k < n; k++) {
      CHECK(streaming_category_def(streaming_service_slug(i), &cats[k], &d), "def built");
      CHECK((!strcmp(cats[k].kind, "top10") && strstr(d.url, "flixpatrol.")) || (streaming_is(d.url) && strstr(d.url, streaming_service_slug(i))), "provider-specific url");
      CHECK(strstr(d.title, streaming_service_name(i)) && strstr(d.title, cats[k].name), "def title");
    }
  }
  CHECK(streaming_card_h(1600.0f) == 900.0f && streaming_card_h(500.0f) == 281.25f, "provider cards exactly 16:9");
  CHECK(!streaming_folder_slug("tt1234567", slug, sizeof slug), "movie id is not a folder");
  CHECK(streaming_folder_slug("sfolder:netflix", slug, sizeof slug) && !strcmp(slug, "netflix"), "folder id parses");
  for (int i = 0; i < SB_STREAMING_SERVICES; i++) {
    const char *rel = streaming_service_logo(i); CHECK(!strncmp(rel, "streaming/", 10), "bundled logo path (no CDN)");
    char path[160]; snprintf(path, sizeof path, "assets/%s", rel); FILE *f = fopen(path, "rb"); CHECK(f != NULL, "bundled logo asset exists");
    if (f) { unsigned char hdr[24]; CHECK(fread(hdr, 1, sizeof hdr, f) == sizeof hdr && !memcmp(hdr, "\x89PNG\r\n\x1a\n", 8), "bundled logo is a PNG"); fclose(f); } }
  { /* bundled crops: Netflix content is tall, Peacock is a wide wordmark */
    unsigned char h1[24], h2[24]; FILE *f = fopen("assets/streaming/netflix.png", "rb"); CHECK(f && fread(h1, 1, 24, f) == 24, "netflix png readable"); if (f) fclose(f);
    f = fopen("assets/streaming/peacock.png", "rb"); CHECK(f && fread(h2, 1, 24, f) == 24, "peacock png readable"); if (f) fclose(f);
    long nw = (h1[16] << 24) | (h1[17] << 16) | (h1[18] << 8) | h1[19], nh = (h1[20] << 24) | (h1[21] << 16) | (h1[22] << 8) | h1[23];
    long pw2 = (h2[16] << 24) | (h2[17] << 16) | (h2[18] << 8) | h2[19], ph2 = (h2[20] << 24) | (h2[21] << 16) | (h2[22] << 8) | h2[23];
    CHECK(nw < nh, "Netflix content is tall (fills card height)"); CHECK(pw2 > 2 * ph2, "Peacock content is a wide wordmark (fills card width)"); }
  int netflix = streaming_categories("netflix", cats, CATS_MAX);
  { static const char *const FIRST6[] = { "New Movies", "New Series", "Popular Movies", "Popular Series", "Top Rated Movies", "Top Rated Series" };
    for (int i = 0; i < 6; i++) CHECK(i < netflix && !strcmp(cats[i].name, FIRST6[i]), "provider page category order"); }
  { static const char *const NEED[] = { "New Movies", "New Series", "Popular Movies", "Popular Series", "Top Rated Movies", "Top Rated Series", "Action Movies", "Action Series", "Adventure Movies", "Animation Movies", "Comedy Movies", "Crime Series", "Documentary Movies", "Drama Series", "Family Movies", "Fantasy Movies", "History Movies", "Horror Movies", "Mystery Series", "Reality Series", "Romance Movies", "Romantic Comedy Movies", "Science Fiction Movies", "Thriller Movies", "War Movies", "Western Series" };
    for (unsigned i = 0; i < sizeof NEED / sizeof *NEED; i++) CHECK(has_cat(cats, netflix, NEED[i]), NEED[i]); }
  CHECK(has_cat(cats, netflix, "Action Movies") && has_cat(cats, netflix, "Action Series") && has_cat(cats, netflix, "Western Movies") && has_cat(cats, netflix, "Western Series"), "genre coverage");
  int criterion = streaming_categories("criterion", cats, CATS_MAX); CHECK(!has_cat(cats, criterion, "Popular Series"), "no invented Criterion series");
  int hayu = streaming_categories("hayu", cats, CATS_MAX); CHECK(!has_cat(cats, hayu, "Popular Movies"), "no invented Hayu movies");
  int mubi = streaming_categories("mubi", cats, CATS_MAX); CHECK(!has_cat(cats, mubi, "Popular Series"), "no invented Mubi series");
  { /* AIOMetadata Top 10 (FlixPatrol US): an extra labelled section for the 10 advertised providers only */
    static const char *const TEN[] = { "netflix", "prime-video", "disney-plus", "hbo-max", "apple-tv-plus", "paramount-plus", "hulu", "peacock", "crunchyroll", "discovery-plus" };
    static const char *const NOTTEN[] = { "starz", "amc-plus", "crave", "criterion", "curiosity-stream", "hayu", "magellan", "mgm-plus", "mubi", "pluto-tv", "shudder", "tubi-tv" };
    for (unsigned k = 0; k < sizeof TEN / sizeof *TEN; k++) {
      int n = streaming_categories(TEN[k], cats, CATS_MAX);
      CHECK(n > 7 && !strcmp(cats[6].name, "Top 10 Movies") && !strcmp(cats[6].kind, "top10") && !strcmp(cats[6].type, "movie"), "top10 movies after top rated");
      CHECK(n > 7 && !strcmp(cats[7].name, "Top 10 Series") && !strcmp(cats[7].kind, "top10") && !strcmp(cats[7].type, "series"), "top10 series after top rated");
      for (int j = 6; j < 8; j++) { CHECK(streaming_category_def(TEN[k], &cats[j], &d), "top10 def built"); CHECK(!streaming_is(d.url) && strstr(d.url, "/catalog/") && strstr(d.url, "flixpatrol.") && strstr(d.url, ".us.") && strstr(d.url, "genre=None"), "top10 is an add-on catalog url");
        CHECK(strstr(d.title, "Top 10"), "top10 labelled in def title"); } }
    for (unsigned k = 0; k < sizeof NOTTEN / sizeof *NOTTEN; k++) { int n = streaming_categories(NOTTEN[k], cats, CATS_MAX), found = 0; for (int j = 0; j < n; j++) if (!strcmp(cats[j].kind, "top10")) found = 1; CHECK(!found, "no top10 for unadvertised provider"); }
    int pn = streaming_categories("prime-video", cats, CATS_MAX); CHECK(pn > 6 && streaming_category_def("prime-video", &cats[6], &d) && strstr(d.url, "flixpatrol.amazon-prime.us.movie"), "prime token mapping"); }
  if (fails) printf("%d of %d checks failed\n", fails, checks); else printf("all ok (%d checks)\n", checks); return fails != 0;
}
