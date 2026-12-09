/* Streaming Services: region-independent, provider-specific TMDB catalog folders. */
#ifndef SB_STREAMING_H
#define SB_STREAMING_H
#include "core/stremio.h"

#define SB_STREAMING_SERVICES 22
#define SB_STREAMING_PREFIX "sbstream://"
#define SB_STREAMING_FOLDER_ID "sfolder:"

typedef struct {
  const char *name;
  char type[8];      /* movie / series */
  char kind[16];     /* popular / new / top_rated / genre */
  char genre[32];    /* verified TMDB genre id(s), comma separated for AND */
} StreamingCategory;

int  streaming_service_count(void);
const char *streaming_service_name(int i);
const char *streaming_service_slug(int i);
const char *streaming_service_logo(int i);          /* TMDB provider logo URL, "" if none */
float streaming_card_h(float w);                    /* exact 16:9 provider-card height for a width */
const float *streaming_service_logo_uv(int i);      /* measured content bounds (u0,v0,u1,v1) inside the logo tile, for contain-fitting the visible logo */
int  streaming_folder_id(const char *slug, char *out, size_t cap);
int  streaming_folder_slug(const char *id, char *out, size_t cap);

/* Every supported catalog for one provider, in Outline order. */
int  streaming_categories(const char *slug, StreamingCategory *out, int max);
int  streaming_category_def(const char *slug, const StreamingCategory *cat, CatalogDef *out);

int  streaming_is(const char *url);
void streaming_catalog(const CatalogDef *def, void (*cb)(ItemList *list, int cached, void *ud), void *ud);
/* as above, plus a progressive callback: called (on a worker thread) with a partial list as soon
   as the first regions have answered, then the normal callback with the complete list. The
   receiver owns each list it is handed and must hop to the main thread itself if it touches UI state. */
void streaming_catalog_ex(const CatalogDef *def, void (*cb)(ItemList *list, int cached, void *ud), void (*progress)(ItemList *list, void *ud), void *ud);
#endif
