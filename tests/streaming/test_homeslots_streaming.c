#include "core/homeslots.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *store_get(const char *key, const char *def) { (void)key; return def ? def : ""; }
void store_set(const char *key, const char *value) { (void)key; (void)value; }
int live_type(const char *t) { return t && (!strcmp(t, "tv") || !strcmp(t, "channel")); }

int main(void) {
  enum { ND = 4 }; CatalogDef *d = calloc(ND, sizeof *d); HomeSlot *s = calloc(ND + 8, sizeof *s); int n; if (!d || !s) return 2;
  for (int i = 0; i < ND; i++) { snprintf(d[i].key, sizeof d[i].key, "existing_%02d", i); snprintf(d[i].url, sizeof d[i].url, "https://x/%d", i); snprintf(d[i].title, sizeof d[i].title, "Existing %02d", i); }
  n = home_slots(s, ND + 8, d, ND, 0);
  if (n < 1 || s[0].kind != 5 || strcmp(s[0].key, "streaming") || s[0].hidden) { printf("streaming folder not first\n"); return 1; }
  int e = 0; for (int i = 1; i < n; i++) if (s[i].kind == 3) { if (s[i].d != e) { printf("existing order fail at %d d=%d e=%d\n", i, s[i].d, e); return 1; } e++; }
  printf("streaming folder first + existing order checks passed\n"); free(d); free(s); return 0;
}
