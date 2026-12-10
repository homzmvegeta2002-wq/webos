#include "screens/streamfolders.h"
#include "core/app.h"
#include "core/keys.h"
#include "core/i18n.h"
#include "core/stremio.h"
#include "core/streaming.h"
#include "core/net.h"
#include "core/hit.h"
#include "platform/plat.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/img.h"
#include "ui/widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Dedicated full-screen provider page (reference screenshot 2): back arrow + provider name,
   then every supported catalog stacked vertically as a row of vertical posters (title and
   year under each). Left/right within a row (the row scrolls horizontally), up/down between
   rows, OK on a poster opens its normal details page, OK on a row header (or its chevron)
   opens the full category. Catalogs load lazily, only for rows on screen. */
#define PAD 48.0f
#define HEAD_H 118.0f
#define TITLE_H 44.0f
#define TEXT_H 56.0f
#define ROW_GAP 30.0f

typedef struct { StreamingCategory cat; CatalogDef def; ItemList *list; int state; double startAt; } CatState; /* state: 0 idle, 1 loading (may already hold a progressive first-wave list), 2 done */

static struct {
  int open, gen, mode;              /* mode 0 provider page, 1 full category */
  int row, col, firstRow, rowOff;   /* page focus: col -1 = row header; rowOff = focused row's poster scroll */
  int fullRow, fullFocus, fullFirst;
  float enterAt;
  char slug[32], name[64], logoUrl[1100];
  CatState cats[64]; int ncats;
} F;

static Screen screen;
static float poster_w(void) { return 208.0f; }
static float poster_h(void) { return poster_w() * 1.5f; }
static float row_h(void) { return TITLE_H + poster_h() + TEXT_H + ROW_GAP; }
static int grid_cols(void) { float pw = poster_w(); int n = (int)((SB_W - 2 * PAD + 18) / (pw + 18)); return n < 1 ? 1 : n; }
static int vis_rows(void) { int n = (int)((SB_H - HEAD_H) / row_h()); return n < 1 ? 1 : n + 1; }

static void close_all(void) {
  for (int i = 0; i < F.ncats; i++) { if (F.cats[i].list) { itemlist_free(F.cats[i].list); F.cats[i].list = NULL; } }
  F.open = 0; F.mode = 0; F.gen++;
  if (app_overlay == &screen) app_overlay = NULL;
}
static void on_cat(ItemList *l, int cached, void *ud) {
  (void)cached; uintptr_t code = (uintptr_t)ud; int gen = (int)(code / 128), idx = (int)(code % 128);
  if (gen != F.gen || idx < 0 || idx >= F.ncats || !F.open) { if (l) itemlist_free(l); return; }
  if (F.cats[idx].list) itemlist_free(F.cats[idx].list); F.cats[idx].list = l; F.cats[idx].state = 2;
}
/* progressive first-wave results arrive on a worker thread: hop to the main thread, then hand
   the posters to the row (still loading: the final answer replaces them wholesale) */
typedef struct { uintptr_t code; ItemList *list; } InterimWrap;
static void on_interim_main(int st, const unsigned char *b, size_t n, void *ud) {
  (void)st; (void)b; (void)n; InterimWrap *w = ud; int gen = (int)(w->code / 128), idx = (int)(w->code % 128);
  if (gen != F.gen || idx < 0 || idx >= F.ncats || !F.open || F.cats[idx].state == 2) { if (w->list) itemlist_free(w->list); free(w); return; }
  if (F.cats[idx].list) itemlist_free(F.cats[idx].list); F.cats[idx].list = w->list; free(w);
}
static void on_cat_progress(ItemList *l, void *ud) {
  InterimWrap *w = malloc(sizeof *w); if (!w) { if (l) itemlist_free(l); return; }
  w->code = (uintptr_t)ud; w->list = l; net_file("", on_interim_main, w);
}
static void load_cat(int idx) {
  if (idx < 0 || idx >= F.ncats || F.cats[idx].state) return;
  F.cats[idx].state = 1; F.cats[idx].startAt = app_now();
  if (!streaming_category_def(F.slug, &F.cats[idx].cat, &F.cats[idx].def)) { F.cats[idx].state = 2; return; }
  if (streaming_is(F.cats[idx].def.url)) streaming_catalog_ex(&F.cats[idx].def, on_cat, on_cat_progress, (void *)(uintptr_t)(F.gen * 128 + idx));
  else sb_catalog(&F.cats[idx].def, on_cat, (void *)(uintptr_t)(F.gen * 128 + idx)); /* an add-on catalog (AIOMetadata Top 10): the add-on transport, with its disk cache */
}
static void open_title(const Item *src) {
  Item it = *src;
  if (app_overlay == &screen) app_overlay = NULL; /* detach: tick() reattaches on Home, so Back returns here with focus kept */
  app_open_item(&it);
}

static void enter(const void *p) {
  const char *slug = p; if (!slug || !*slug) return;
  close_all(); { int gen = F.gen + 1; memset(&F, 0, sizeof F); F.gen = gen; } /* unique per opening, never reset: a stale reply can never match a new provider */
  snprintf(F.slug, sizeof F.slug, "%s", slug);
  for (int i = 0; i < streaming_service_count(); i++) if (!strcmp(streaming_service_slug(i), slug)) { snprintf(F.name, sizeof F.name, "%s", streaming_service_name(i)); snprintf(F.logoUrl, sizeof F.logoUrl, "file://%s/%s", plat_asset_dir(), streaming_service_logo(i)); break; } /* the provider's bundled logo (the folder's title artwork), no CDN */
  StreamingCategory tmp[64]; int n = streaming_categories(slug, tmp, 64);
  for (int i = 0; i < n; i++) { F.cats[i].cat = tmp[i]; F.cats[i].state = 0; F.cats[i].list = NULL; }
  F.ncats = n; F.open = 1; F.enterAt = app_now(); F.row = 0; F.col = -1;
  app_overlay = &screen;
}
static void leave(void) { close_all(); }

static void do_back(void) {
  if (F.mode == 1) { F.mode = 0; F.row = F.fullRow; F.col = -1; /* back from a full category to its row: the row header, as the chevron's OK left it (never a full list's absolute index) */
    return; }
  close_all();
}
/* pointer targets (the Magic Remote click path goes through these, never through key() alone) */
static void page_poster_focus(int row, int col) { F.row = row; F.col = col; }
static void page_poster_act(int row, int col) {
  F.row = row; F.col = col; CatState *c = &F.cats[row];
  if (c->list && col >= 0 && col < c->list->n) open_title(&c->list->items[col]);
}
static void full_poster_focus(int idx, int unused) { (void)unused; F.fullFocus = idx; }
static void full_poster_act(int idx, int unused) {
  (void)unused; CatState *c = &F.cats[F.fullRow];
  if (c->list && idx >= 0 && idx < c->list->n) { F.row = F.fullRow; F.col = idx; open_title(&c->list->items[idx]); }
}
static void chev_focus(int row, int unused) { (void)unused; F.row = row; F.col = -1; }
static void chev_act(int row, int unused) { (void)unused; F.row = row; F.col = -1; F.mode = 1; F.fullRow = row; F.fullFocus = 0; F.fullFirst = 0; load_cat(row); }
static void back_focus(int a, int b) { (void)a; (void)b; }
static void back_act(int a, int b) { (void)a; (void)b; if (F.open) do_back(); }

static int key(int k) {
  if (!F.open) return 1;
  if (k == K_BACK) { do_back(); return 1; }
  if (F.mode == 1) {
    CatState *c = &F.cats[F.fullRow]; int n = c->list ? c->list->n : 0, cols = grid_cols();
    if (k == K_LEFT && F.fullFocus > 0) F.fullFocus--;
    else if (k == K_RIGHT && F.fullFocus < n - 1) F.fullFocus++;
    else if (k == K_UP && F.fullFocus >= cols) F.fullFocus -= cols;
    else if (k == K_DOWN && F.fullFocus + cols < n) F.fullFocus += cols;
    else if (k == K_OK && c->list && F.fullFocus < n) { F.row = F.fullRow; F.col = F.fullFocus; open_title(&c->list->items[F.fullFocus]); }
    return 1;
  }
  if (k == K_UP) { if (F.row > 0) F.row--; }
  else if (k == K_DOWN) { if (F.row < F.ncats - 1) F.row++; }
  else if (k == K_LEFT) { if (F.col > -1) F.col--; }
  else if (k == K_RIGHT) { CatState *c = &F.cats[F.row]; int n = c->list ? c->list->n : 0; if (F.col < n - 1) F.col++; }
  else if (k == K_OK) {
    CatState *c = &F.cats[F.row];
    if (F.col < 0) { F.mode = 1; F.fullRow = F.row; F.fullFocus = 0; F.fullFirst = 0; load_cat(F.fullRow); }
    else if (c->list && F.col < c->list->n) open_title(&c->list->items[F.col]);
  }
  return 1;
}
static void tick(float dt) {
  (void)dt;
  if (F.open && app_overlay != &screen && SCR == SCR_HOME) app_overlay = &screen; /* back from a title page */
  if (app_overlay != &screen) return; /* detached behind the title page (or another overlay): state kept, nothing loaded or drawn over it */
  if (F.mode == 0) {
    int vr = vis_rows();
    if (F.row < F.firstRow) F.firstRow = F.row; if (F.row >= F.firstRow + vr) F.firstRow = F.row - vr + 1;
    { CatState *c = &F.cats[F.row]; int n = c->list ? c->list->n : 0, cols = grid_cols(); /* the focused poster stays on screen: the row scrolls sideways */
      if (F.col >= n && n > 0) F.col = n - 1; if (F.col < -1) F.col = -1;
      if (F.col >= 0) { if (F.col < F.rowOff) F.rowOff = F.col; if (F.col >= F.rowOff + cols) F.rowOff = F.col - cols + 1; } else F.rowOff = 0; }
    for (int i = F.firstRow; i < F.ncats && i < F.firstRow + vr + 1; i++) {
      if (i == F.firstRow || i == F.row) { load_cat(i); continue; }
      /* priority: the first visible catalog owns the shared HTTP gate until its first results land */
      CatState *first = &F.cats[F.firstRow];
      if (first->state == 2 || app_now() - first->startAt > 4.0) load_cat(i);
    }
    load_cat(F.row);
  } else {
    load_cat(F.fullRow);
    int cols = grid_cols(), need = F.fullFocus / cols;
    if (need < F.fullFirst) F.fullFirst = need;
    int per = (int)((SB_H - HEAD_H) / (poster_h() + TEXT_H + 18)); if (per < 1) per = 1;
    if (need >= F.fullFirst + per) F.fullFirst = need - per + 1;
  }
}
static const Item *focused(void) { return NULL; }
static int origin(float *x, float *y) {
  if (F.mode == 1) { int cols = grid_cols(), i = F.fullFocus - F.fullFirst * cols; *x = PAD + (i % cols) * (poster_w() + 18) + poster_w() / 2; *y = HEAD_H + (i / cols) * (poster_h() + TEXT_H + 18) + poster_h() / 2; }
  else { float yy = HEAD_H + (F.row - F.firstRow) * row_h(); *x = F.col < 0 ? PAD + 120 : PAD + (F.col - F.rowOff) * (poster_w() + 18) + poster_w() / 2; *y = yy + TITLE_H + poster_h() / 2; }
  return 1;
}

static const char *hero_bg(void) { /* the folder's hero artwork (Nuvio-style): the first loaded item's real backdrop, never invented */
  if (F.mode == 1) { CatState *c = &F.cats[F.fullRow]; return (c->list && c->list->n && c->list->items[0].background[0]) ? c->list->items[0].background : NULL; }
  for (int i = 0; i < F.ncats; i++) { CatState *c = &F.cats[i]; if (c->list && c->list->n && c->list->items[0].background[0]) return c->list->items[0].background; }
  return NULL;
}
static void draw_hero(void) {
  const char *bg = hero_bg(); if (!bg) return;
  float asp = 0; GLuint t = img_get(bg, 960, 260, &asp); if (!t || asp <= 0) return; /* still loading: the plain gradient header stands alone */
  float hb = HEAD_H + 130; /* the backdrop bleeds a little behind the first row's heading, fading into the page */
  float u0, v0, u1, v1; img_cover_uv(asp, SB_W / hb, 1, &u0, &v0, &u1, &v1);
  gfx_opacity_push(0.45f); gfx_image(t, 0, 0, SB_W, hb, 0, WHITE_A(255), u0, v0, u1, v1); gfx_opacity_pop();
  gfx_rrect_v(0, 0, SB_W, HEAD_H, 0, RGBA(8, 8, 10, 150), RGBA(14, 13, 20, 140)); /* readable header */
  gfx_rrect_v(0, HEAD_H, SB_W, hb - HEAD_H, 0, RGBA(14, 13, 20, 140), RGBA(9, 9, 12, 255)); /* fading into the page below */
}
static void draw_header(const char *title) {
  /* No fullscreen control: the app window is already fullscreen on webOS, and a poster-size
     toggle dressed as fullscreen would be misleading. Back (arrow and remote) closes the page. */
  text_draw("<", PAD, 30, 42, 700, WHITE_A(235), 0, 0, ALIGN_LEFT);
  hit_add(PAD - 8, 22, 64, 64, back_focus, back_act, 0, 0);
  float tx = PAD + 42;
  if (F.logoUrl[0]) { float ta = 0; GLuint t = img_get(F.logoUrl, 320, 48, &ta); /* the provider's bundled logo, contain-fitted: whole mark, never stretched */
    if (t && ta > 0) { float fh = 44, fw = fh * ta; if (fw > 230) { fw = 230; fh = fw / ta; }
      gfx_image(t, tx, 36 + (44 - fh) / 2, fw, fh, 0, WHITE_A(255), 0, 0, 1, 1); tx += fw + 18; } }
  text_draw(title, tx, 38, 40, 700, WHITE_A(255), -0.5f, 0, ALIGN_LEFT);
}
static void draw_poster(const Item *it, float x, float y, float w, float h, int active, HitFn focus, HitFn act, int a, int b) {
  hit_add(x, y, w, h, focus, act, a, b); /* pointer hover focuses, click (act on release) opens this exact title */
  float asp = 0; GLuint t = it->poster[0] ? img_get(it->poster, (int)w, (int)h, &asp) : 0;
  gfx_rrect(x, y, w, h, 10, RGBA(26, 25, 34, 255)); /* behind: never a persisting black-only placeholder (title/year below stand alone) */
  if (t && asp > 0) { float u0, v0, u1, v1; img_cover_uv(asp, w / h, 1, &u0, &v0, &u1, &v1);
    gfx_opacity_push(active ? 1.0f : 0.94f); gfx_image(t, x, y, w, h, 10, WHITE_A(255), u0, v0, u1, v1); gfx_opacity_pop(); }
  if (active) gfx_ring(x - 3, y - 3, w + 6, h + 6, 12, 3.0f, WHITE_A(240));
  text_draw(it->name, x, y + h + 8, 19, 600, WHITE_A(active ? 255 : 205), -0.2f, w, ALIGN_LEFT);
  if (it->metaLine[0]) text_draw(it->metaLine, x, y + h + 34, 17, 500, WHITE_A(140), 0, w, ALIGN_LEFT);
}
static void draw_page(void) {
  float pw = poster_w(), ph = poster_h(); int cols = grid_cols(), vr = vis_rows();
  for (int r = F.firstRow; r < F.ncats && r < F.firstRow + vr + 1; r++) {
    float y = HEAD_H + (r - F.firstRow) * row_h(); CatState *c = &F.cats[r]; int rowFocus = F.row == r;
    text_draw(c->cat.name, PAD, y + 6, 27, 600, WHITE_A(rowFocus ? 255 : 220), -0.3f, SB_W / 2, ALIGN_LEFT);
    float chx = SB_W - PAD - 22, chy = y + TITLE_H + ph / 3; /* the row's chevron, at its right edge */
    int headFocus = rowFocus && F.col < 0;
    gfx_circle(chx, chy, 21, headFocus ? WHITE_A(235) : RGBA(38, 37, 48, 220));
    text_draw(">", chx, chy - text_line_height(22) / 2, 22, 700, headFocus ? RGB(0x12, 0x12, 0x18) : WHITE_A(200), 0, 0, ALIGN_CENTER);
    if (!c->list) { if (c->state == 1) text_draw(T("Loading..."), PAD + 2, y + TITLE_H + 12, 20, 500, WHITE_A(130), 0, 0, ALIGN_LEFT); continue; } /* headings show at once; progressive posters replace the note */
    int off = rowFocus ? F.rowOff : 0, shown = c->list->n - off; if (shown > cols) shown = cols; if (shown < 0) shown = 0;
    hit_add(chx - 24, chy - 24, 48, 48, chev_focus, chev_act, r, 0);
    hit_add(PAD, y, SB_W / 2, TITLE_H, chev_focus, chev_act, r, 0);
    for (int i = 0; i < shown; i++) draw_poster(&c->list->items[off + i], PAD + i * (pw + 18), y + TITLE_H, pw, ph, rowFocus && F.col == off + i, page_poster_focus, page_poster_act, r, off + i);
  }
}
static void draw_full(void) {
  CatState *c = &F.cats[F.fullRow]; float pw = poster_w(), ph = poster_h(); int cols = grid_cols();
  if (c->state == 1 || !c->list) { text_draw(T("Loading..."), SB_W / 2, SB_H / 2, 28, 600, WHITE_A(180), 0, 0, ALIGN_CENTER); return; }
  int n = c->list->n; if (!n) { text_draw(T("No titles available"), SB_W / 2, SB_H / 2, 28, 600, WHITE_A(180), 0, 0, ALIGN_CENTER); return; }
  int start = F.fullFirst * cols;
  for (int i = start; i < n; i++) {
    int k = i - start, x = PAD + (k % cols) * (pw + 18), y = HEAD_H + 8 + (k / cols) * (ph + TEXT_H + 18);
    if (y > SB_H) break;
    draw_poster(&c->list->items[i], (float)x, y, pw, ph, i == F.fullFocus, full_poster_focus, full_poster_act, i, 0);
  }
}
static void draw(void) {
  if (!F.open || app_overlay != &screen) return; /* detached (a title page opened over us): the seen-overlay draw must not cover it or register hits over it; tick() reattaches on Home */
  gfx_rrect_v(0, 0, SB_W, SB_H, 0, RGB(8, 8, 10), RGB(14, 13, 20));
  float k = 1 - expf(-(float)(app_now() - F.enterAt) * 6); if (k > 1) k = 1; gfx_opacity_push(k);
  draw_hero();
  char title[160];
  if (F.mode == 1) snprintf(title, sizeof title, "%s - %s", F.name, F.cats[F.fullRow].cat.name); else snprintf(title, sizeof title, "%s", F.name);
  draw_header(title);
  if (F.mode == 1) draw_full(); else draw_page();
  gfx_opacity_pop();
}
static Screen screen = { enter, leave, key, tick, draw, focused, NULL, NULL, origin, NULL };

void streamfolders_open(const char *slug) { if (slug && *slug) enter(slug); }
